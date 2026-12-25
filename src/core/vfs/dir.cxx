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

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <unordered_set>
#include <vector>

#include <pthread.h>

#include <glibmm.h>
#include <gtkmm.h>

#include <ztd/ztd.hxx>

#include "vfs/dir.hxx"
#include "vfs/file.hxx"

#include "vfs/thumbnails/manager.hxx"
#include "vfs/thumbnails/utils.hxx"
#include "vfs/utils/file-ops.hxx"

#include "logger.hxx"

namespace
{
ztd::smart_cache<std::filesystem::path, vfs::dir> dir_smart_cache;
}

vfs::dir::dir(const std::filesystem::path& path) noexcept
    : path_(path),
      notifier_(path_, {
                           notify::event::create,
                           notify::event::moved_to,
                           notify::event::delete_self,
                           notify::event::delete_sub,
                           notify::event::moved_from,
                           notify::event::umount,
                           notify::event::modify,
                           notify::event::attrib,
                       })
{
    // logger::debug<logger::vfs>("vfs::dir::dir({})   {}", logger::utils::ptr(this), path_);

    update_avoid_changes();

    // create events
    notifier_.signal_create().connect([this](const auto& p) { on_file_created(p); });
    notifier_.signal_moved_to().connect([this](const auto& p) { on_file_created(p); });
    // delete events
    notifier_.signal_delete().connect([this](const auto& p) { on_file_deleted(p); });
    notifier_.signal_moved_from().connect([this](const auto& p) { on_file_deleted(p); });
    // modify events
    notifier_.signal_modify().connect([this](const auto& p) { on_file_changed(p); });
    notifier_.signal_attrib().connect([this](const auto& p) { on_file_changed(p); });
    // self event
    notifier_.signal_delete_self().connect([this](const auto& p) { on_self_deleted(p); });
    notifier_.signal_umount().connect([this](const auto& p) { on_self_deleted(p); });

    thumbnail_manager_.signal_thumbnail_created().connect([this](auto f)
                                                          { signal_thumbnail_loaded().emit(f); });
}

vfs::dir::~dir() noexcept
{
    // logger::debug<logger::vfs>("vfs::dir::~dir({})  {}", logger::utils::ptr(this), path_);

    thumbnail_manager_thread_.request_stop();
    notifier_thread_.request_stop();
    loader_thread_.request_stop();
}

std::shared_ptr<vfs::dir>
vfs::dir::create(const std::filesystem::path& path, const bool permanent) noexcept
{
    std::shared_ptr<vfs::dir> dir = nullptr;
    if (dir_smart_cache.contains(path))
    {
        dir = dir_smart_cache.at(path);
        // logger::debug<logger::vfs>("vfs::dir::dir({}) cache   {}", logger::utils::ptr(dir.get()), path);
    }
    else
    {
        struct hack : public vfs::dir
        {
            hack(const std::filesystem::path& path) : dir(path) {}
        };

        dir = dir_smart_cache.create(
            path,
            [&path]() { return std::make_shared<hack>(path); },
            permanent);
        // logger::debug<logger::vfs>("vfs::dir::dir({}) new     {}", logger::utils::ptr(dir.get()), path);
    }
    // logger::debug<logger::vfs>("vfs::dir::dir({})     {}", logger::utils::ptr(dir.get()), path);
    return dir;
}

void
vfs::dir::load() noexcept
{
    if (initialized_)
    {
        if (!load_running_)
        {
            signal_directory_loaded().emit();
        }

        return;
    }
    initialized_ = true;
    load_running_ = true;

    notifier_thread_ = std::jthread([this](std::stop_token stoken) { notifier_.run(stoken); });
    pthread_setname_np(notifier_thread_.native_handle(), "notifier");

    thumbnail_manager_thread_ =
        std::jthread([this](std::stop_token stoken) { thumbnail_manager_.run(stoken); });
    pthread_setname_np(thumbnail_manager_thread_.native_handle(), "thumbnails");

    loader_thread_ = std::jthread([this](std::stop_token stoken) { load_thread(stoken); });
    pthread_setname_np(loader_thread_.native_handle(), "loader");
}

const std::filesystem::path&
vfs::dir::path() const noexcept
{
    return path_;
}

