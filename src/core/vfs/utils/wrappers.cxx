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
#include <ios>
#include <system_error>

#include <cerrno>

#include <sys/types.h>

#include <fcntl.h>
#include <unistd.h>

#include <ztd/ztd.hxx>

#include "vfs/utils/wrappers.hxx"

std::error_code
vfs::utils::last_error() noexcept
{
    return std::error_code(errno, std::generic_category());
}

std::error_code
vfs::utils::stream_error() noexcept
{
    if (const auto err = errno; err != 0)
    {
        return {err, std::generic_category()};
    }
    return std::make_error_code(std::io_errc::stream);
}

std::expected<std::uint64_t, std::error_code>
vfs::utils::mount_id(const std::filesystem::path& path, const symlink_mode mode) noexcept
{
    const auto stat =
        ztd::statx::create(path,
                           mode == symlink_mode::follow ? ztd::statx::symlink::follow
                                                        : ztd::statx::symlink::no_follow);
    if (!stat)
    {
        return std::unexpected(stat.error());
    }
    return stat->mount_id();
}

std::error_code
vfs::utils::chown(const std::filesystem::path& path, uid_t uid, gid_t gid) noexcept
{
    if (::chown(path.c_str(), uid, gid) == 0)
    {
        return {};
    }
    return {errno, std::generic_category()};
}

std::error_code
vfs::utils::lchown(const std::filesystem::path& path, uid_t uid, gid_t gid) noexcept
{
    if (::lchown(path.c_str(), uid, gid) == 0)
    {
        return {};
    }
    return {errno, std::generic_category()};
}

std::error_code
vfs::utils::rename(const std::filesystem::path& from, const std::filesystem::path& to,
                   bool replace) noexcept
{
    const std::uint32_t flags = replace ? 0 : RENAME_NOREPLACE;
    if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), flags) == 0)
    {
        return {};
    }
    return {errno, std::generic_category()};
}
