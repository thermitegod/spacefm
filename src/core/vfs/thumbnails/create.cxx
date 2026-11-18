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

#include <chrono>
#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <utility>

#include <cstdint>

#include <gdkmm.h>
#include <glibmm.h>
#include <gtkmm.h>

#include <glaze/json.hpp>

#include <ztd/extra/glaze.hxx>
#include <ztd/ztd.hxx>

#include "vfs/execute.hxx"
#include "vfs/file.hxx"
#include "vfs/user-dirs.hxx"

#include "vfs/thumbnails/create.hxx"
#include "vfs/thumbnails/thumbnailer.hxx"
#include "vfs/thumbnails/utils.hxx"

#include "glycin/glycin.hxx"
#include "logger.hxx"

// Based on spec v0.9.0
// https://specifications.freedesktop.org/thumbnail-spec/thumbnail-spec-latest.html
// Not implemented
// - No thumbnail delete <https://specifications.freedesktop.org/thumbnail-spec/latest/delete.html>
// - No shared thumbnail <https://specifications.freedesktop.org/thumbnail-spec/latest/shared.html>

struct fail final
{
    std::string uri;
    std::time_t mtime;
    u64 size;
    std::string mimetype;
};

static void
create_fail(const std::shared_ptr<vfs::file>& file, const std::filesystem::path& path) noexcept
{
    if (!std::filesystem::is_directory(path.parent_path()))
    {
        std::filesystem::create_directories(path.parent_path());
    }

    const auto fail_data = fail{
        file->uri().data(),
        std::chrono::system_clock::to_time_t(file->mtime()),
        file->size(),
        file->mime_type()->type().data(),
    };

    std::string buffer;
    const auto ec =
        glz::write_file_json<glz::opts{.prettify = true}>(fail_data, path.c_str(), buffer);

    logger::error_if(ec, "Failed to create thumbnail fail file: {}", glz::format_error(ec, buffer));
}

[[nodiscard]] static bool
is_fail_file_current(const std::shared_ptr<vfs::file>& file,
                     const std::filesystem::path& path) noexcept
{
    fail fail_data;
    std::string buffer;
    const auto ec = glz::read_file_json(fail_data, path.c_str(), buffer);
    if (ec)
    {
        return false;
    }

    return fail_data.mtime == std::chrono::system_clock::to_time_t(file->mtime()) &&
           fail_data.size == file->size() && fail_data.mimetype == file->mime_type()->type();
}

[[nodiscard]] static bool
is_metadata_valid(Glib::RefPtr<Gly::Image> image, const std::shared_ptr<vfs::file>& file) noexcept
{
    if (!image || !file)
    {
        return false;
    }

#if 1
    // TODO
    // glycin-thumbnailer does not set Thumb metadata keys.
    // What a waste of time to figure this out.
    // $ exiftool -list <path> | grep Thumb
    return true;
#else
    // MTime
    const auto mtime_val = image->get_metadata_key_value("Thumb::MTime");
    auto mtime = mtime_val ? std::chrono::system_clock::from_time_t(
                                 ztd::from_string<std::time_t>(*mtime_val).value_or(0))
                           : std::chrono::system_clock::time_point{};

    // URI
    const auto uri_val = image->get_metadata_key_value("Thumb::URI");
    std::string uri = uri_val.value_or("");

    // Size
    const auto size_val = image->get_metadata_key_value("Thumb::Size");
    usize size = size_val ? usize::create(*size_val).value_or(0) : usize{0};

    // logger::trace<logger::vfs>("uri={}, mtime={}, size={}", uri, std::chrono::duration_cast<std::chrono::seconds>(mtime.time_since_epoch()).count(), size);

    // validate //

    // MTime
    const auto file_mtime = std::chrono::time_point_cast<std::chrono::seconds>(file->mtime());
    const auto meta_mtime = std::chrono::time_point_cast<std::chrono::seconds>(mtime);
    if (file_mtime != meta_mtime)
    {
        // logger::trace<logger::vfs>("MTime mismatch for '{}': expected {}, got {}", uri, meta_mtime.time_since_epoch().count(), file_mtime.time_since_epoch().count());
        return false;
    }

    // Size
    if (file->size() != size)
    {
        // logger::trace<logger::vfs>("Size mismatch for '{}': expected {}, got {}", uri, size, file->size());
        return false;
    }

    return true;
#endif
}

