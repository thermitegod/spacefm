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
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

#include <ztd/ztd.hxx>

#include "vfs/hidden.hxx"

#include "vfs/utils/file-ops.hxx"

#include "logger.hxx"

vfs::hidden::hidden(const std::filesystem::path& dir) noexcept : path_(dir / ".hidden") {}

void
vfs::hidden::reload() noexcept
{
    std::scoped_lock lock(mutex_);
    auto _ = load();
}

std::uint64_t
vfs::hidden::size() const noexcept
{
    std::scoped_lock lock(mutex_);
    return filenames_.size();
}

bool
vfs::hidden::contains(const std::filesystem::path& path) const noexcept
{
    std::scoped_lock lock(mutex_);
    return filenames_.contains(path.filename());
}

bool
vfs::hidden::add(const std::shared_ptr<vfs::file>& file) noexcept
{
    return add(std::span{&file, 1});
}

bool
vfs::hidden::add(std::span<const std::shared_ptr<vfs::file>> files) noexcept
{
    std::vector<std::filesystem::path> filenames;
    filenames.reserve(files.size());
    for (const auto& file : files)
    {
        filenames.push_back(file->path().filename());
    }

    std::scoped_lock lock(mutex_);
    return append(filenames);
}

std::optional<std::string>
vfs::hidden::load() noexcept
{
    std::error_code ec;
    const auto status = std::filesystem::status(path_, ec);
    if (status.type() == std::filesystem::file_type::not_found)
    {
        filenames_.clear();
        return std::string{};
    }

    if (ec || !std::filesystem::is_regular_file(status))
    {
        logger::error<logger::vfs>("Cannot read .hidden file: {}", path_);
        return std::nullopt;
    }

    const auto buffer = vfs::utils::read_file(path_);
    if (!buffer)
    {
        logger::error<logger::vfs>("Failed to read .hidden file: {} {}",
                                   path_,
                                   buffer.error().message());
        return std::nullopt;
    }

    filenames_.clear();
    for (const std::filesystem::path file : ztd::split(*buffer, "\n"))
    {
        if (file.empty())
        {
            continue;
        }

        if (file.has_parent_path() || file == "." || file == "..")
        {
            logger::warn<logger::vfs>("Invalid entry ignored in {}", path_);
            continue;
        }

        filenames_.insert(file);
    }

    return *buffer;
}

bool
vfs::hidden::append(std::span<const std::filesystem::path> filenames) noexcept
{
    auto text = load();
    if (!text)
    {
        return false;
    }

    if (!text->empty() && !text->ends_with('\n'))
    {
        *text += '\n';
    }

    std::unordered_set<std::filesystem::path> added;
    for (const auto& filename : filenames)
    {
        if (!filenames_.contains(filename) && added.insert(filename).second)
        {
            *text += filename.native();
            *text += '\n';
        }
    }

    if (!added.empty() && vfs::utils::write_file(path_, *text) != vfs::error_code::none)
    {
        return false;
    }

    filenames_.merge(added);
    return true;
}
