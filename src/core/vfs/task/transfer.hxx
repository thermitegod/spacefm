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

#include <filesystem>
#include <optional>

#include <cstdint>

#include <ztd/ztd.hxx>

#include "vfs/task/context.hxx"
#include "vfs/task/walk.hxx"

namespace vfs
{
enum class transfer_status : std::uint8_t
{
    done,
    stopped,
    needs_recursion,
};

struct transfer_options final
{
    bool overwrite = false;
    bool preserve_ownership = false;

    std::optional<vfs::scan_totals> known_totals{std::nullopt};
};

struct entry_info final
{
    ztd::lstat source;
    std::optional<ztd::lstat> destination{std::nullopt};
    bool destination_is_directory = false;

    void set_destination(const std::filesystem::path& path);
};

namespace transfer
{
[[nodiscard]] vfs::entry_info inspect(const std::filesystem::path& source,
                                      const std::filesystem::path& destination);

void enter_directory(const std::filesystem::path& source, const std::filesystem::path& destination,
                     const vfs::task_context& ctx);

void skip(const std::filesystem::path& path, const vfs::task_context& ctx,
          const std::optional<vfs::scan_totals>& known_totals = std::nullopt);

[[nodiscard]] vfs::transfer_status copy_entry(const std::filesystem::path& source,
                                              const std::filesystem::path& destination,
                                              const vfs::entry_info& info,
                                              const vfs::transfer_options& options,
                                              const vfs::task_context& ctx);

[[nodiscard]] vfs::transfer_status move_entry(const std::filesystem::path& source,
                                              const std::filesystem::path& destination,
                                              const vfs::entry_info& info,
                                              const vfs::transfer_options& options,
                                              const vfs::task_context& ctx);

void rename_entry(const std::filesystem::path& source, const std::filesystem::path& destination,
                  const vfs::entry_info& info, const bool overwrite);

void make_symlink(const std::filesystem::path& target, const std::filesystem::path& name,
                  const bool overwrite);
} // namespace transfer
} // namespace vfs
