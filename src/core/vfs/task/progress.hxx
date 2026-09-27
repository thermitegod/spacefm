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
#include <filesystem>
#include <mutex>
#include <optional>
#include <utility>

#include <cstdint>

namespace vfs
{
struct file_progress final
{
    std::filesystem::path source;
    std::filesystem::path destination;
    std::uint64_t bytes_done = 0;
    std::uint64_t bytes_total = 0;
};

struct task_progress final
{
    std::uint64_t items_done = 0;
    std::uint64_t items_total = 0;
    std::uint64_t bytes_done = 0;
    std::uint64_t bytes_total = 0;
    bool scanning = false;
    std::optional<file_progress> current{std::nullopt};
};

class progress final
{
  public:
    class file_scope final
    {
      public:
        file_scope(const file_scope&) = delete;
        file_scope& operator=(const file_scope&) = delete;
        file_scope(file_scope&&) = delete;
        file_scope& operator=(file_scope&&) = delete;
        ~file_scope();

        void add_bytes(const std::uint64_t bytes) noexcept;
        void complete() noexcept;

      private:
        friend class progress;
        explicit file_scope(progress& owner) noexcept;

        progress& owner_;
        bool completed_ = false;
    };

    class scanning_scope final
    {
      public:
        scanning_scope(const scanning_scope&) = delete;
        scanning_scope& operator=(const scanning_scope&) = delete;
        scanning_scope(scanning_scope&&) = delete;
        scanning_scope& operator=(scanning_scope&&) = delete;
        ~scanning_scope();

      private:
        friend class progress;
        explicit scanning_scope(progress& owner) noexcept;

        progress& owner_;
    };

    [[nodiscard]] scanning_scope scan_scope() noexcept;

    void add_total(const std::uint64_t items, const std::uint64_t bytes) noexcept;

    void mark_done(const std::uint64_t items, const std::uint64_t bytes) noexcept;

    [[nodiscard]] file_scope track_file(const std::filesystem::path& source,
                                        const std::filesystem::path& destination,
                                        const std::uint64_t size);

    template<typename Fn>
    void
    run_tracked(const std::filesystem::path& source, Fn&& fn,
                const std::filesystem::path& destination = {})
    {
        auto file = track_file(source, destination, 0);
        std::forward<Fn>(fn)();
        file.complete();
    }

    [[nodiscard]] task_progress snapshot() const;

  private:
    void set_scanning(const bool value) noexcept;
    void begin_file(const std::filesystem::path& source, const std::filesystem::path& destination,
                    const std::uint64_t size);
    void end_file(const bool completed) noexcept;
    void add_file_bytes(const std::uint64_t bytes) noexcept;

    std::atomic<std::uint64_t> items_done_{0};
    std::atomic<std::uint64_t> items_total_{0};
    std::atomic<std::uint64_t> bytes_done_{0};
    std::atomic<std::uint64_t> bytes_total_{0};
    std::atomic<bool> scanning_{false};

    std::atomic<std::uint64_t> file_done_{0};
    std::atomic<std::uint64_t> file_total_{0};

    mutable std::mutex mutex_;
    std::optional<file_progress> current_;
};
} // namespace vfs
