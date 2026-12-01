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

#include <cstdint>

#include <sys/types.h>

namespace vfs
{
enum class symlink_mode : std::uint8_t
{
    follow,
    no_follow,
};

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
} // namespace utils
} // namespace vfs