std::vector<std::shared_ptr<vfs::file>>
vfs::dir::files() const noexcept
{
    std::shared_lock lock(files_mutex_);
    return files_;
}

bool
vfs::dir::avoid_changes() const noexcept
{
    return avoid_changes_;
}

u64
vfs::dir::hidden_files() const noexcept
{
    return xhidden_count_;
}

void
vfs::dir::update_avoid_changes() noexcept
{
    // TODO
    // avoid_changes_ = vfs::volume_dir_avoid_changes(path_);
}

void
vfs::dir::load_user_hidden_files() noexcept
{
    const auto hidden_path = path_ / ".hidden";

    if (!std::filesystem::is_regular_file(hidden_path))
    {
        user_hidden_files_ = std::nullopt;
        return;
    }

    const auto buffer = vfs::utils::read_file(hidden_path);
    if (!buffer)
    {
        logger::error<logger::vfs>("Failed to read .hidden file: {} {}",
                                   hidden_path,
                                   buffer.error().message());
        user_hidden_files_ = std::nullopt;
        return;
    }

    std::unordered_set<std::filesystem::path> hidden;
    for (const std::filesystem::path file : ztd::split(*buffer, "\n"))
    {
        if (file.is_absolute())
        {
            logger::warn<logger::vfs>("Absolute path ignored in {}", hidden_path);
            continue;
        }

        hidden.insert(file.filename());
    }

    user_hidden_files_ = std::move(hidden);
}

bool
vfs::dir::is_file_user_hidden(const std::filesystem::path& path) const noexcept
{
    if (!user_hidden_files_)
    {
        return false;
    }

    const auto filename = path.filename();

    return std::ranges::any_of(*user_hidden_files_,
                               [&filename](const auto& hide_filename)
                               { return filename == hide_filename; });
}

void
vfs::dir::load_thread(std::stop_token stoken) noexcept
{
    // logger::debug<logger::vfs>("vfs::dir::load_thread({})   {}", logger::utils::ptr(this), path_);

    std::scoped_lock lock(loader_mutex_);

    xhidden_count_ = 0;

    // load this dirs .hidden file
    load_user_hidden_files();

    std::vector<std::shared_ptr<vfs::file>> files;
    files.reserve(4096);

    for (const auto& dfile : std::filesystem::directory_iterator(path_))
    {
        if (stoken.stop_requested())
        {
            load_running_ = false;
            return;
        }

        if (is_file_user_hidden(dfile.path()))
        {
            xhidden_count_ += 1;
            continue;
        }

        auto file = vfs::file::create(dfile.path());
        if (file)
        {
            files.push_back(file);

            for (const auto size : thumbnail_sizes_)
            {
                load_thumbnail(file, size);
            }
        }
    }

    {
        std::unique_lock files_lock(files_mutex_);
        files_ = std::move(files);
    }

    load_running_ = false;

    signal_directory_loaded().emit();
}

void
vfs::dir::refresh() noexcept
{
    if (!initialized_ || load_running_.exchange(true))
    {
        return;
    }

    loader_thread_ = std::jthread(
        [this, previous = std::move(loader_thread_)](std::stop_token stoken) mutable
        {
            if (previous.joinable())
            {
                previous.join();
            }
            refresh_thread(stoken);
        });
    pthread_setname_np(loader_thread_.native_handle(), "loader");
}

void
vfs::dir::refresh_thread(std::stop_token stoken) noexcept
{
    std::scoped_lock lock(loader_mutex_);

    xhidden_count_ = 0;

    // reload this dirs .hidden file
    load_user_hidden_files();

    for (const auto& dfile : std::filesystem::directory_iterator(path_))
    {
        if (stoken.stop_requested())
        {
            load_running_ = false;
            return;
        }

        // Check if new files are hidden
        if (is_file_user_hidden(dfile.path()))
        {
            xhidden_count_ += 1;
            continue;
        }

        const auto filename = dfile.path().filename();
        bool exists = false;
        {
            std::shared_lock lock(files_mutex_);
            exists = find_file(filename) != nullptr;
        }
        if (!exists)
        {
            on_file_created(filename);
        }
    }

    std::vector<std::filesystem::path> hidden_files;
    {
        std::shared_lock files_lock(files_mutex_);
        for (const auto& file : files_)
        {
            if (stoken.stop_requested())
            {
                load_running_ = false;
                return;
            }

            // Check if existing files have been hidden
            if (is_file_user_hidden(file->path()))
            {
                hidden_files.push_back(file->path());
                xhidden_count_ += 1;
                continue;
            }

            for (const auto size : thumbnail_sizes_)
            {
                load_thumbnail(file, size);
            }
        }
    }

    for (const auto& hidden : hidden_files)
    {
        on_file_deleted(hidden);
    }

    load_running_ = false;

    signal_directory_refresh().emit();
}

