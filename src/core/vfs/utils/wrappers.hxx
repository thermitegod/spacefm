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

#include <expected>
#include <filesystem>
#include <system_error>
#include <utility>

#include <cstdint>

#include <sys/types.h>

#include <unistd.h>

namespace vfs
{
enum class symlink_mode : std::uint8_t
{
    follow,
    no_follow,
};

enum class access_mode : std::uint8_t
{
    exists = F_OK,
    read = R_OK,
    write = W_OK,
    execute = X_OK,
};

[[nodiscard]] constexpr access_mode
operator|(const access_mode lhs, const access_mode rhs) noexcept
{
    return static_cast<access_mode>(std::to_underlying(lhs) | std::to_underlying(rhs));
}

namespace utils
{
[[nodiscard]] std::expected<std::uint64_t, std::error_code>
mount_id(const std::filesystem::path& path,
         const symlink_mode mode = symlink_mode::no_follow) noexcept;

[[nodiscard]] std::error_code last_error() noexcept;
[[nodiscard]] std::error_code stream_error() noexcept;

[[nodiscard]] std::error_code chown(const std::filesystem::path& path, uid_t uid,
                                    gid_t gid) noexcept;
[[nodiscard]] std::error_code lchown(const std::filesystem::path& path, uid_t uid,
                                     gid_t gid) noexcept;
[[nodiscard]] std::error_code rename(const std::filesystem::path& from,
                                     const std::filesystem::path& to, bool replace) noexcept;
[[nodiscard]] std::error_code access(const std::filesystem::path& path,
                                     const access_mode mode = access_mode::exists,
                                     const symlink_mode symlink = symlink_mode::follow) noexcept;

[[nodiscard]] bool is_readable(const std::filesystem::path& path,
                               const symlink_mode symlink = symlink_mode::follow) noexcept;
[[nodiscard]] bool is_writable(const std::filesystem::path& path,
                               const symlink_mode symlink = symlink_mode::follow) noexcept;
[[nodiscard]] bool is_executable(const std::filesystem::path& path,
                                 const symlink_mode symlink = symlink_mode::follow) noexcept;
} // namespace utils
} // namespace vfs
