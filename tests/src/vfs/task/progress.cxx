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

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <cstdint>

#include "vfs/task/progress.hxx"

#include <doctest/doctest.h>

TEST_SUITE("vfs::progress")
{
    TEST_CASE("default state")
    {
        vfs::progress progress;
        const auto snap = progress.snapshot();

        CHECK(snap.items_done == 0);
        CHECK(snap.items_total == 0);
        CHECK(snap.bytes_done == 0);
        CHECK(snap.bytes_total == 0);
        CHECK_FALSE(snap.scanning);
        CHECK_FALSE(snap.current.has_value());
    }

    TEST_CASE("scan_scope")
    {
        vfs::progress progress;

        SUBCASE("scope alive")
        {
            CHECK_FALSE(progress.snapshot().scanning);

            {
                const auto scope = progress.scan_scope();
                CHECK(progress.snapshot().scanning);
            }

            CHECK_FALSE(progress.snapshot().scanning);
        }

        SUBCASE("reset on exception")
        {
            const auto scan = [&progress]
            {
                const auto scope = progress.scan_scope();
                throw std::runtime_error("scan failed");
            };

            CHECK_THROWS_AS(scan(), std::runtime_error);
            CHECK_FALSE(progress.snapshot().scanning);
        }

        SUBCASE("totals added while scanning")
        {
            {
                const auto scope = progress.scan_scope();
                progress.add_total(2, 200);

                const auto snap = progress.snapshot();
                CHECK(snap.scanning);
                CHECK(snap.items_total == 2);
                CHECK(snap.bytes_total == 200);
            }

            const auto snap = progress.snapshot();
            CHECK_FALSE(snap.scanning);
            CHECK(snap.items_total == 2);
            CHECK(snap.bytes_total == 200);
        }

        SUBCASE("sequential scopes")
        {
            {
                const auto scope = progress.scan_scope();
            }
            CHECK_FALSE(progress.snapshot().scanning);

            {
                const auto scope = progress.scan_scope();
                CHECK(progress.snapshot().scanning);
            }
            CHECK_FALSE(progress.snapshot().scanning);
        }
    }

    TEST_CASE("add_total")
    {
        vfs::progress progress;

        SUBCASE("sets totals")
        {
            progress.add_total(3, 1024);
            const auto snap = progress.snapshot();
            CHECK(snap.items_total == 3);
            CHECK(snap.bytes_total == 1024);
            CHECK(snap.items_done == 0);
            CHECK(snap.bytes_done == 0);
        }

        SUBCASE("accumulates")
        {
            constexpr std::uint64_t loop = 1000;
            constexpr std::uint64_t size = 100;

            for (std::uint64_t i = 0; i < loop; ++i)
            {
                progress.add_total(1, size);
            }
            const auto snap = progress.snapshot();
            CHECK(snap.items_total == loop);
            CHECK(snap.bytes_total == loop * size);
            CHECK(snap.items_done == 0);
            CHECK(snap.bytes_done == 0);
        }

        SUBCASE("zero bytes")
        {
            progress.add_total(0, 0);
            const auto snap = progress.snapshot();
            CHECK(snap.items_total == 0);
            CHECK(snap.bytes_total == 0);
        }

        SUBCASE("items without bytes")
        {
            progress.add_total(5, 0);
            const auto snap = progress.snapshot();
            CHECK(snap.items_total == 5);
            CHECK(snap.bytes_total == 0);
        }
    }

    TEST_CASE("mark_done")
    {
        vfs::progress progress;

        SUBCASE("done counters")
        {
            progress.mark_done(1, 512);
            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 1);
            CHECK(snap.bytes_done == 512);
            CHECK(snap.items_total == 0);
            CHECK(snap.bytes_total == 0);
            CHECK_FALSE(snap.current.has_value());
        }

        SUBCASE("accumulates")
        {
            constexpr std::uint64_t loop = 1000;
            constexpr std::uint64_t size = 100;

            for (std::uint64_t i = 0; i < loop; ++i)
            {
                progress.mark_done(1, size);
            }
            const auto snap = progress.snapshot();
            CHECK(snap.items_total == 0);
            CHECK(snap.bytes_total == 0);
            CHECK(snap.items_done == loop);
            CHECK(snap.bytes_done == loop * size);
        }

        SUBCASE("mix mark_done / track_file")
        {
            const std::filesystem::path src = "/src/a";
            const std::filesystem::path dst = "/dst/b";

            auto file = progress.track_file(src, dst, 100);
            file.add_bytes(40);
            progress.mark_done(1, 500);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == 40);
            CHECK(snap.current->bytes_total == 100);
            CHECK(snap.bytes_done == 540);
            CHECK(snap.items_done == 1);
        }

        SUBCASE("skipped files only")
        {
            progress.add_total(3, 300);
            progress.mark_done(3, 300);
            const auto snap = progress.snapshot();
            CHECK(snap.items_done == snap.items_total);
            CHECK(snap.bytes_done == snap.bytes_total);
        }

        SUBCASE("items without bytes")
        {
            progress.add_total(2, 0);
            progress.mark_done(2, 0);
            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 2);
            CHECK(snap.bytes_done == 0);
        }
    }

    TEST_CASE("track_file")
    {
        const std::filesystem::path src = "/src/a";
        const std::filesystem::path dst = "/dst/b";

        vfs::progress progress;

        SUBCASE("current file info")
        {
            auto file = progress.track_file(src, dst, 4096);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->source == src);
            CHECK(snap.current->destination == dst);
            CHECK(snap.current->bytes_done == 0);
            CHECK(snap.current->bytes_total == 4096);
        }

        SUBCASE("task counters unchanged")
        {
            auto file = progress.track_file(src, dst, 4096);

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 0);
            CHECK(snap.items_total == 0);
            CHECK(snap.bytes_done == 0);
            CHECK(snap.bytes_total == 0);
        }

        SUBCASE("zero size file")
        {
            auto file = progress.track_file(src, dst, 0);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_total == 0);
            CHECK(snap.current->bytes_done == 0);
        }

        SUBCASE("empty paths")
        {
            auto file = progress.track_file({}, {}, 10);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->source.empty());
            CHECK(snap.current->destination.empty());
        }

        SUBCASE("cleared at scope end")
        {
            {
                auto file = progress.track_file(src, dst, 100);
                CHECK(progress.snapshot().current.has_value());
            }
            CHECK_FALSE(progress.snapshot().current.has_value());
        }

        SUBCASE("cleared on exception")
        {
            const auto track = [&]
            {
                auto file = progress.track_file(src, dst, 100);
                file.add_bytes(10);
                throw std::runtime_error("copy failed");
            };

            CHECK_THROWS_AS(track(), std::runtime_error);

            const auto snap = progress.snapshot();
            CHECK_FALSE(snap.current.has_value());
            CHECK(snap.items_done == 0);
            CHECK(snap.bytes_done == 10);
        }

        SUBCASE("new file resets progress")
        {
            const std::filesystem::path src2 = "/src/c";
            const std::filesystem::path dst2 = "/dst/d";

            {
                auto file = progress.track_file(src, dst, 4096);
                file.add_bytes(2048);
                file.complete();
            }

            auto next = progress.track_file(src2, dst2, 500);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->source == src2);
            CHECK(snap.current->destination == dst2);
            CHECK(snap.current->bytes_done == 0);
            CHECK(snap.current->bytes_total == 500);

            CHECK(snap.bytes_done == 2048);
            CHECK(snap.items_done == 1);
        }
    }

    TEST_CASE("run_tracked")
    {
        const std::filesystem::path src = "/src/a";
        const std::filesystem::path dst = "/dst/b";

        vfs::progress progress;

        SUBCASE("counts one done item")
        {
            progress.add_total(1, 0);
            progress.run_tracked(src, [] {});

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 1);
            CHECK(snap.items_total == 1);
            CHECK(snap.bytes_done == 0);
            CHECK(snap.bytes_total == 0);
            CHECK_FALSE(snap.current.has_value());
        }

        SUBCASE("runs once")
        {
            int calls = 0;
            progress.run_tracked(src, [&calls] { ++calls; });
            CHECK(calls == 1);
        }

        SUBCASE("current file is set on run")
        {
            vfs::task_progress during;
            progress.run_tracked(src, [&] { during = progress.snapshot(); }, dst);

            REQUIRE(during.current.has_value());
            CHECK(during.current->source == src);
            CHECK(during.current->destination == dst);
            CHECK(during.current->bytes_done == 0);
            CHECK(during.current->bytes_total == 0);
            CHECK(during.items_done == 0);
        }

        SUBCASE("destination is empty by default")
        {
            vfs::task_progress during;
            progress.run_tracked(src, [&] { during = progress.snapshot(); });

            REQUIRE(during.current.has_value());
            CHECK(during.current->source == src);
            CHECK(during.current->destination.empty());
        }

        SUBCASE("not counted when throws")
        {
            CHECK_THROWS_AS(progress.run_tracked(src, [] { throw std::runtime_error("failed"); }),
                            std::runtime_error);

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 0);
            CHECK_FALSE(snap.current.has_value());
        }

        SUBCASE("accumulates")
        {
            constexpr std::uint64_t loop = 100;

            progress.add_total(loop, 0);
            for (std::uint64_t i = 0; i < loop; ++i)
            {
                progress.run_tracked(src, [] {});
            }

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == loop);
            CHECK(snap.items_done == snap.items_total);
        }

        SUBCASE("mix with track_file")
        {
            {
                auto file = progress.track_file(src, dst, 100);
                file.add_bytes(100);
                file.complete();
            }
            progress.run_tracked(src, [] {});

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 2);
            CHECK(snap.bytes_done == 100);
        }
    }

    TEST_CASE("file_scope::add_bytes")
    {
        vfs::progress progress;

        SUBCASE("task byte counters")
        {
            auto file = progress.track_file("/src/a", "/dst/b", 1000);
            file.add_bytes(250);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == 250);
            CHECK(snap.bytes_done == 250);
        }

        SUBCASE("accumulates")
        {
            auto file = progress.track_file("/src/a", "/dst/b", 1000);
            for (int i = 0; i < 5; ++i)
            {
                file.add_bytes(100);
            }

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == 500);
            CHECK(snap.bytes_done == 500);
        }

        SUBCASE("zero bytes")
        {
            auto file = progress.track_file("/src/a", "/dst/b", 1000);
            file.add_bytes(0);
            file.add_bytes(0);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == 0);
            CHECK(snap.bytes_done == 0);
        }

        SUBCASE("multiple files")
        {
            {
                auto file = progress.track_file("/src/a", "/dst/b", 1000);
                file.add_bytes(1000);
                file.complete();
            }

            auto file = progress.track_file("/c", "/d", 100);
            file.add_bytes(50);

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == 50);
            CHECK(snap.bytes_done == 1050);
        }
    }

    TEST_CASE("file_scope end")
    {
        const std::filesystem::path src = "/src/a";
        const std::filesystem::path dst = "/dst/b";

        vfs::progress progress;

        SUBCASE("completed")
        {
            {
                auto file = progress.track_file(src, dst, 100);
                file.add_bytes(100);
                file.complete();

                CHECK(progress.snapshot().items_done == 0);
            }

            const auto snap = progress.snapshot();
            CHECK_FALSE(snap.current.has_value());
            CHECK(snap.items_done == 1);
            CHECK(snap.bytes_done == 100);
        }

        SUBCASE("not completed (failed / cancelled)")
        {
            {
                auto file = progress.track_file(src, dst, 100);
                file.add_bytes(30);
            }

            const auto snap = progress.snapshot();
            CHECK_FALSE(snap.current.has_value());
            CHECK(snap.items_done == 0);
            CHECK(snap.bytes_done == 30);
        }

        SUBCASE("complete() is idempotent")
        {
            {
                auto file = progress.track_file(src, dst, 10);
                file.complete();
                file.complete();
            }
            CHECK(progress.snapshot().items_done == 1);
        }
    }

    TEST_CASE("snapshot")
    {
        vfs::progress progress;

        SUBCASE("does not update")
        {
            progress.add_total(2, 200);
            const auto before = progress.snapshot();

            progress.mark_done(1, 100);
            const auto scope = progress.scan_scope();

            CHECK(before.items_done == 0);
            CHECK(before.bytes_done == 0);
            CHECK_FALSE(before.scanning);

            const auto after = progress.snapshot();
            CHECK(after.items_done == 1);
            CHECK(after.bytes_done == 100);
            CHECK(after.scanning);
        }

        SUBCASE("does not update current file")
        {
            auto file = progress.track_file("/src/a", "/dst/b", 100);
            file.add_bytes(10);

            const auto before = progress.snapshot();
            file.add_bytes(20);

            REQUIRE(before.current.has_value());
            CHECK(before.current->bytes_done == 10);

            const auto after = progress.snapshot();
            REQUIRE(after.current.has_value());
            CHECK(after.current->bytes_done == 30);
        }

        SUBCASE("equal")
        {
            progress.add_total(1, 10);
            auto file = progress.track_file("/src/a", "/dst/b", 10);
            file.add_bytes(5);

            const auto s1 = progress.snapshot();
            const auto s2 = progress.snapshot();

            CHECK(s1.items_done == s2.items_done);
            CHECK(s1.items_total == s2.items_total);
            CHECK(s1.bytes_done == s2.bytes_done);
            CHECK(s1.bytes_total == s2.bytes_total);
            CHECK(s1.scanning == s2.scanning);
            REQUIRE(s1.current.has_value());
            REQUIRE(s2.current.has_value());
            CHECK(s1.current->source == s2.current->source);
            CHECK(s1.current->destination == s2.current->destination);
            CHECK(s1.current->bytes_done == s2.current->bytes_done);
            CHECK(s1.current->bytes_total == s2.current->bytes_total);
        }
    }

    TEST_CASE("threads")
    {
        constexpr std::int32_t thread_count = 8;
        constexpr std::int32_t iterations = 10000;
        constexpr std::uint64_t total_calls = std::uint64_t{thread_count} * iterations;

        vfs::progress progress;

        SUBCASE("concurrent add_total()")
        {
            constexpr std::uint64_t file_size = 1024;

            {
                std::vector<std::jthread> threads;
                for (std::int32_t t = 0; t < thread_count; ++t)
                {
                    threads.emplace_back(
                        [&progress]
                        {
                            for (std::int32_t i = 0; i < iterations; ++i)
                            {
                                progress.add_total(1, file_size);
                            }
                        });
                }
            }

            const auto snap = progress.snapshot();
            CHECK(snap.items_total == total_calls);
            CHECK(snap.bytes_total == total_calls * file_size);
        }

        SUBCASE("concurrent mark_done()")
        {
            constexpr std::uint64_t file_size = 1024;

            {
                std::vector<std::jthread> threads;
                for (std::int32_t t = 0; t < thread_count; ++t)
                {
                    threads.emplace_back(
                        [&progress]
                        {
                            for (std::int32_t i = 0; i < iterations; ++i)
                            {
                                progress.mark_done(1, file_size);
                            }
                        });
                }
            }

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == total_calls);
            CHECK(snap.bytes_done == total_calls * file_size);
        }

        SUBCASE("concurrent add_bytes()")
        {
            const std::filesystem::path src = "/src/a";
            const std::filesystem::path dst = "/dst/b";

            constexpr std::uint64_t chunk = 1024;
            constexpr std::uint64_t expected = total_calls * chunk;

            auto file = progress.track_file(src, dst, expected);
            {
                std::vector<std::jthread> threads;
                for (std::int32_t t = 0; t < thread_count; ++t)
                {
                    threads.emplace_back(
                        [&file]
                        {
                            for (std::int32_t i = 0; i < iterations; ++i)
                            {
                                file.add_bytes(chunk);
                            }
                        });
                }
            }

            const auto snap = progress.snapshot();
            REQUIRE(snap.current.has_value());
            CHECK(snap.current->bytes_done == expected);
            CHECK(snap.bytes_done == expected);
        }

        SUBCASE("snapshots consistent")
        {
            constexpr std::uint64_t file_size = 100'000;

            progress.add_total(1, file_size);

            std::atomic<bool> done{false};
            std::uint64_t last_bytes_done = 0;
            bool monotonic = true;
            bool within_total = true;
            bool file_within_total = true;
            bool finish_is_atomic = true;

            {
                std::jthread worker(
                    [&progress, &done]
                    {
                        const std::filesystem::path src = "/src/a";
                        const std::filesystem::path dst = "/dst/b";

                        {
                            auto file = progress.track_file(src, dst, file_size);
                            for (std::uint64_t i = 0; i < file_size; ++i)
                            {
                                file.add_bytes(1);
                            }
                            file.complete();
                        }
                        done = true;
                    });

                bool finished = false;
                while (!finished)
                {
                    finished = done;
                    const auto snap = progress.snapshot();

                    if (snap.bytes_done < last_bytes_done)
                    {
                        monotonic = false;
                    }
                    if (snap.bytes_done > snap.bytes_total)
                    {
                        within_total = false;
                    }
                    if (snap.current && snap.current->bytes_done > snap.current->bytes_total)
                    {
                        file_within_total = false;
                    }

                    if (!snap.current && snap.items_done == 1 && snap.bytes_done != file_size)
                    {
                        finish_is_atomic = false;
                    }
                    last_bytes_done = snap.bytes_done;
                }
            }

            CHECK(monotonic);
            CHECK(within_total);
            CHECK(file_within_total);
            CHECK(finish_is_atomic);

            const auto snap = progress.snapshot();
            CHECK(snap.items_done == 1);
            CHECK(snap.bytes_done == file_size);
            CHECK_FALSE(snap.current.has_value());
        }

        SUBCASE("scan_scope snapshots")
        {
            std::atomic<bool> stop{false};
            std::atomic<bool> saw_scanning{false};

            std::jthread reader(
                [&progress, &stop, &saw_scanning]
                {
                    while (!stop)
                    {
                        if (progress.snapshot().scanning)
                        {
                            saw_scanning = true;
                        }
                    }
                });

            for (std::int32_t i = 0; i < 1000; ++i)
            {
                const auto scope = progress.scan_scope();
                progress.add_total(1, 1);
            }
            stop = true;
            reader.join();

            const auto snap = progress.snapshot();
            CHECK_FALSE(snap.scanning);
            CHECK(snap.items_total == 1000);
            CHECK(snap.bytes_total == 1000);
        }
    }
}
