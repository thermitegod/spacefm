/**
 * Copyright 2008 PCMan <pcman.tw@gmail.com>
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
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>

#include <cstdint>

#include <gdkmm.h>

#include <ztd/ztd.hxx>

#include "vfs/file.hxx"

#include "vfs/thumbnails/thumbnailer.hxx"
#include "vfs/thumbnails/utils.hxx"

namespace vfs::thumbnail
{
class manager final
{
  public:
    struct request_data final
    {
        std::shared_ptr<vfs::file> file;
        vfs::thumbnail::thumbnail_size size;
    };

    manager() noexcept;

    void request(const request_data& request) noexcept;

    void run(std::stop_token stoken) noexcept;
    void run_once(std::stop_token stoken) noexcept;

  private:
    struct pending_item final
    {
        std::weak_ptr<vfs::file> file;
        std::shared_ptr<vfs::thumbnail::thumbnailer> thumbnailer;
        vfs::thumbnail::thumbnail_size size;
        std::size_t retry_count;
    };

    struct work_item final
    {
        std::shared_ptr<vfs::file> file;
        std::shared_ptr<vfs::thumbnail::thumbnailer> thumbnailer;
        vfs::thumbnail::thumbnail_size size;
        std::size_t retry_count;
    };

    [[nodiscard]] std::optional<work_item> wait_for_work(std::stop_token stoken) noexcept;
    void schedule_retry(const work_item& work) noexcept;

    std::multimap<std::chrono::steady_clock::time_point, pending_item> pending_;
    std::mutex mutex_;
    std::condition_variable_any cv_;

    std::unordered_map<std::string_view, std::shared_ptr<vfs::thumbnail::thumbnailer>>
        thumbnailers_;

  public:
    [[nodiscard]] auto&
    signal_thumbnail_created() noexcept
    {
        return signal_thumbnail_created_;
    }

    sigc::signal<void(const std::shared_ptr<vfs::file>&)> signal_thumbnail_created_;
};
} // namespace vfs::thumbnail
