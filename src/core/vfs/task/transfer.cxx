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
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>

#include <cerrno>
#include <cstddef>
#include <cstdint>

#include <ztd/ztd.hxx>

#include "vfs/task/transfer.hxx"

#include "vfs/utils/wrappers.hxx"

namespace
{
constexpr std::size_t chunk_size = 1024 * 1024;

struct tempfile final
{
    explicit tempfile(const std::filesystem::path& destination)
        : path(destination.parent_path() /
               std::format(".{}-copy-{}", PACKAGE_NAME, ztd::random<std::string>(16)))
    {
    }

    tempfile(const tempfile&) = delete;
    tempfile& operator=(const tempfile&) = delete;

    ~tempfile()
    {
        if (armed)
        {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    }

    std::filesystem::path path;
    bool armed = false;
};

[[nodiscard]] bool
same_device(const vfs::entry_info& info, const std::filesystem::path& destination)
{
    if (info.destination)
    {
        return info.source.dev() == info.destination->dev();
    }

    const auto parent =
        destination.has_parent_path() ? destination.parent_path() : std::filesystem::path(".");
    const auto parent_stat = ztd::stat::create(parent);
    return parent_stat && info.source.dev() == parent_stat->dev();
}

void
check_destination(const std::filesystem::path& source, const std::filesystem::path& destination,
                  const vfs::entry_info& info, const vfs::transfer_options& options)
{
    if (!info.destination)
    {
        return;
    }

    const auto& dst = *info.destination;
    if (info.source.dev() == dst.dev() && info.source.ino() == dst.ino())
    {
        throw std::filesystem::filesystem_error("source and destination are the same",
                                                source,
                                                destination,
                                                std::make_error_code(std::errc::invalid_argument));
    }
    if (!options.overwrite)
    {
        throw std::filesystem::filesystem_error("path already exists",
                                                destination,
                                                std::make_error_code(std::errc::file_exists));
    }
    if (dst.is_directory())
    {
        throw std::filesystem::filesystem_error("destination is a directory",
                                                destination,
                                                std::make_error_code(std::errc::is_a_directory));
    }
}

void
set_permissions(const std::filesystem::path& file, const std::filesystem::perms mode,
                const std::filesystem::path& report_as)
{
    std::error_code ec;
    std::filesystem::permissions(file, mode, std::filesystem::perm_options::replace, ec);
    if (ec)
    {
        throw std::filesystem::filesystem_error("failed to set permissions", report_as, ec);
    }
}

void
finalize(tempfile& tmp, const std::filesystem::path& destination, const bool overwrite)
{
    if (const auto ec = vfs::utils::rename(tmp.path, destination, overwrite))
    {
        throw std::filesystem::filesystem_error(
            ec == std::errc::file_exists ? "path already exists" : "failed to finalize destination",
            destination,
            ec);
    }
    tmp.armed = false;
}

vfs::transfer_status
copy_regular(const std::filesystem::path& source, const std::filesystem::path& destination,
             const ztd::lstat& stat, const vfs::transfer_options& options,
             const vfs::task_context& ctx)
{
    errno = 0;
    std::ifstream in(source, std::ios::binary);
    if (!in)
    {
        throw std::filesystem::filesystem_error("failed to open",
                                                source,
                                                vfs::utils::stream_error());
    }

    tempfile tmp(destination);
    errno = 0;
    std::ofstream out(tmp.path, std::ios::binary | std::ios::noreplace);
    if (!out)
    {
        throw std::filesystem::filesystem_error("failed to create destination",
                                                destination,
                                                vfs::utils::stream_error());
    }
    tmp.armed = true;

    set_permissions(tmp.path,
                    std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                    destination);

    auto file =
        ctx.progress.track_file(source, destination, static_cast<std::uint64_t>(stat.size()));

    const auto buffer_size =
        std::clamp<std::size_t>(static_cast<std::size_t>(stat.size()), 1, chunk_size);
    const auto buffer = std::make_unique_for_overwrite<char[]>(buffer_size);

    for (;;)
    {
        if (!ctx.control.checkpoint())
        {
            return vfs::transfer_status::stopped;
        }

        errno = 0;
        in.read(buffer.get(), static_cast<std::streamsize>(buffer_size));
        const auto n = static_cast<std::size_t>(in.gcount());
        if (in.bad())
        {
            throw std::filesystem::filesystem_error("failed to read",
                                                    source,
                                                    vfs::utils::stream_error());
        }

        if (n > 0)
        {
            errno = 0;
            out.write(buffer.get(), static_cast<std::streamsize>(n));
            if (!out)
            {
                throw std::filesystem::filesystem_error("failed to write",
                                                        destination,
                                                        vfs::utils::stream_error());
            }
            file.add_bytes(static_cast<std::uint64_t>(n));
        }

        if (!in)
        {
            break; // EOF
        }
    }

    errno = 0;
    out.close();
    if (out.fail())
    {
        throw std::filesystem::filesystem_error("failed to write",
                                                destination,
                                                vfs::utils::stream_error());
    }

    if (options.preserve_ownership)
    {
        std::ignore = vfs::utils::lchown(tmp.path, stat.uid(), stat.gid());
    }
    set_permissions(tmp.path,
                    static_cast<std::filesystem::perms>(stat.mode() & 07777),
                    destination);

    finalize(tmp, destination, options.overwrite);
    file.complete();
    return vfs::transfer_status::done;
}

vfs::transfer_status
copy_symlink_entry(const std::filesystem::path& source, const std::filesystem::path& destination,
                   const vfs::transfer_options& options, const vfs::task_context& ctx)
{
    ctx.progress.run_tracked(
        source,
        [&]
        {
            vfs::transfer::make_symlink(std::filesystem::read_symlink(source),
                                        destination,
                                        options.overwrite);
        },
        destination);
    return vfs::transfer_status::done;
}

vfs::transfer_status
copy_impl(const std::filesystem::path& source, const std::filesystem::path& destination,
          const vfs::entry_info& info, const vfs::transfer_options& options,
          const vfs::task_context& ctx)
{
    const auto& stat = info.source;

    if (stat.is_directory())
    {
        if (info.destination && !info.destination_is_directory)
        {
            throw std::filesystem::filesystem_error(
                "destination is not a directory",
                destination,
                std::make_error_code(std::errc::not_a_directory));
        }
        return vfs::transfer_status::needs_recursion;
    }

    check_destination(source, destination, info, options);

    if (stat.is_symlink())
    {
        return copy_symlink_entry(source, destination, options, ctx);
    }
    if (stat.is_regular_file())
    {
        return copy_regular(source, destination, stat, options, ctx);
    }

    throw std::filesystem::filesystem_error("unsupported file type",
                                            source,
                                            std::make_error_code(std::errc::not_supported));
}
} // namespace

void
vfs::entry_info::set_destination(const std::filesystem::path& path)
{
    destination.reset();
    destination_is_directory = false;

    auto stat = ztd::lstat::create(path);
    if (!stat)
    {
        return;
    }

    destination_is_directory = stat->is_directory();
    if (stat->is_symlink())
    {
        std::error_code ec;
        destination_is_directory = std::filesystem::is_directory(path, ec);
    }
    destination = std::move(*stat);
}

vfs::entry_info
vfs::transfer::inspect(const std::filesystem::path& source,
                       const std::filesystem::path& destination)
{
    auto stat = ztd::lstat::create(source);
    if (!stat)
    {
        throw std::filesystem::filesystem_error(stat.error() == std::errc::no_such_file_or_directory
                                                    ? "Source path does not exist"
                                                    : "failed to stat source",
                                                source,
                                                stat.error());
    }

    vfs::entry_info info{.source = std::move(*stat)};
    info.set_destination(destination);
    return info;
}

vfs::transfer_status
vfs::transfer::copy_entry(const std::filesystem::path& source,
                          const std::filesystem::path& destination, const vfs::entry_info& info,
                          const vfs::transfer_options& options, const vfs::task_context& ctx)
{
    return copy_impl(source, destination, info, options, ctx);
}

vfs::transfer_status
vfs::transfer::move_entry(const std::filesystem::path& source,
                          const std::filesystem::path& destination, const vfs::entry_info& info,
                          const vfs::transfer_options& options, const vfs::task_context& ctx)
{
    if (same_device(info, destination))
    {
        check_destination(source, destination, info, options);

        vfs::scan_totals totals;
        if (options.known_totals)
        {
            totals = *options.known_totals;
        }
        else if (!info.source.is_directory())
        {
            totals.items = 1;
            totals.bytes =
                info.source.is_regular_file() ? static_cast<std::uint64_t>(info.source.size()) : 0;
        }
        else if (!vfs::task_measure(source, ctx.control, {.count_bytes = true}, totals))
        {
            return vfs::transfer_status::stopped;
        }

        const auto ec = vfs::utils::rename(source, destination, options.overwrite);
        if (!ec)
        {
            ctx.progress.mark_done(totals.items, totals.bytes);
            return vfs::transfer_status::done;
        }
        if (ec != std::errc::cross_device_link)
        {
            throw std::filesystem::filesystem_error("failed to move", source, destination, ec);
        }
        // same dev but rename failed, copy instead
    }

    auto copy_options = options;
    copy_options.preserve_ownership = true;

    const auto status = copy_impl(source, destination, info, copy_options, ctx);
    if (status == vfs::transfer_status::done)
    {
        std::filesystem::remove(source);
    }
    return status;
}

void
vfs::transfer::rename_entry(const std::filesystem::path& source,
                            const std::filesystem::path& destination, const vfs::entry_info& info,
                            const bool overwrite)
{
    check_destination(source, destination, info, {.overwrite = overwrite});

    if (const auto ec = vfs::utils::rename(source, destination, overwrite))
    {
        throw std::filesystem::filesystem_error(ec == std::errc::cross_device_link
                                                    ? "cannot rename across devices"
                                                    : "failed to rename",
                                                source,
                                                destination,
                                                ec);
    }
}

void
vfs::transfer::make_symlink(const std::filesystem::path& target, const std::filesystem::path& name,
                            const bool overwrite)
{
    tempfile tmp(name);
    std::filesystem::create_symlink(target, tmp.path);
    tmp.armed = true;

    finalize(tmp, name, overwrite);
}

void
vfs::transfer::enter_directory(const std::filesystem::path& source,
                               const std::filesystem::path& destination,
                               const vfs::task_context& ctx)
{
    ctx.progress.run_tracked(
        source,
        [&] { std::filesystem::create_directories(destination); },
        destination);
}

void
vfs::transfer::skip(const std::filesystem::path& path, const vfs::task_context& ctx,
                    const std::optional<vfs::scan_totals>& known_totals)
{
    vfs::scan_totals totals;
    if (known_totals)
    {
        totals = *known_totals;
    }
    else
    {
        (void)vfs::task_measure(path, ctx.control, {.count_bytes = true}, totals);
    }
    ctx.progress.mark_done(totals.items, totals.bytes);
}
