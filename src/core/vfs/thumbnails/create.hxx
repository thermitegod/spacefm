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
#include <memory>

#include <cstdint>

#include <gdkmm.h>
#include <glibmm.h>
#include <gtkmm.h>

#include <ztd/ztd.hxx>

#include "vfs/file.hxx"

#include "vfs/thumbnails/thumbnailer.hxx"
#include "vfs/thumbnails/utils.hxx"

namespace vfs::thumbnail
{
enum class create_error : std::uint8_t
{
    previous,
    mtime,
    failed,
};

[[nodiscard]] std::expected<Glib::RefPtr<Gdk::Texture>, create_error>
create(const std::shared_ptr<vfs::thumbnail::thumbnailer>& thumbnailer,
       const std::shared_ptr<vfs::file>& file, const thumbnail_size size) noexcept;
} // namespace vfs::thumbnail
