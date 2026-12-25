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
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>

#include <cstdint>

#include "vfs/file.hxx"

namespace vfs
{
class hidden final
{
  public:
    explicit hidden(const std::filesystem::path& dir) noexcept;

    void reload() noexcept;

    [[nodiscard]] std::uint64_t size() const noexcept;
    [[nodiscard]] bool contains(const std::filesystem::path& path) const noexcept;

    [[nodiscard]] bool add(const std::shared_ptr<vfs::file>& file) noexcept;
    [[nodiscard]] bool add(std::span<const std::shared_ptr<vfs::file>> files) noexcept;

  private:
    [[nodiscard]] std::optional<std::string> load() noexcept;
    [[nodiscard]] bool append(std::span<const std::filesystem::path> filenames) noexcept;

    mutable std::mutex mutex_;
    std::filesystem::path path_;
    std::unordered_set<std::filesystem::path> filenames_;
};
} // namespace vfs
