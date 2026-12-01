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

#include "vfs/utils/stopwatch.hxx"

#include <doctest/doctest.h>

#include "clock/manual.hxx"

using namespace std::chrono_literals;

using stopwatch_test = vfs::utils::basic_stopwatch<manual_clock>;

TEST_SUITE("stopwatch")
{
    TEST_CASE("constructor")
    {
        manual_clock::reset();

        SUBCASE("default")
        {
            stopwatch_test sw;
            CHECK_FALSE(sw.running());
            CHECK(sw.elapsed() == 0ns);
        }

        SUBCASE("no autostart")
        {
            stopwatch_test sw;
            manual_clock::advance(10s);
            CHECK(sw.elapsed() == 0ns);
        }

        SUBCASE("started() autostarts")
        {
            auto sw = stopwatch_test::started();
            CHECK(sw.running());
            CHECK(sw.elapsed() == 0ns);

            manual_clock::advance(5ms);
            CHECK(sw.elapsed() == 5ms);
        }
    }

    TEST_CASE("start")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("running")
        {
            sw.start();
            CHECK(sw.running());
        }

        SUBCASE("elapsed")
        {
            sw.start();
            manual_clock::advance(100ns);
            CHECK(sw.elapsed() == 100ns);

            manual_clock::advance(50ns);
            CHECK(sw.elapsed() == 150ns);
        }
    }

    TEST_CASE("stop")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("not running")
        {
            sw.start();
            sw.stop();
            CHECK_FALSE(sw.running());
        }

        SUBCASE("elapsed")
        {
            sw.start();
            manual_clock::advance(250ms);
            sw.stop();

            CHECK(sw.elapsed() == 250ms);

            manual_clock::advance(10s);
            CHECK(sw.elapsed() == 250ms);
        }
    }

    TEST_CASE("accumulation")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("multiple start/stop")
        {
            sw.start();
            manual_clock::advance(100ms);
            sw.stop();

            sw.start();
            manual_clock::advance(200ms);
            sw.stop();

            sw.start();
            manual_clock::advance(300ms);
            sw.stop();

            CHECK(sw.elapsed() == 600ms);
        }

        SUBCASE("stopped time not counted")
        {
            sw.start();
            manual_clock::advance(100ms);
            sw.stop();

            manual_clock::advance(5s);

            sw.start();
            manual_clock::advance(100ms);
            sw.stop();

            CHECK(sw.elapsed() == 200ms);
        }
    }

    TEST_CASE("reset")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("clears elapsed")
        {
            sw.start();
            manual_clock::advance(1s);
            sw.stop();

            sw.reset();
            CHECK(sw.elapsed() == 0ns);
            CHECK_FALSE(sw.running());
        }

        SUBCASE("reuse after reset")
        {
            sw.start();
            manual_clock::advance(1s);
            sw.reset();

            sw.start();
            manual_clock::advance(2s);
            CHECK(sw.elapsed() == 2s);
        }
    }

    TEST_CASE("restart")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("return the elapsed time")
        {
            sw.start();
            manual_clock::advance(5ms);

            CHECK(sw.restart() == 5ms);
        }

        SUBCASE("running after restart")
        {
            sw.start();
            manual_clock::advance(5ms);
            sw.restart();

            CHECK(sw.running());
            CHECK(sw.elapsed() == 0ns);

            manual_clock::advance(2ms);
            CHECK(sw.elapsed() == 2ms);
        }
    }

    TEST_CASE("elapsed<Duration>")
    {
        manual_clock::reset();
        stopwatch_test sw;

        SUBCASE("default")
        {
            sw.start();
            manual_clock::advance(2500ms);

            CHECK(sw.elapsed<std::chrono::seconds>() == 2s);
            CHECK(sw.elapsed<std::chrono::milliseconds>() == 2500ms);
        }
    }
}
