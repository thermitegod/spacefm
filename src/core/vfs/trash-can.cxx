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
#include <expected>
#include <filesystem>
#include <format>
#include <sstream>
#include <string>
#include <system_error>

#include <unistd.h>

#include <glibmm.h>
#include <gtkmm.h>

#include <ztd/ztd.hxx>

#include "vfs/trash-can.hxx"
#include "vfs/user-dirs.hxx"

#include "vfs/utils/utils.hxx"
#include "vfs/utils/wrappers.hxx"

#include "logger.hxx"

vfs::trash_can::trash_can(const std::filesystem::path& topdir,
                          const std::filesystem::path& trash_path) noexcept
    : topdir_(topdir),
      trash_path_(trash_path),
      files_path_(trash_path_ / "files"),
      info_path_(trash_path_ / "info")
{
}

bool
vfs::trash_can::is_home() const noexcept
{
    return topdir_.empty();
}

std::expected<vfs::trash_can, std::error_code>
vfs::trash_can::create(const std::filesystem::path& path) noexcept
{
    const auto id = vfs::utils::mount_id(path);
    if (!id)
    {
        return std::unexpected(id.error());
    }

    const auto mount = ztd::statmount::create(*id);
    if (!mount)
    {
        return std::unexpected(std::make_error_code(std::errc::no_such_device));
    }

    const auto home_id = vfs::utils::mount_id(vfs::user::home());
    if (home_id && *home_id == *id)
    {
        return trash_can(std::filesystem::path{}, vfs::user::data() / "Trash");
    }
    const std::filesystem::path mount_point = mount->mount_point();
    return trash_can(mount_point, mount_point / std::format(".Trash-{}", ::getuid()));
}

std::error_code
vfs::trash_can::trash(const std::filesystem::path& path) const noexcept
{
    if (is_trash_dir(path))
    {
        return std::make_error_code(std::errc::operation_not_permitted);
    }

    if (const auto ec = create_trash_dir())
    {
        return ec;
    }

    const auto target_name = unique_filename(path);

    if (const auto ec = create_trash_info(path, target_name))
    {
        return ec;
    }

    if (const auto ec = move(path, target_name))
    {
        std::error_code ec_ignore;
        std::filesystem::remove(info_file(target_name), ec_ignore);
        return ec;
    }
    return {};
}

std::error_code
vfs::trash_can::restore(const std::filesystem::path& path) const noexcept
{
    std::error_code ec;

    std::filesystem::path trashed_path = path;
    if (path.extension() == ".trashinfo" &&
        std::filesystem::equivalent(path.parent_path(), info_path_, ec))
    {
        trashed_path = files_path_ / path.stem();
    }

    if (!trashed_path.has_filename() ||
        !std::filesystem::equivalent(trashed_path.parent_path(), files_path_, ec))
    {
        return std::make_error_code(std::errc::invalid_argument);
    }

    if (!std::filesystem::exists(std::filesystem::symlink_status(trashed_path, ec)))
    {
        return std::make_error_code(std::errc::no_such_file_or_directory);
    }

    const auto infofile = info_file(trashed_path.filename());
    const auto info = trashinfo_read(infofile);
    if (!info)
    {
        return std::make_error_code(std::errc::bad_message);
    }

    const auto dest_opt = original_path(*info);
    if (!dest_opt)
    {
        return std::make_error_code(std::errc::bad_message);
    }
    const auto& dest = *dest_opt;

    if (!dest.has_filename())
    {
        return std::make_error_code(std::errc::bad_message);
    }

    std::filesystem::create_directories(dest.parent_path(), ec);
    if (ec)
    {
        return ec;
    }

    if ((ec = vfs::utils::rename(trashed_path, dest, false)))
    {
        return ec;
    }

    std::error_code ignored;
    std::filesystem::remove(infofile, ignored);

    return {};
}

std::filesystem::path
vfs::trash_can::info_file(const std::filesystem::path& target_filename) const noexcept
{
    return info_path_ / target_filename += ".trashinfo";
}

bool
vfs::trash_can::empty() const noexcept
{
    std::error_code ec;

    if (!std::filesystem::is_directory(info_path_, ec) || ec)
    {
        return false;
    }

    const auto empty = std::filesystem::is_empty(info_path_, ec);
    if (ec)
    {
        return false;
    }

    return empty;
}

std::filesystem::path
vfs::trash_can::unique_filename(const std::filesystem::path& path) const noexcept
{
    return vfs::utils::unique_path(files_path_, path.filename(), "_").filename();
}

std::error_code
vfs::trash_can::create_trash_dir() const noexcept
{
    std::error_code ec;
    for (const auto dir : {&trash_path_, &files_path_, &info_path_})
    {
        const bool created = std::filesystem::create_directories(*dir, ec);
        if (ec)
        {
            return ec;
        }
        if (created)
        {
            std::filesystem::permissions(*dir, std::filesystem::perms::owner_all, ec);
            if (ec)
            {
                return ec;
            }
        }
    }
    return {};
}

std::error_code
vfs::trash_can::create_trash_info(const std::filesystem::path& path,
                                  const std::filesystem::path& target_filename) const noexcept
{
    std::filesystem::path value = path;
    if (!is_home())
    {
        auto relative = path.lexically_relative(topdir_);
        if (!relative.empty() && *relative.begin() != "..")
        {
            value = relative;
        }
    }

    return trashinfo_write(info_path_ / target_filename += ".trashinfo",
                           {.path = value, .time = std::chrono::system_clock::now()});
}