std::shared_ptr<vfs::file>
vfs::dir::find_file(const std::filesystem::path& filename) const noexcept
{
    const auto it =
        std::ranges::find_if(files_,
                             [&filename](const auto& file) { return file->name() == filename; });
    return (it != files_.cend()) ? *it : nullptr;
}

bool
vfs::dir::add_hidden(const std::shared_ptr<vfs::file>& file) noexcept
{
    if (!user_hidden_files_)
    {
        user_hidden_files_ = std::unordered_set<std::filesystem::path>{};
    }

    user_hidden_files_->insert(file->name().data());

    return write_hidden();
}

bool
vfs::dir::add_hidden(std::span<const std::shared_ptr<vfs::file>> files) noexcept
{
    if (!user_hidden_files_)
    {
        user_hidden_files_ = std::unordered_set<std::filesystem::path>{};
    }

    for (const auto& file : files)
    {
        user_hidden_files_->insert(file->name().data());
    }

    return write_hidden();
}

bool
vfs::dir::write_hidden() const noexcept
{
    if (!user_hidden_files_)
    {
        logger::debug<logger::vfs>("Trying to write an empty .hidden file");
        return true;
    }

    std::string text;
    for (const auto& path : *user_hidden_files_)
    {
        text += path;
        text += '\n';
    }

    return vfs::utils::write_file(path_ / ".hidden", text) == vfs::error_code::none;
}

void
vfs::dir::set_thumbnail_size(const std::int32_t size) noexcept
{
    thumbnail_sizes_.insert(vfs::thumbnail::get_spec_size(size));
}

void
vfs::dir::enable_thumbnails(const bool enabled) noexcept
{
    enable_thumbnails_ = enabled;
}

void
vfs::dir::load_thumbnails(const std::int32_t size) noexcept
{
    if (!enable_thumbnails_)
    {
        return;
    }

    std::shared_lock lock(files_mutex_);
    const auto thumbnail_size = vfs::thumbnail::get_spec_size(size);
    for (const auto& file : files_)
    {
        load_thumbnail(file, thumbnail_size);
    }
}

void
vfs::dir::load_thumbnail(const std::shared_ptr<vfs::file>& file,
                         const vfs::thumbnail::thumbnail_size size) noexcept
{
    if (enable_thumbnails_)
    {
        // logger::debug<logger::vfs>("vfs::dir::load_thumbnail()  {}", file->name());
        thumbnail_manager_.request({file, size});
    }
}

void
vfs::dir::unload_thumbnails(const std::int32_t size) noexcept
{
    (void)size;
#if 0 // TODO
    std::shared_lock lock(files_mutex_);
    for (const auto& file : files_)
    {
        file->unload_thumbnail(size);
    }
#endif
}

bool
vfs::dir::is_loading() const noexcept
{
    return load_running_;
}

bool
vfs::dir::is_loaded() const noexcept
{
    return initialized_ && !load_running_;
}

bool
vfs::dir::is_directory_empty() const noexcept
{
    std::shared_lock lock(files_mutex_);
    return files_.empty();
}

void
vfs::dir::notify_file_change() noexcept
{
    static constexpr std::chrono::milliseconds debounce{500};

    if (timer_running_.exchange(true))
    {
        return;
    }

    Glib::signal_timeout().connect_once(
        [weak = weak_from_this()]()
        {
            const auto self = weak.lock();
            if (!self)
            {
                return;
            }

            self->timer_running_ = false;

            if (self->load_running_)
            {
                self->notify_file_change();
                return;
            }

            self->update_deleted_files();
            self->update_changed_files();
            self->update_created_files();
        },
        static_cast<std::uint32_t>(debounce.count()),
        Glib::PRIORITY_LOW);
}

