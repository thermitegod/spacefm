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

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <vector>

#include <cstddef>
#include <cstdint>

#include <sigc++/sigc++.h>

#include "vfs/task/progress.hxx"
#include "vfs/task/tasks.hxx"

namespace vfs
{
struct task_context;

enum class task_state : std::uint8_t
{
    pending,
    running,
    paused,
    waiting_collision,
    finished,
    cancelled,
    error,
};

struct task_info
{
    std::uint64_t id = 0;
    vfs::task_kind kind{};
    vfs::task_state state{};
};

struct active_task_info final : vfs::task_info
{
    std::chrono::steady_clock::duration running_time{};
    vfs::task_progress progress;
};

struct queued_task_info final : vfs::task_info
{
    std::size_t position = 0;
};

struct task_manager_snapshot final
{
    std::optional<vfs::active_task_info> active;
    std::vector<vfs::queued_task_info> queued;
};

class task_manager
{
  private:
    task_manager() noexcept;
    ~task_manager() noexcept;

  public:
    [[nodiscard]] static std::shared_ptr<vfs::task_manager> create() noexcept;

    template<vfs::task_type T> void add(T task) noexcept;

    void resume(const std::uint64_t task_id) noexcept;
    void pause(const std::uint64_t task_id) noexcept;
    void stop(const std::uint64_t task_id) noexcept;
    void remove(const std::uint64_t task_id) noexcept;

    void resume_all() noexcept;
    void pause_all() noexcept;
    void stop_all() noexcept;
    void remove_all() noexcept;

    [[nodiscard]] bool empty() const noexcept;

    [[nodiscard]] std::optional<vfs::task_progress>
    progress(const std::uint64_t task_id) const noexcept;

    [[nodiscard]] vfs::task_manager_snapshot snapshot() const noexcept;

  private:
    struct task_item;
    using task_slot = std::move_only_function<void(const vfs::task_context&) const>;

    void queue_task(const vfs::task_kind kind, task_slot slot) noexcept;

    void run(std::stop_token stoken) noexcept;
    void run_once(std::stop_token stoken) noexcept;

    [[nodiscard]] vfs::collision_answer
    prompt_collision(const std::shared_ptr<task_item>& item, const std::filesystem::path& source,
                     const std::filesystem::path& destination) noexcept;

    // before using lock mutex_
    [[nodiscard]] std::shared_ptr<task_item>
    find_locked(const std::uint64_t task_id) const noexcept;

    std::deque<std::shared_ptr<task_item>> queue_;
    std::shared_ptr<task_item> active_;
    std::atomic<std::uint64_t> next_task_id_{0};

    mutable std::mutex mutex_;
    std::condition_variable_any cv_;
    std::jthread thread_;

  public:
    [[nodiscard]] auto&
    signal_task_added() noexcept
    {
        return signal_task_added_;
    }

    [[nodiscard]] auto&
    signal_task_cancelled() noexcept
    {
        return signal_task_cancelled_;
    }

    [[nodiscard]] auto&
    signal_task_finished() noexcept
    {
        return signal_task_finished_;
    }

    [[nodiscard]] auto&
    signal_task_error() noexcept
    {
        return signal_task_error_;
    }

    [[nodiscard]] auto&
    signal_task_collision() noexcept
    {
        return signal_task_collision_;
    }

    [[nodiscard]] auto&
    signal_task_stopped() noexcept
    {
        return signal_task_stopped_;
    }

    [[nodiscard]] auto&
    signal_task_removed() noexcept
    {
        return signal_task_removed_;
    }

  private:
    sigc::signal<void(std::uint64_t)> signal_task_added_;
    sigc::signal<void(std::uint64_t)> signal_task_cancelled_;
    sigc::signal<void(std::uint64_t)> signal_task_finished_;
    sigc::signal<void(vfs::task_error)> signal_task_error_;
    sigc::signal<void(std::shared_ptr<vfs::task_collision>)> signal_task_collision_;

    sigc::signal<void(std::uint64_t)> signal_task_stopped_;
    sigc::signal<void(std::uint64_t)> signal_task_removed_;
};
} // namespace vfs
