/**
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <cstdint>

#include <pthread.h>

#include <sigc++/sigc++.h>

#include "vfs/task/context.hxx"
#include "vfs/task/manager.hxx"
#include "vfs/task/run.hxx"

#include "vfs/utils/stopwatch.hxx"

struct vfs::task_manager::task_item final
{
    task_item(const std::uint64_t task_id, const vfs::task_kind k) : id(task_id), kind(k) {}

    const std::uint64_t id;
    const vfs::task_kind kind;

    vfs::task_control control;
    vfs::progress progress;
    task_slot action;
    std::string error_message;

    bool announced = false;
    bool remove_requested = false;

    struct
    {
        std::uint64_t id = 0;
        std::optional<vfs::collision_answer> answer;
    } gate;

    [[nodiscard]] vfs::task_state
    state() const noexcept
    {
        return state_;
    }

    [[nodiscard]] bool
    runnable() const noexcept
    {
        return announced && state() != vfs::task_state::paused;
    }

    void
    set_state(const vfs::task_state next) noexcept
    {
        std::scoped_lock lock(state_mutex_);
        set_state_locked(paused_ && next == vfs::task_state::running ? vfs::task_state::paused
                                                                     : next);
    }

    void
    start() noexcept
    {
        std::scoped_lock lock(state_mutex_);
        started_ = true;
        if (state_ == vfs::task_state::pending)
        {
            set_state_locked(vfs::task_state::running);
        }
    }

    void
    pause() noexcept
    {
        std::scoped_lock lock(state_mutex_);
        paused_ = true;
        control.set_paused(true);
        if (state_ == vfs::task_state::pending || state_ == vfs::task_state::running)
        {
            set_state_locked(vfs::task_state::paused);
        }
    }

    void
    resume() noexcept
    {
        std::scoped_lock lock(state_mutex_);
        if (!paused_)
        {
            return;
        }
        paused_ = false;
        control.set_paused(false);
        if (state_ == vfs::task_state::paused)
        {
            set_state_locked(started_ ? vfs::task_state::running : vfs::task_state::pending);
        }
    }

    [[nodiscard]] std::chrono::steady_clock::duration
    running_time() const noexcept
    {
        std::scoped_lock lock(state_mutex_);
        return stopwatch_.elapsed();
    }

  private:
    void
    set_state_locked(const vfs::task_state next) noexcept
    {
        state_ = next;
        if (next == vfs::task_state::running)
        {
            stopwatch_.start();
        }
        else
        {
            stopwatch_.stop();
        }
    }

    mutable std::mutex state_mutex_;
    std::atomic<vfs::task_state> state_{vfs::task_state::pending};
    bool started_ = false;
    bool paused_ = false;
    vfs::utils::stopwatch stopwatch_;
};

vfs::task_manager::task_manager() noexcept
{
    thread_ = std::jthread([this](std::stop_token stoken) { run(stoken); });
    pthread_setname_np(thread_.native_handle(), "task-manager");
}

vfs::task_manager::~task_manager() noexcept
{
    thread_.request_stop();
    thread_.join();
}

std::shared_ptr<vfs::task_manager>
vfs::task_manager::create() noexcept
{
    struct hack : public vfs::task_manager
    {
        hack() : task_manager() {}
    };

    return std::make_shared<hack>();
}

bool
vfs::task_manager::empty() const noexcept
{
    std::scoped_lock lock(mutex_);
    return !active_ && queue_.empty();
}

std::shared_ptr<vfs::task_manager::task_item>
vfs::task_manager::find_locked(const std::uint64_t task_id) const noexcept
{
    if (active_ && active_->id == task_id)
    {
        return active_;
    }

    const auto it =
        std::ranges::find_if(queue_, [task_id](const auto& item) { return item->id == task_id; });
    return it != queue_.end() ? *it : nullptr;
}

void
vfs::task_manager::run(std::stop_token stoken) noexcept
{
    while (!stoken.stop_requested())
    {
        run_once(stoken);
    }
}

void
vfs::task_manager::run_once(std::stop_token stoken) noexcept
{
    const auto is_runnable = [](const auto& item) noexcept { return item->runnable(); };

    std::shared_ptr<task_item> current;
    {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, stoken, [&] { return std::ranges::any_of(queue_, is_runnable); });

        if (stoken.stop_requested())
        {
            return;
        }

        const auto it = std::ranges::find_if(queue_, is_runnable);
        current = std::move(*it);
        queue_.erase(it);
        active_ = current;
        current->start();
    }

    {
        const std::stop_callback on_stop(stoken, [current] { current->control.request_stop(); });

        if (current->control.stop_requested())
        {
            current->set_state(vfs::task_state::cancelled);
        }
        else
        {
            const auto prompt = [this, &current](const std::filesystem::path& source,
                                                 const std::filesystem::path& destination)
            { return prompt_collision(current, source, destination); };
            const vfs::task_context ctx{current->control, current->progress, prompt};

            try
            {
                current->action(ctx);
                current->set_state(current->control.stop_requested() ? vfs::task_state::cancelled
                                                                     : vfs::task_state::finished);
            }
            catch (const std::exception& e)
            {
                current->error_message = e.what();
                current->set_state(vfs::task_state::error);
            }
            catch (...)
            {
                current->error_message = "unknown error";
                current->set_state(vfs::task_state::error);
            }
        }
    }

    current->action = nullptr;

    const bool removed = [&]
    {
        std::scoped_lock lock(mutex_);
        active_.reset();
        return current->remove_requested;
    }();

    const auto state = current->state();
    if (removed)
    {
        signal_task_removed().emit(current->id);
    }
    else if (state == vfs::task_state::finished)
    {
        signal_task_finished().emit(current->id);
    }
    else if (state == vfs::task_state::error)
    {
        signal_task_error().emit({current->id, std::move(current->error_message)});
    }
    else // vfs::task_state::cancelled
    {
        signal_task_cancelled().emit(current->id);
    }
}

void
vfs::task_manager::queue_task(const vfs::task_kind kind, task_slot slot) noexcept
{
    auto item = std::make_shared<task_item>(++next_task_id_, kind);
    item->action = std::move(slot);
    const auto id = item->id;

    {
        std::scoped_lock lock(mutex_);
        queue_.push_back(item);
    }
    signal_task_added().emit(id);
    {
        std::scoped_lock lock(mutex_);
        item->announced = true;
    }
    cv_.notify_one();
}

template<vfs::task_type T>
void
vfs::task_manager::add(T task) noexcept
{
    queue_task(T::kind,
               [task = std::move(task)](const vfs::task_context& ctx)
               { vfs::run_task(task, ctx); });
}

template void vfs::task_manager::add(vfs::chmod_task) noexcept;
template void vfs::task_manager::add(vfs::chown_task) noexcept;
template void vfs::task_manager::add(vfs::copy_task) noexcept;
template void vfs::task_manager::add(vfs::move_task) noexcept;
template void vfs::task_manager::add(vfs::smart_task) noexcept;
template void vfs::task_manager::add(vfs::rename_task) noexcept;
template void vfs::task_manager::add(vfs::trash_task) noexcept;
template void vfs::task_manager::add(vfs::trash_restore_task) noexcept;
template void vfs::task_manager::add(vfs::remove_task) noexcept;
template void vfs::task_manager::add(vfs::create_directory_task) noexcept;
template void vfs::task_manager::add(vfs::create_file_task) noexcept;
template void vfs::task_manager::add(vfs::create_symlink_task) noexcept;

void
vfs::task_manager::resume(const std::uint64_t task_id) noexcept
{
    {
        std::scoped_lock lock(mutex_);
        if (const auto item = find_locked(task_id))
        {
            item->resume();
        }
    }
    cv_.notify_one();
}

void
vfs::task_manager::pause(const std::uint64_t task_id) noexcept
{
    std::scoped_lock lock(mutex_);
    if (const auto item = find_locked(task_id))
    {
        item->pause();
    }
}

void
vfs::task_manager::stop(const std::uint64_t task_id) noexcept
{
    bool detached = false;
    {
        std::scoped_lock lock(mutex_);

        if (active_ && active_->id == task_id)
        {
            active_->control.request_stop();
        }
        else
        {
            const auto it =
                std::ranges::find_if(queue_,
                                     [task_id](const auto& item) { return item->id == task_id; });
            if (it == queue_.end())
            {
                return;
            }
            (*it)->control.request_stop();
            queue_.erase(it);
            detached = true;
        }
    }

    signal_task_stopped().emit(task_id);
    if (detached)
    {
        signal_task_cancelled().emit(task_id);
    }
}

void
vfs::task_manager::remove(const std::uint64_t task_id) noexcept
{
    {
        std::scoped_lock lock(mutex_);

        if (active_ && active_->id == task_id)
        {
            active_->remove_requested = true;
            active_->control.request_stop();
            return;
        }

        const auto it =
            std::ranges::find_if(queue_,
                                 [task_id](const auto& item) { return item->id == task_id; });
        if (it == queue_.end())
        {
            return;
        }
        (*it)->control.request_stop();
        queue_.erase(it);
    }

    signal_task_removed().emit(task_id);
}

void
vfs::task_manager::resume_all() noexcept
{
    {
        std::scoped_lock lock(mutex_);

        if (active_)
        {
            active_->resume();
        }
        for (const auto& item : queue_)
        {
            item->resume();
        }
    }
    cv_.notify_one();
}

void
vfs::task_manager::pause_all() noexcept
{
    std::scoped_lock lock(mutex_);

    if (active_)
    {
        active_->pause();
    }
    for (const auto& item : queue_)
    {
        item->pause();
    }
}

void
vfs::task_manager::stop_all() noexcept
{
    std::optional<std::uint64_t> active_id;
    std::vector<std::uint64_t> detached;
    {
        std::scoped_lock lock(mutex_);

        if (active_)
        {
            active_->control.request_stop();
            active_id = active_->id;
        }

        detached.reserve(queue_.size());
        for (const auto& item : queue_)
        {
            item->control.request_stop();
            detached.push_back(item->id);
        }
        queue_.clear();
    }

    if (active_id)
    {
        signal_task_stopped().emit(*active_id);
    }
    for (const auto id : detached)
    {
        signal_task_stopped().emit(id);
        signal_task_cancelled().emit(id);
    }
}

void
vfs::task_manager::remove_all() noexcept
{
    std::vector<std::uint64_t> removed;
    {
        std::scoped_lock lock(mutex_);

        if (active_)
        {
            active_->remove_requested = true;
            active_->control.request_stop();
        }

        removed.reserve(queue_.size());
        for (const auto& item : queue_)
        {
            item->control.request_stop();
            removed.push_back(item->id);
        }
        queue_.clear();
    }

    std::ranges::sort(removed);
    for (const auto id : removed)
    {
        signal_task_removed().emit(id);
    }
}

vfs::collision_answer
vfs::task_manager::prompt_collision(const std::shared_ptr<task_item>& item,
                                    const std::filesystem::path& source,
                                    const std::filesystem::path& destination) noexcept
{
    if (signal_task_collision().empty())
    { // cancel task if no collision signal connected
        item->control.request_stop();
        return {vfs::collision_resolve::cancel, {}};
    }

    std::uint64_t collision_id = 0;
    item->set_state(vfs::task_state::waiting_collision);
    item->control.update(
        [&]
        {
            item->gate.answer.reset();
            collision_id = ++item->gate.id;
        });

    signal_task_collision().emit(std::make_shared<vfs::task_collision>(
        source,
        destination,
        [weak = std::weak_ptr<task_item>(item),
         collision_id](const vfs::collision_resolve action,
                       const std::filesystem::path& new_name) noexcept
        {
            const auto locked = weak.lock();
            if (!locked)
            {
                return;
            }

            locked->control.update(
                [&]
                {
                    if (locked->gate.id == collision_id && !locked->gate.answer)
                    {
                        locked->gate.answer = vfs::collision_answer{action, new_name};
                    }
                });
        }));

    vfs::collision_answer answer;
    const bool answered = item->control.wait_until(
        [&]
        {
            if (!item->gate.answer)
            {
                return false;
            }
            answer = *item->gate.answer;
            return true;
        });

    item->set_state(vfs::task_state::running);

    if (!answered)
    { // task is stopped
        return {vfs::collision_resolve::cancel, {}};
    }
    if (answer.action == vfs::collision_resolve::cancel)
    {
        item->control.request_stop();
    }
    return answer;
}

std::optional<vfs::task_progress>
vfs::task_manager::progress(const std::uint64_t task_id) const noexcept
{
    std::shared_ptr<task_item> item;
    {
        std::scoped_lock lock(mutex_);
        item = find_locked(task_id);
    }
    if (!item)
    {
        return std::nullopt;
    }
    return item->progress.snapshot();
}

vfs::task_manager_snapshot
vfs::task_manager::snapshot() const noexcept
{
    std::shared_ptr<task_item> active;
    std::vector<std::shared_ptr<task_item>> waiting;
    {
        std::scoped_lock lock(mutex_);
        active = active_;
        waiting.assign(queue_.begin(), queue_.end());
    }

    vfs::task_manager_snapshot result;

    if (active)
    {
        vfs::active_task_info info;
        info.id = active->id;
        info.kind = active->kind;
        info.state = active->state();
        info.running_time = active->running_time();
        info.progress = active->progress.snapshot();

        result.active = std::move(info);
    }

    result.queued.reserve(waiting.size());
    std::size_t position = 0;
    for (const auto& item : waiting)
    {
        vfs::queued_task_info info;
        info.id = item->id;
        info.kind = item->kind;
        info.state = item->state();
        info.position = ++position;

        result.queued.push_back(std::move(info));
    }
    return result;
}
