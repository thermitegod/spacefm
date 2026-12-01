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

#include <chrono>
#include <optional>

namespace vfs::utils
{
template<typename Clock = std::chrono::steady_clock> class basic_stopwatch final
{
    static_assert(std::chrono::is_clock_v<Clock>);
    static_assert(Clock::is_steady);

  public:
    using clock = Clock;
    using duration = Clock::duration;
    using time_point = Clock::time_point;

    [[nodiscard]] static basic_stopwatch
    started() noexcept
    {
        basic_stopwatch sw;
        sw.start();
        return sw;
    }

    void
    start() noexcept
    {
        if (!since_)
        {
            since_ = clock::now();
        }
    }

    void
    stop() noexcept
    {
        if (since_)
        {
            accumulated_ += clock::now() - *since_;
            since_.reset();
        }
    }

    void
    reset() noexcept
    {
        accumulated_ = duration::zero();
        since_.reset();
    }

    duration
    restart() noexcept
    {
        const auto now = clock::now();
        auto result = accumulated_;
        if (since_)
        {
            result += now - *since_;
        }
        accumulated_ = duration::zero();
        since_ = now;
        return result;
    }

    [[nodiscard]] constexpr bool
    running() const noexcept
    {
        return since_.has_value();
    }

    [[nodiscard]] duration
    elapsed() const noexcept
    {
        auto total = accumulated_;
        if (since_)
        {
            total += clock::now() - *since_;
        }
        return total;
    }

    template<typename Duration>
    [[nodiscard]] Duration
    elapsed() const noexcept
    {
        return std::chrono::duration_cast<Duration>(elapsed());
    }

  private:
    duration accumulated_{};
    std::optional<time_point> since_;
};

using stopwatch = basic_stopwatch<>;
} // namespace vfs::utils
