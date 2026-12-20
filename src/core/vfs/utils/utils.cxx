/**
 * Copyright 2008 PCMan <pcman.tw@gmail.com>
 *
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
#include <format>
#include <string>
#include <string_view>

#include <cstdint>

#include <ztd/ztd.hxx>

#if 0 // TODO
#include "settings/settings.hxx"
#endif

#include "vfs/utils/utils.hxx"

std::string
vfs::utils::format_file_size(u64 size_in_bytes, bool decimal) noexcept
{
#if 0 // TODO
    if (config::global::settings->use_si_prefix)
    {
        return ztd::format_filesize(size_in_bytes, ztd::unit_system::si, decimal ? 1 : 0);
    }
    else
    {
        return ztd::format_filesize(size_in_bytes, ztd::unit_system::iec, decimal ? 1 : 0);
    }
#else
    return ztd::format_filesize(size_in_bytes, ztd::unit_system::iec, decimal ? 1 : 0);
#endif
}

std::array<std::string, 2>
vfs::utils::filename_stem_and_extension(const std::filesystem::path& filename) noexcept
{
    auto f = filename.string();

    const auto pos = f.find_last_of('.');
    if (pos != std::string::npos && pos != 0 && pos != f.length() - 1)
    {
        const auto [stem, _, extension] = ztd::rpartition(f, ".");
        if (stem.ends_with(".tar"))
        {
            const auto [stem2, _, extension2] = ztd::rpartition(stem, ".");
            return {stem2, std::format(".{}.{}", extension2, extension)};
        }
        else
        {
            return {stem, std::format(".{}", extension)};
        }
    }
    return {f, ""};
}

std::expected<std::filesystem::path, std::error_code>
vfs::utils::unique_path(const std::filesystem::path& path, const std::filesystem::path& filename,
                        std::string_view tag, std::uint64_t max_attempts) noexcept
{
    if (path.empty() || filename.empty())
    {
        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
    }

    const auto exists =
        [](const std::filesystem::path& p) noexcept -> std::expected<bool, std::error_code>
    {
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(p, ec);
        if (std::filesystem::status_known(status))
        {
            return std::filesystem::exists(status);
        }
        return std::unexpected(ec ? ec : std::make_error_code(std::errc::io_error));
    };

    const auto [stem, extension] = filename_stem_and_extension(filename);

    for (const auto n : std::views::iota(0u, max_attempts))
    {
        const auto candidate = (n == 0) ? path / std::format("{}{}", stem, extension)
                                        : path / std::format("{}{}{}{}", stem, tag, n, extension);

        const auto taken = exists(candidate);
        if (!taken)
        {
            return std::unexpected(taken.error());
        }
        if (!*taken)
        {
            return candidate;
        }
    }

    return std::unexpected(std::make_error_code(std::errc::file_exists));
}

std::expected<std::filesystem::path, std::error_code>
vfs::utils::unique_path(const std::filesystem::path& path, const std::filesystem::path& filename,
                        std::uint64_t max_attempts) noexcept
{
    return unique_path(path, filename, "", max_attempts);
}
