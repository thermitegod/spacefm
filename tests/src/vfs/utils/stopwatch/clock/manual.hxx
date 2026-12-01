/**
 * Copyright (C) 2026 Brandon Zorn <brandonzorn@cock.li>
 *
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
#include <ratio>

#include <cassert>
#include <cstdint>

class manual_clock final
{
  public:
    using rep = std::int64_t;
    using period = std::nano;
    using duration = std::chrono::duration<rep, period>;
    using time_point = std::chrono::time_point<manual_clock>;

    static constexpr bool is_steady = true;

    [[nodiscard]] static time_point
    now() noexcept
    {
        return current_;
    }

    template<typename Rep, typename Period>
    static void
    advance(std::chrono::duration<Rep, Period> d) noexcept
    {
        assert(d >= d.zero());
        current_ += std::chrono::duration_cast<duration>(d);
    }

    static void
    reset() noexcept
    {
        current_ = time_point{};
    }

  private:
    static inline time_point current_{};
};
