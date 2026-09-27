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

#include <filesystem>
#include <mutex>

#include <cstdint>

#include "vfs/task/progress.hxx"

vfs::progress::file_scope::file_scope(progress& owner) noexcept : owner_(owner) {}

vfs::progress::file_scope::~file_scope()
{
    owner_.end_file(completed_);
}

void
vfs::progress::file_scope::add_bytes(const std::uint64_t bytes) noexcept
{
    owner_.add_file_bytes(bytes);
}

void
vfs::progress::file_scope::complete() noexcept
{
    completed_ = true;
}

vfs::progress::scanning_scope::scanning_scope(progress& owner) noexcept : owner_(owner)
{
    owner_.set_scanning(true);
}

vfs::progress::scanning_scope::~scanning_scope()
{
    owner_.set_scanning(false);
}

vfs::progress::scanning_scope
vfs::progress::scan_scope() noexcept
{
    return scanning_scope(*this);
}

void
vfs::progress::set_scanning(const bool value) noexcept
{
    scanning_ = value;
}

void
vfs::progress::add_total(const std::uint64_t items, const std::uint64_t bytes) noexcept
{
    items_total_ += items;
    bytes_total_ += bytes;
}

void
vfs::progress::mark_done(const std::uint64_t items, const std::uint64_t bytes) noexcept
{
    items_done_ += items;
    bytes_done_ += bytes;
}

vfs::progress::file_scope
vfs::progress::track_file(const std::filesystem::path& source,
                          const std::filesystem::path& destination, const std::uint64_t size)
{
    begin_file(source, destination, size);
    return file_scope(*this);
}

void
vfs::progress::begin_file(const std::filesystem::path& source,
                          const std::filesystem::path& destination, const std::uint64_t size)
{
    file_done_ = 0;
    file_total_ = size;

    std::scoped_lock lock(mutex_);
    current_ = file_progress{.source = source, .destination = destination};
}

void
vfs::progress::end_file(const bool completed) noexcept
{
    {
        std::scoped_lock lock(mutex_);
        current_.reset();
    }
    file_done_ = 0;
    file_total_ = 0;

    if (completed)
    {
        items_done_ += 1;
    }
}

void
vfs::progress::add_file_bytes(const std::uint64_t bytes) noexcept
{
    file_done_ += bytes;
    bytes_done_ += bytes;
}

vfs::task_progress
vfs::progress::snapshot() const
{
    task_progress result;
    result.items_done = items_done_;
    result.items_total = items_total_;
    result.bytes_done = bytes_done_;
    result.bytes_total = bytes_total_;
    result.scanning = scanning_;

    {
        std::scoped_lock lock(mutex_);
        result.current = current_;
    }
    if (result.current)
    {
        result.current->bytes_done = file_done_;
        result.current->bytes_total = file_total_;
    }
    return result;
}
