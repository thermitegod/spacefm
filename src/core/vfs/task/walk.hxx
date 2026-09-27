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
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <cstdint>

#include "vfs/task/context.hxx"
#include "vfs/task/control.hxx"

namespace vfs
{
enum class walk_order : std::uint8_t
{
    pre,
    post,
};

struct walk_options final
{
    bool recursive = true;
    vfs::walk_order order = vfs::walk_order::pre;
    // either skip an item on error or error out
    bool lenient = false;
};

using walk_visitor =
    std::function_ref<void(const std::filesystem::path&, const std::filesystem::file_status&)>;

[[nodiscard]] bool task_walk(const std::filesystem::path& root, const vfs::walk_options& options,
                             vfs::task_control& control, vfs::walk_visitor visit);

struct scan_totals final
{
    std::uint64_t items = 0;
    std::uint64_t bytes = 0;
};

struct scan_options final
{
    bool recursive = true;
    bool count_bytes = false;
};

[[nodiscard]] bool task_measure(const std::filesystem::path& root, vfs::task_control& control,
                                const vfs::scan_options& options, vfs::scan_totals& out);

[[nodiscard]] std::optional<std::vector<vfs::scan_totals>>
task_scan(const vfs::task_context& ctx, std::span<const std::filesystem::path> roots,
          const vfs::scan_options& options = {});
} // namespace vfs
