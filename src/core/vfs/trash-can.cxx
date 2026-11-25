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

bool
vfs::trash_can::trash(const std::filesystem::path& path) noexcept
{
    const auto trash = create(path);
    if (!trash)
    {
        return false;
    }

    if (trash->is_trash_dir(path))
    {
        logger::warn<logger::vfs>("Refusing to trash a Trash Dir: {}", path);
        return false;
    }

    if (const auto ec = trash->create_trash_dir())
    {
        logger::error<logger::vfs>("Failed to create trash dir: {}", ec.message());
        return false;
    }

    const auto target_name = trash->unique_filename(path);

    if (const auto ec = trash->create_trash_info(path, target_name))
    {
        logger::error<logger::vfs>("Failed to write trash info file: {}", ec.message());
        return false;
    }

    if (const auto ec = trash->move(path, target_name))
    {
        logger::error<logger::vfs>("Failed to trash file: {}", ec.message());
        std::error_code ec_ignore;
        std::filesystem::remove(trash->info_path_ / target_name += ".trashinfo", ec_ignore);
        return false;
    }
    return true;
}

bool
vfs::trash_can::restore(const std::filesystem::path& path) noexcept
{
    (void)path;
    // NOOP
    return false;
}

void
vfs::trash_can::empty(const std::filesystem::path& path) noexcept
{
    (void)path;
    // NOOP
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
