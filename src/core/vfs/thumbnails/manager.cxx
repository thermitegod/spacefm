/**
 * Copyright 2008 PCMan <pcman.tw@gmail.com>
 * Copyright 2015 OmegaPhil <OmegaPhil@startmail.com>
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
#include <array>
#include <chrono>
#include <mutex>
#include <stop_token>

#include <cstdint>

#include <glibmm.h>

#include <ztd/ztd.hxx>

#include "vfs/user-dirs.hxx"

#include "vfs/thumbnails/create.hxx"
#include "vfs/thumbnails/manager.hxx"
#include "vfs/thumbnails/thumbnailer.hxx"

#include "logger.hxx"

// #define STEP_RETRY

namespace
{
constexpr std::array retry_delays{
#if defined(STEP_RETRY)
    std::chrono::seconds{5},
    std::chrono::seconds{10},
    std::chrono::seconds{20},
    std::chrono::seconds{40},
    std::chrono::seconds{60},
#else
    std::chrono::seconds{5},
    std::chrono::seconds{5},
    std::chrono::seconds{5},
    std::chrono::seconds{5},
    std::chrono::seconds{5},
#endif
};
} // namespace

vfs::thumbnail::manager::manager() noexcept
{
    // logger::debug<logger::vfs>("vfs::thumbnail::manager::manager()   {}", logger::utils::ptr(this));

    const std::array<std::filesystem::path, 2> dirs{
        "/usr/share/thumbnailers",
        vfs::user::data() / "thumbnailers",
    };

    for (const auto& dir : dirs)
    {
        if (!std::filesystem::exists(dir) || !std::filesystem::is_directory(dir))
        {
            continue;
        }

        for (const auto& entry : std::filesystem::directory_iterator(dir))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".thumbnailer")
            {
                auto thumbnailer = vfs::thumbnail::thumbnailer::create(entry.path());
                if (!thumbnailer)
                {
                    continue;
                }

                // Blacklist gdk-pixbuf-thumbnailer;
                if (thumbnailer->exec().contains("gdk-pixbuf-thumbnailer"))
                {
                    // logger::warn<logger::vfs>("Blacklisted thumbnailer: {}", thumbnailer->path());
                    continue;
                }

                for (const auto& mime_type : thumbnailer->mime_types())
                {
                    // logger::debug<logger::vfs>("Registered thumbnailer for MIME type: {} -> {}", mime_type, thumbnailer->try_exec());
                    thumbnailers_[mime_type] = thumbnailer;
                }
            }
        }
    }
}

void
vfs::thumbnail::manager::request(const request_data& request) noexcept
{
    static const auto cache_root = vfs::thumbnail::cache_parent();
    if (std::ranges::starts_with(request.file->path(), cache_root))
    {
        // TODO use cache images directly
        return;
    }

    if (request.file->is_thumbnail_loaded(request.size))
    {
        return;
    }

    const auto it = thumbnailers_.find(request.file->mime_type()->type());
    if (it == thumbnailers_.cend())
    {
        // logger::debug<logger::vfs>("No registered thumbnailer for MIME type");
        return;
    }

    {
        std::scoped_lock lock(mutex_);
        pending_.emplace(std::chrono::steady_clock::now(),
                         pending_item{request.file, it->second, request.size, 0});
    }
    cv_.notify_one();
}

void
vfs::thumbnail::manager::run(std::stop_token stoken) noexcept
{
    while (!stoken.stop_requested())
    {
        run_once(stoken);
    }
}

void
vfs::thumbnail::manager::run_once(std::stop_token stoken) noexcept
{
    auto work = wait_for_work(stoken);
    if (!work)
    {
        return;
    }

    if (work->file->is_thumbnail_loaded(work->size))
    {
        return;
    }

    auto result = vfs::thumbnail::create(work->thumbnailer, work->file, work->size);
    if (!result)
    {
        if (result.error() == vfs::thumbnail::create_error::mtime)
        {
            schedule_retry(*work);
        }
        return;
    }

    // Slow down for debugging.
    // logger::debug<logger::vfs>("thumbnail loaded: {}", work->file->name());
    // std::this_thread::sleep_for(std::chrono::seconds(1));

    // since thumbnail generation can take an indeterminate amount of time there
    // needs to be another abort check before calling the callback.
    if (stoken.stop_requested())
    {
        return;
    }

    work->file->set_thumbnail(work->size, *result);
    signal_thumbnail_created().emit(work->file);
}

std::optional<vfs::thumbnail::manager::work_item>
vfs::thumbnail::manager::wait_for_work(std::stop_token stoken) noexcept
{
    std::unique_lock lock(mutex_);

    const auto is_due = [this]
    { return !pending_.empty() && pending_.begin()->first <= std::chrono::steady_clock::now(); };

    while (!stoken.stop_requested())
    {
        if (pending_.empty())
        {
            cv_.wait(lock, stoken, [this] { return !pending_.empty(); });
            continue;
        }

        if (!is_due())
        {
            const auto due = pending_.begin()->first;
            cv_.wait_until(lock, stoken, due, is_due);
            continue;
        }

        auto node = pending_.extract(pending_.begin());
        auto& pending = node.mapped();

        if (auto file = pending.file.lock())
        {
            return work_item{std::move(file),
                             std::move(pending.thumbnailer),
                             pending.size,
                             pending.retry_count};
        }
        // expired weak_ptr
    }

    return std::nullopt;
}

void
vfs::thumbnail::manager::schedule_retry(const work_item& work) noexcept
{
    if (work.retry_count >= retry_delays.size())
    {
        logger::debug<logger::vfs>("too many thumbnail retries for {}", work.file->path());
        return;
    }

    std::scoped_lock lock(mutex_);

    const auto now = std::chrono::steady_clock::now();

    const auto same_request = [&](const auto& item)
    {
        const auto& pending = item.second;
        return pending.size == work.size && !pending.file.owner_before(work.file) &&
               !work.file.owner_before(pending.file);
    };

    if (std::ranges::any_of(pending_.upper_bound(now), pending_.end(), same_request))
    {
        return;
    }

    pending_.emplace(now + retry_delays[work.retry_count],
                     pending_item{work.file, work.thumbnailer, work.size, work.retry_count + 1});
}
