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
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <utility>

namespace vfs
{
class task_control final
{
  public:
    task_control() = default;
    task_control(const task_control&) = delete;
    task_control& operator=(const task_control&) = delete;
    task_control(task_control&&) = delete;
    task_control& operator=(task_control&&) = delete;
    ~task_control() = default;

    [[nodiscard]] bool
    checkpoint()
    {
        if (stop_.stop_requested())
        {
            return false;
        }
        if (paused_)
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, stop_.get_token(), [this] { return !paused_; });
        }
        return !stop_.stop_requested();
    }

    void
    request_stop() noexcept
    {
        stop_.request_stop();
    }

    [[nodiscard]] bool
    stop_requested() const noexcept
    {
        return stop_.stop_requested();
    }

    void
    set_paused(const bool paused) noexcept
    {
        update([&] { paused_ = paused; });
    }

    template<typename Fn>
    void
    update(Fn&& fn)
    {
        {
            std::scoped_lock lock(mutex_);
            std::forward<Fn>(fn)();
        }
        cv_.notify_all();
    }

    template<typename Pred>
    [[nodiscard]] bool
    wait_until(Pred pred)
    {
        std::unique_lock lock(mutex_);
        return cv_.wait(lock, stop_.get_token(), std::move(pred));
    }

  private:
    std::stop_source stop_;
    std::atomic<bool> paused_{false};
    std::mutex mutex_;
    std::condition_variable_any cv_;
};
} // namespace vfs