static std::string
thumbnailer_exec(const std::shared_ptr<vfs::thumbnail::thumbnailer>& thumbnailer,
                 const std::shared_ptr<vfs::file>& file,
                 const std::filesystem::path& thumbnail_file,
                 const vfs::thumbnail::thumbnail_size size) noexcept
{
    // Code   Description
    // ------------------
    // %i     input path
    // %u     input URI
    // %o     output path
    // %s     size

    const std::string_view exec = thumbnailer->exec();

    std::string result;
    bool skip_next = false;

    for (const auto pos : std::views::iota(0uz, exec.size()))
    {
        if (skip_next)
        {
            skip_next = false;
            continue;
        }

        if (exec[pos] != '%')
        {
            result += exec[pos];
            continue;
        }

        if (pos + 1 == exec.size())
        {
            result += '%';
            break;
        }

        skip_next = true;

        const auto key = exec[pos + 1];
        switch (key)
        {
            case 'i':
            {
                result += vfs::execute::quote(file->path());
                break;
            }
            case 'u':
            {
                result += vfs::execute::quote(file->uri());
                break;
            }
            case 'o':
            {
                result += vfs::execute::quote(thumbnail_file);
                break;
            }
            case 's':
            {
                // max 4 digits
                std::array<char, 4> buffer{};
                std::to_chars(buffer.data(),
                              buffer.data() + buffer.size(),
                              std::to_underlying(size));

                result += buffer.data();
                break;
            }
            case '%':
            {
                result += '%';
                break;
            }
            default:
            {
                result += '%';
                result += key;
                break;
            }
        }
    }

    return result;
}

std::expected<Glib::RefPtr<Gdk::Texture>, vfs::thumbnail::create_error>
vfs::thumbnail::create(const std::shared_ptr<vfs::thumbnail::thumbnailer>& thumbnailer,
                       const std::shared_ptr<vfs::file>& file,
                       const vfs::thumbnail::thumbnail_size size) noexcept
{
    const auto thumbnail_cache = vfs::thumbnail::get_cache_path(size);

    const auto uri_hash = file->uri_hash();
    const auto thumbnail_file = thumbnail_cache / uri_hash += ".png";
    const auto fail_file = vfs::thumbnail::cache_fail() / uri_hash += ".json";
    if (std::filesystem::exists(fail_file))
    {
        if (is_fail_file_current(file, fail_file))
        {
            logger::trace<logger::vfs>("failed to create thumbnail in the past: {}", file->path());
            return std::unexpected(vfs::thumbnail::create_error::previous);
        }

        std::filesystem::remove(fail_file);
    }

    // logger::debug<logger::vfs>("path={}, uri={}, size={}", file->path(), file->uri(), std::to_underlying(size));

    // if the mtime of the file being thumbnailed is too new,
    // do not create a thumbnail. This file will be added to
    // the retry queue.
    if (vfs::thumbnail::is_mtime_too_recent(file->mtime()))
    {
        return std::unexpected(vfs::thumbnail::create_error::mtime);
    }

    auto glycin_load_image = [](const std::filesystem::path& filepath) -> Glib::RefPtr<Gly::Image>
    {
        auto file = Gio::File::create_for_path(filepath);

        try
        {
            auto loader = Gly::Loader::create(file);
            auto image = loader->load();

            return image;
        }
        catch (const Glib::Error& e)
        {
            logger::error<logger::vfs>("Loading '{}' failed with: {}", file->get_path(), e.what());
            return nullptr;
        }
    };

    auto glycin_get_texture = [](Glib::RefPtr<Gly::Image> image) -> Glib::RefPtr<Gdk::Texture>
    {
        try
        {
            auto frame = image->next_frame();
            auto texture = frame->get_texture();

            return texture;
        }
        catch (const Glib::Error& e)
        {
            logger::error<logger::vfs>("Texture loading failed with: {}", e.what());
            return nullptr;
        }
    };

    Glib::RefPtr<Gly::Image> thumbnail;

    if (std::filesystem::is_regular_file(thumbnail_file))
    {
        // logger::debug<logger::vfs>("Existing thumb: {}", thumbnail_file);
        thumbnail = glycin_load_image(thumbnail_file);
        if (!thumbnail)
        {
            std::filesystem::remove(thumbnail_file);
        }
    }

    if (!thumbnail || !is_metadata_valid(thumbnail, file))
    {
        // logger::debug<logger::vfs>("New thumb for '{}', {}", file->path(), thumbnail_file);

        // Need to create thumbnail directory if it is missing,
        // ffmpegthumbnailer will not create missing directories.
        // Have this check run everytime because if the cache is
        // deleted while running then thumbnail loading will break.
        // TODO - have a monitor watch this directory and recreate if deleted.
        if (!std::filesystem::is_directory(thumbnail_cache))
        {
            std::filesystem::create_directories(thumbnail_cache);
        }

        const auto command = thumbnailer_exec(thumbnailer, file, thumbnail_file, size);

        const auto result = vfs::execute::command_line_sync(command);

        if (result.exit_status != 0 || !std::filesystem::exists(thumbnail_file))
        {
            logger::error<logger::vfs>("Failed to create thumbnail for '{}'", file->path());
            create_fail(file, fail_file);
            return std::unexpected(vfs::thumbnail::create_error::failed);
        }

        thumbnail = glycin_load_image(thumbnail_file);
        if (!thumbnail)
        {
            create_fail(file, fail_file);
            std::filesystem::remove(thumbnail_file);
            return std::unexpected(vfs::thumbnail::create_error::failed);
        }
    }

    auto texture = glycin_get_texture(thumbnail);
    if (!texture)
    {
        return std::unexpected(vfs::thumbnail::create_error::failed);
    }
    return texture;
}