std::error_code
vfs::trash_can::move(const std::filesystem::path& path,
                     const std::filesystem::path& target_filename) const noexcept
{
    std::error_code ec;
    std::filesystem::rename(path, files_path_ / target_filename, ec);
    return ec;
}

bool
vfs::trash_can::is_trash_dir(const std::filesystem::path& path) const noexcept
{
    const auto relative = path.lexically_relative(trash_path_);
    return !relative.empty() && *relative.begin() != "..";
}

std::vector<vfs::trash_can>
vfs::trash_can::all() noexcept
{
    std::vector<trash_can> cans;
    for (const auto mount_id : *ztd::listmount::create())
    {
        const auto mount = ztd::statmount::create(mount_id);
        if (!mount)
        {
            continue;
        }

        auto can = create(mount->mount_point());
        if (!can)
        {
            continue;
        }

        std::error_code ignored;
        if (!std::filesystem::exists(can->trash_path_, ignored))
        {
            continue;
        }

        cans.push_back(std::move(*can));
    }

    std::ranges::sort(cans,
                      [](const auto& a, const auto& b)
                      {
                          if (a.is_home() != b.is_home())
                          {
                              return a.is_home();
                          }
                          return a.trash_path_ < b.trash_path_;
                      });

    return cans;
}

std::vector<vfs::trash_item>
vfs::trash_can::items() const noexcept
{
    std::vector<trash_item> items;

    std::error_code ec;
    std::filesystem::directory_iterator it(info_path_, ec);
    for (const std::filesystem::directory_iterator end; !ec && it != end; it.increment(ec))
    {
        const auto& infofile = it->path();
        if (infofile.extension() != ".trashinfo")
        {
            continue;
        }

        const auto info = trashinfo_read(infofile);
        if (!info)
        {
            continue;
        }

        const auto original = original_path(*info);
        if (!original)
        {
            continue;
        }

        items.push_back({
            .original_filename = info->path.filename(),
            .original_path = *original,

            .trash_path = files_path_ / infofile.stem(),
            .info_path = info_path_ / infofile.filename(),
            .time = info->time,
        });
    }
    return items;
}

std::optional<std::filesystem::path>
vfs::trash_can::original_path(const trashinfo& info) const noexcept
{
    std::filesystem::path dest = info.path;
    if (dest.is_relative())
    {
        if (is_home())
        {
            return std::nullopt;
        }

        dest = (topdir_ / dest).lexically_normal();

        const auto relative = dest.lexically_relative(topdir_);
        if (relative.empty() || *relative.begin() == "..")
        { // infofile cannot escape mount root by using ".."
            return std::nullopt;
        }
    }
    if (!dest.has_filename())
    {
        return std::nullopt;
    }
    return dest;
}

////////////////////////

std::error_code
vfs::trash(const std::filesystem::path& path) noexcept
{
    const auto can = vfs::trash_can::create(path);
    if (!can)
    {
        return can.error();
    }
    return can->trash(path);
}

std::error_code
vfs::trash(std::span<const std::filesystem::path> paths) noexcept
{
    std::error_code ec{};
    for (const auto& path : paths)
    {
        ec = vfs::trash(path);
        if (ec)
        {
            return ec;
        }
    }
    return ec;
}

std::error_code
vfs::trash_restore(const std::filesystem::path& path) noexcept
{
    const auto can = vfs::trash_can::create(path);
    if (!can)
    {
        return can.error();
    }
    return can->restore(path);
}

std::error_code
vfs::trash_restore(std::span<const std::filesystem::path> paths) noexcept
{
    std::error_code ec{};
    for (const auto& path : paths)
    {
        ec = vfs::trash_restore(path);
        if (ec)
        {
            return ec;
        }
    }
    return ec;
}

std::error_code
vfs::trashinfo_write(const std::filesystem::path& path, const vfs::trashinfo& info) noexcept
{
    try
    {
        const auto kf = Glib::KeyFile::create();
        kf->set_string("Trash Info", "Path", info.path.string());
        kf->set_string("Trash Info",
                       "DeletionDate",
                       std::format("{:%Y-%m-%dT%H:%M:%S}",
                                   std::chrono::floor<std::chrono::seconds>(info.time)));
        kf->save_to_file(path);
    }
    catch (const Glib::FileError& e)
    {
        return std::make_error_code(std::errc{e.code()});
    }
    catch (const Glib::Error&)
    {
        return std::make_error_code(std::errc::io_error);
    }
    return {};
}

std::optional<vfs::trashinfo>
vfs::trashinfo_read(const std::filesystem::path& path) noexcept
{
    if (path.extension() != ".trashinfo")
    {
        return std::nullopt;
    }

    try
    {
        const auto kf = Glib::KeyFile::create();
        if (!kf->load_from_file(path, Glib::KeyFile::Flags::NONE))
        {
            return std::nullopt;
        }

        trashinfo info{};
        info.path = kf->get_string("Trash Info", "Path");

        const auto date = kf->get_string("Trash Info", "DeletionDate");
        std::istringstream stream(date.raw());
        std::chrono::from_stream(stream, "%Y-%m-%dT%H:%M:%S", info.time);
        if (stream.fail())
        {
            return std::nullopt;
        }
        return info;
    }
    catch (const Glib::Error&)
    {
        return std::nullopt;
    }
}
