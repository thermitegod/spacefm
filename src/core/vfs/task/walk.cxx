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
#include <optional>
#include <span>
#include <system_error>
#include <vector>

#include <cstdint>

#include "vfs/task/walk.hxx"

namespace
{
[[nodiscard]] bool
walk_entry(const std::filesystem::path& path, const std::filesystem::file_status& status,
           const vfs::walk_options& options, vfs::task_control& control,
           const vfs::walk_visitor visit)
{
    if (!control.checkpoint())
    {
        return false;
    }

    if (options.order == vfs::walk_order::pre)
    {
        visit(path, status);
    }

    if (options.recursive && std::filesystem::is_directory(status))
    {
        std::error_code ec;
        std::vector<std::filesystem::directory_entry> children;
        const auto dir_options = options.lenient
                                     ? std::filesystem::directory_options::skip_permission_denied
                                     : std::filesystem::directory_options::none;
        for (std::filesystem::directory_iterator it(path, dir_options, ec), end; !ec && it != end;
             it.increment(ec))
        {
            children.push_back(*it);
        }
        if (ec && !options.lenient)
        {
            throw std::filesystem::filesystem_error("failed to read directory", path, ec);
        }

        for (const auto& child : children)
        {
            std::error_code status_ec;
            const auto child_status = child.symlink_status(status_ec);
            if (status_ec || !std::filesystem::exists(child_status))
            {
                if (options.lenient)
                {
                    continue;
                }
                throw std::filesystem::filesystem_error(
                    "failed to stat",
                    child.path(),
                    status_ec ? status_ec
                              : std::make_error_code(std::errc::no_such_file_or_directory));
            }

            if (!walk_entry(child.path(), child_status, options, control, visit))
            {
                return false;
            }
        }
    }

    if (options.order == vfs::walk_order::post)
    {
        visit(path, status);
    }
    return true;
}
} // namespace

bool
vfs::task_walk(const std::filesystem::path& root, const vfs::walk_options& options,
               vfs::task_control& control, vfs::walk_visitor visit)
{
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(root, ec);
    if (ec || !std::filesystem::exists(status))
    {
        if (options.lenient)
        {
            return true;
        }
        throw std::filesystem::filesystem_error(
            "failed to stat",
            root,
            ec ? ec : std::make_error_code(std::errc::no_such_file_or_directory));
    }

    return walk_entry(root, status, options, control, visit);
}

bool
vfs::task_measure(const std::filesystem::path& root, vfs::task_control& control,
                  const vfs::scan_options& options, vfs::scan_totals& out)
{
    const vfs::walk_options walk_opts{.recursive = options.recursive, .lenient = true};

    return vfs::task_walk(
        root,
        walk_opts,
        control,
        [&](const std::filesystem::path& path, const std::filesystem::file_status& status)
        {
            out.items += 1;
            if (options.count_bytes && std::filesystem::is_regular_file(status))
            {
                std::error_code size_ec;
                const auto size = std::filesystem::file_size(path, size_ec);
                if (!size_ec)
                {
                    out.bytes += size;
                }
            }
        });
}

std::optional<std::vector<vfs::scan_totals>>
vfs::task_scan(const vfs::task_context& ctx, std::span<const std::filesystem::path> roots,
               const vfs::scan_options& options)
{
    const auto scope = ctx.progress.scan_scope();

    std::vector<vfs::scan_totals> result;
    result.reserve(roots.size());

    for (const auto& root : roots)
    {
        vfs::scan_totals totals;
        const bool completed = vfs::task_measure(root, ctx.control, options, totals);
        ctx.progress.add_total(totals.items, totals.bytes);
        result.push_back(totals);
        if (!completed)
        {
            return std::nullopt;
        }
    }
    return result;
}