void
vfs::dir::update_deleted_files() noexcept
{
    std::unordered_set<std::filesystem::path> deleted;
    {
        std::scoped_lock lock(events_.deleted_mutex);
        if (events_.deleted.empty())
        {
            return;
        }
        deleted.swap(events_.deleted);
    }

    std::vector<std::shared_ptr<vfs::file>> deleted_files;
    {
        std::unique_lock files_lock(files_mutex_);
        for (const auto& filename : deleted)
        {
            auto file = find_file(filename);
            if (file)
            {
                std::erase_if(files_, [&](const auto& f) { return f == file; });
                deleted_files.push_back(file);
            }
        }
    }

    signal_files_deleted().emit(deleted_files);
}

void
vfs::dir::update_changed_files() noexcept
{
    std::unordered_set<std::filesystem::path> changed;
    {
        std::scoped_lock lock(events_.changed_mutex);
        if (events_.changed.empty())
        {
            return;
        }
        changed.swap(events_.changed);
    }

    std::vector<std::filesystem::path> deleted;
    std::vector<std::shared_ptr<vfs::file>> changed_files;
    {
        std::unique_lock files_lock(files_mutex_);
        for (const auto& filename : changed)
        {
            auto file = find_file(filename);
            if (file)
            {
                const bool updated = file->update();
                if (!updated)
                { // file no longer exists, need to trigger a delete event
                    deleted.push_back(file->path());
                    continue;
                }

                changed_files.push_back(file);
            }
        }
    }

    for (const auto& path : deleted)
    {
        on_file_deleted(path);
    }

    signal_files_changed().emit(changed_files);
}

void
vfs::dir::update_created_files() noexcept
{
    std::unordered_set<std::filesystem::path> created;
    {
        std::scoped_lock lock(events_.created_mutex);
        if (events_.created.empty())
        {
            return;
        }
        created.swap(events_.created);
    }

    std::vector<std::filesystem::path> changed;
    std::vector<std::shared_ptr<vfs::file>> created_files;
    {
        std::unique_lock files_lock(files_mutex_);
        for (const auto& filename : created)
        {
            const auto path = path_ / filename;
            if (!std::filesystem::exists(path))
            {
                continue;
            }

            if (is_file_user_hidden(filename))
            {
                xhidden_count_ += 1;
                continue;
            }

            if (!find_file(path.filename()))
            {
                auto file = vfs::file::create(path);
                if (file)
                {
                    files_.push_back(file);
                    created_files.push_back(file);

                    for (const auto size : thumbnail_sizes_)
                    {
                        load_thumbnail(file, size);
                    }
                }
            }
            else
            {
                logger::debug<logger::vfs>(
                    "vfs::dir::update_created_files({}) existing file in create event handler",
                    path);
                changed.push_back(path);
            }
        }
    }

    for (const auto& path : changed)
    {
        on_file_changed(path);
    }

    signal_files_created().emit(created_files);
}

void
vfs::dir::on_file_created(const std::filesystem::path& path) noexcept
{
    if (avoid_changes_)
    {
        return;
    }

    {
        std::scoped_lock lock(events_.created_mutex);
        events_.created.insert(path.filename());
    }

    notify_file_change();
}

void
vfs::dir::on_file_deleted(const std::filesystem::path& path) noexcept
{
    if (avoid_changes_)
    {
        return;
    }

    {
        std::scoped_lock lock(events_.deleted_mutex);
        events_.deleted.insert(path.filename());
    }

    notify_file_change();
}

void
vfs::dir::on_file_changed(const std::filesystem::path& path) noexcept
{
    if (avoid_changes_)
    {
        return;
    }

    if (path_ == path)
    { // Special Case: The directory itself was changed
        return;
    }

    {
        std::scoped_lock lock(events_.changed_mutex);
        events_.changed.insert(path.filename());
    }

    notify_file_change();
}

void
vfs::dir::on_self_deleted(const std::filesystem::path& path) noexcept
{
    if (path_ == path)
    {
        signal_directory_deleted().emit();
    }
}
