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

#include <concepts>
#include <filesystem>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <cstdint>

namespace vfs
{
enum class task_kind : std::uint8_t
{
    chmod,
    chown,
    copy,
    move,
    smart,
    rename,
    trash,
    trash_restore,
    remove,
    create_directory,
    create_file,
    create_symlink,
};

struct chmod_task final
{
    static constexpr auto kind = vfs::task_kind::chmod;

    std::filesystem::perms mode;
    std::filesystem::perm_options opts = std::filesystem::perm_options::replace;
    std::vector<std::filesystem::path> paths;
    // options
    bool recursive = false;
};

struct chown_task final
{
    static constexpr auto kind = vfs::task_kind::chown;

    std::string user;  // keep current owner if empty
    std::string group; // keep current group if empty
    std::vector<std::filesystem::path> paths;
    // options
    bool recursive = false;
};

struct copy_task final
{
    static constexpr auto kind = vfs::task_kind::copy;

    std::vector<std::filesystem::path> sources;
    std::filesystem::path destination;
};

struct move_task final
{
    static constexpr auto kind = vfs::task_kind::move;

    std::vector<std::filesystem::path> sources;
    std::filesystem::path destination;
};

struct smart_task final
{
    static constexpr auto kind = vfs::task_kind::smart;

    std::vector<std::filesystem::path> sources;
    std::filesystem::path destination;
};

struct rename_task final
{
    static constexpr auto kind = vfs::task_kind::rename;

    std::filesystem::path source;
    std::filesystem::path destination;
};

struct trash_task final
{
    static constexpr auto kind = vfs::task_kind::trash;

    std::vector<std::filesystem::path> paths;
};

struct trash_restore_task final
{
    static constexpr auto kind = vfs::task_kind::trash_restore;

    std::vector<std::filesystem::path> paths;
};

struct remove_task final
{
    static constexpr auto kind = vfs::task_kind::remove;

    std::vector<std::filesystem::path> paths;
};

struct create_directory_task final
{
    static constexpr auto kind = vfs::task_kind::create_directory;

    std::filesystem::path path;
};

struct create_file_task final
{
    static constexpr auto kind = vfs::task_kind::create_file;

    std::filesystem::path path;
};

struct create_symlink_task final
{
    static constexpr auto kind = vfs::task_kind::create_symlink;

    std::filesystem::path target;
    std::filesystem::path name;
    // options
    bool force = false;
};

template<typename T>
concept task_type =
    requires { requires std::same_as<std::remove_cv_t<decltype(T::kind)>, vfs::task_kind>; };

enum class collision_resolve : std::uint8_t
{
    overwrite,
    overwrite_all,
    skip,
    skip_all,
    rename,
    merge,
    cancel,
};

struct collision_answer final
{
    vfs::collision_resolve action = vfs::collision_resolve::cancel;
    // only used for collision_resolve::rename
    // std::optional<std::filesystem::path> new_name{std::nullopt};
    std::filesystem::path new_name;
};

struct task_collision final
{
    task_collision(
        std::filesystem::path src, std::filesystem::path dst,
        std::copyable_function<void(collision_resolve, std::filesystem::path) const> fn) noexcept
        : source(std::move(src)),
          destination(std::move(dst)),
          resolved(std::move(fn))
    {
    }

    task_collision(const task_collision&) = delete;
    task_collision& operator=(const task_collision&) = delete;
    task_collision(task_collision&&) = delete;
    task_collision& operator=(task_collision&&) = delete;

    ~task_collision() noexcept
    {
        if (resolved)
        {
            resolved(collision_resolve::cancel, {});
        }
    }

    std::filesystem::path source;
    std::filesystem::path destination;
    std::copyable_function<void(collision_resolve, std::filesystem::path) const> resolved;
};

struct task_error final
{
    std::uint64_t task_id;
    std::string message;
};
} // namespace vfs
