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
#include <memory>
#include <span>
#include <unordered_set>

#include <glibmm.h>

#include <ztd/ztd.hxx>

#include "vfs/user-dirs.hxx"

#include "vfs/thumbnails/thumbnailer.hxx"

#include "logger.hxx"

vfs::thumbnail::thumbnailer::thumbnailer(const std::filesystem::path& path,
                                         entry_data entry) noexcept
    : path_(path),
      thumbnailer_entry_(std::move(entry))
{
    // logger::info<logger::vfs>("vfs::thumbnail::thumbnailer({})", logger::utils::ptr(this));
}

std::shared_ptr<vfs::thumbnail::thumbnailer>
vfs::thumbnail::thumbnailer::create(const std::filesystem::path& path) noexcept
{
    static constexpr auto THUMBNAILER_ENTRY_GROUP = "Thumbnailer Entry";
    static constexpr auto THUMBNAILER_ENTRY_KEY_EXEC = "Exec";
    static constexpr auto THUMBNAILER_ENTRY_KEY_TRYEXEC = "TryExec";
    static constexpr auto THUMBNAILER_ENTRY_KEY_MIMETYPE = "MimeType";

    struct hack : public vfs::thumbnail::thumbnailer
    {
        hack(const std::filesystem::path& path, entry_data entry)
            : thumbnailer(path, std::move(entry))
        {
        }
    };

    try
    {
        const auto kf = Glib::KeyFile::create();
        if (!kf->load_from_file(path, Glib::KeyFile::Flags::NONE))
        {
            logger::error<logger::vfs>("Failed to load thumbnailer file: {}", path);
            return nullptr;
        }

        if (!kf->has_key(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_EXEC) ||
            !kf->has_key(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_MIMETYPE))
        {
            return nullptr;
        }

        entry_data entry;
        entry.exec = kf->get_string(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_EXEC);

        for (const auto& mime_type :
             kf->get_string_list(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_MIMETYPE))
        {
            entry.mime_types.push_back(mime_type);
        }

        if (kf->has_key(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_TRYEXEC))
        {
            entry.try_exec = kf->get_string(THUMBNAILER_ENTRY_GROUP, THUMBNAILER_ENTRY_KEY_TRYEXEC);
        }

        return std::make_shared<hack>(path, std::move(entry));
    }
    catch (const Glib::Error& e)
    {
        logger::error<logger::vfs>("Failed to parse thumbnailer file {}: {}", path, e.what());
        return nullptr;
    }
}

[[nodiscard]] const std::filesystem::path&
vfs::thumbnail::thumbnailer::path() const noexcept
{
    return path_;
}

[[nodiscard]] std::string_view
vfs::thumbnail::thumbnailer::exec() const noexcept
{
    return thumbnailer_entry_.exec;
}

[[nodiscard]] std::string_view
vfs::thumbnail::thumbnailer::try_exec() const noexcept
{
    return thumbnailer_entry_.try_exec;
}

[[nodiscard]] std::span<const std::string>
vfs::thumbnail::thumbnailer::mime_types() const noexcept
{
    return thumbnailer_entry_.mime_types;
}

///////////////////////

vfs::thumbnail::thumbnailer_registry::thumbnailer_registry(
    std::vector<std::shared_ptr<vfs::thumbnail::thumbnailer>> thumbnailers) noexcept
    : thumbnailers_(std::move(thumbnailers))
{
    for (const auto& thumbnailer : thumbnailers_)
    {
        for (const auto& mime_type : thumbnailer->mime_types())
        {
            mime_[mime_type] = thumbnailer;
        }
    }
}

std::shared_ptr<vfs::thumbnail::thumbnailer>
vfs::thumbnail::thumbnailer_registry::find(const std::string_view mime_type) const noexcept
{
    const auto it = mime_.find(std::string{mime_type});
    return it != mime_.cend() ? it->second : nullptr;
}

[[nodiscard]] std::span<const std::shared_ptr<vfs::thumbnail::thumbnailer>>
vfs::thumbnail::thumbnailer_registry::thumbnailers() const noexcept
{
    return thumbnailers_;
}

///////////////////////

namespace
{
[[nodiscard]] std::vector<std::filesystem::path>
thumbnailer_dirs() noexcept
{
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(vfs::user::data() / "thumbnailers");
    for (const auto& dir : Glib::get_system_data_dirs())
    {
        dirs.push_back(std::filesystem::path{dir} / "thumbnailers");
    }
    return dirs;
}

[[nodiscard]] std::shared_ptr<const vfs::thumbnail::thumbnailer_registry>
scan_thumbnailers() noexcept
{
    std::vector<std::shared_ptr<vfs::thumbnail::thumbnailer>> result;
    std::unordered_set<std::string> seen;

    for (const auto& dir : thumbnailer_dirs())
    {
        if (!std::filesystem::exists(dir))
        {
            continue;
        }

        std::vector<std::filesystem::path> paths;

        for (const auto& file : std::filesystem::directory_iterator(dir))
        {
            if (file.is_regular_file() && file.path().extension() == ".thumbnailer")
            {
                paths.push_back(file.path());
            }
        }

        std::ranges::sort(paths);

        for (const auto& path : paths)
        {
            if (!seen.insert(path.filename().string()).second)
            {
                continue;
            }

            auto thumbnailer = vfs::thumbnail::thumbnailer::create(path);
            if (!thumbnailer)
            {
                continue;
            }

            // Blacklist gdk-pixbuf-thumbnailer;
            if (thumbnailer->exec().contains("gdk-pixbuf-thumbnailer"))
            {
                // logger::warn<logger::vfs>("Blacklisted thumbnailer: {}", path);
                continue;
            }

            if (!thumbnailer->try_exec().empty() &&
                Glib::find_program_in_path(std::string{thumbnailer->try_exec()}).empty())
            {
                // logger::debug<logger::vfs>("TryExec not found: {}", thumbnailer->try_exec());
                continue;
            }

            result.push_back(std::move(thumbnailer));
        }
    }

    std::ranges::reverse(result);

    return std::make_shared<const vfs::thumbnail::thumbnailer_registry>(std::move(result));
}
} // namespace

std::shared_ptr<const vfs::thumbnail::thumbnailer_registry>
vfs::thumbnail::current_thumbnailers() noexcept
{
    static auto state = scan_thumbnailers();
    return state;
}
