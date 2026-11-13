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

#include <format>
#include <string>
#include <system_error>

#include <ztd/ztd.hxx>

#include "vfs/error.hxx"

#include "reflection/enum.hxx"

const std::error_category&
vfs::error_category() noexcept
{
    struct category final : std::error_category
    {
        const char*
        name() const noexcept override final
        {
            return "vfs::error_category()";
        }

        std::string
        message(int c) const override final
        {
            const auto error_name = reflection::enum_name(static_cast<vfs::error_code>(c));
            if (!error_name)
            {
                return std::format("vfs::error_code: {}", c);
            }
            return ztd::replace(*error_name, "_", " ");
        }
    };
    static const category instance{};
    return instance;
}
