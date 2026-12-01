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

#include <chrono>
#include <thread>

#include <doctest/doctest.h>

#include "manual.hxx"

using namespace std::chrono_literals;

TEST_SUITE("manual_clock")
{
    TEST_CASE("clock requirements")
    {
        CHECK(std::chrono::is_clock_v<manual_clock>);
        CHECK(manual_clock::is_steady);
    }

    TEST_CASE("now")
    {
        manual_clock::reset();

        SUBCASE("starts at the epoch after reset")
        {
            CHECK(manual_clock::now() == manual_clock::time_point{});
        }

        SUBCASE("no advance")
        {
            const auto a = manual_clock::now();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            const auto b = manual_clock::now();
            CHECK(a == b);
        }
    }

    TEST_CASE("advance")
    {
        manual_clock::reset();

        SUBCASE("advance time")
        {
            manual_clock::advance(5ms);
            CHECK(manual_clock::now().time_since_epoch() == 5ms);
        }

        SUBCASE("advanced time accumulates")
        {
            manual_clock::advance(1s);
            manual_clock::advance(250ms);
            manual_clock::advance(750ms);
            CHECK(manual_clock::now().time_since_epoch() == 2s);
        }

        SUBCASE("advance zero")
        {
            manual_clock::advance(500ms);
            manual_clock::advance(0ns);
            CHECK(manual_clock::now().time_since_epoch() == 500ms);
        }

        SUBCASE("advance units")
        {
            SUBCASE("seconds")
            {
                manual_clock::advance(30s);
                CHECK(manual_clock::now().time_since_epoch() == 30s);
            }

            SUBCASE("minutes")
            {
                manual_clock::advance(30min);
                CHECK(manual_clock::now().time_since_epoch() == 30min);
            }

            SUBCASE("hours")
            {
                manual_clock::advance(12h);
                CHECK(manual_clock::now().time_since_epoch() == 12h);
            }

            SUBCASE("days")
            {
                manual_clock::advance(std::chrono::days{7});
                CHECK(manual_clock::now().time_since_epoch() == std::chrono::days{7});
            }
        }
    }

    TEST_CASE("reset")
    {
        SUBCASE("reset to epoch")
        {
            manual_clock::advance(10s);
            manual_clock::reset();
            CHECK(manual_clock::now() == manual_clock::time_point{});
        }

        SUBCASE("clock usable after reset")
        {
            manual_clock::advance(10s);
            manual_clock::reset();
            manual_clock::advance(1ms);
            CHECK(manual_clock::now().time_since_epoch() == 1ms);
        }
    }
}
