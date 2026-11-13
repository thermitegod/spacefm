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

#include <array>
#include <concepts>
#include <meta>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <cstddef>

// https://www.murathepeyiler.com/what-the-heck-is-reflection/

namespace reflection
{
template<typename T>
concept enumeration =
    std::is_enum_v<T> && std::same_as<T, std::remove_cv_t<T>> && std::meta::is_enumerable_type(^^T);

namespace detail
{
template<enumeration E>
inline constexpr auto enumerators = std::define_static_array(std::meta::enumerators_of(^^E));
} // namespace detail

template<enumeration E> inline constexpr std::size_t enum_count_v = detail::enumerators<E>.size();

template<enumeration E>
inline constexpr auto enum_values_v = []
{
    std::array<E, enum_count_v<E>> result{};
    [[maybe_unused]] std::size_t i = 0;
    template for (constexpr auto e : detail::enumerators<E>)
    {
        result[i++] = [:e:];
    }
    return result;
}();

template<enumeration E>
inline constexpr auto enum_names_v = []
{
    std::array<std::string_view, enum_count_v<E>> result{};
    [[maybe_unused]] std::size_t i = 0;
    template for (constexpr auto e : detail::enumerators<E>)
    {
        constexpr std::string_view id = std::meta::identifier_of(e);
        result[i++] = std::string_view{std::define_static_string(id), id.size()};
    }
    return result;
}();

template<enumeration E>
[[nodiscard]] constexpr std::size_t
enum_count() noexcept
{
    return enum_count_v<E>;
}

template<enumeration E>
[[nodiscard]] constexpr const auto&
enum_names() noexcept
{
    return enum_names_v<E>;
}

template<enumeration E>
[[nodiscard]] constexpr const auto&
enum_values() noexcept
{
    return enum_values_v<E>;
}

template<enumeration E>
[[nodiscard]] constexpr std::optional<std::size_t>
enum_index(E val) noexcept
{
    constexpr auto& values = enum_values_v<E>;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (values[i] == val)
        {
            return i;
        }
    }
    return std::nullopt;
}

template<enumeration E>
[[nodiscard]] constexpr bool
enum_contains(E val) noexcept
{
    return enum_index(val).has_value();
}

template<enumeration E>
[[nodiscard]] constexpr std::optional<std::string_view>
enum_name(E val) noexcept
{
    if (auto i = enum_index(val))
    {
        return enum_names_v<E>[*i];
    }
    return std::nullopt;
}

template<enumeration E>
[[nodiscard]] constexpr std::optional<E>
enum_from_name(std::string_view name) noexcept
{
    constexpr auto& names = enum_names_v<E>;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (names[i] == name)
        {
            return enum_values_v<E>[i];
        }
    }
    return std::nullopt;
}

template<enumeration E, std::integral I>
[[nodiscard]] constexpr std::optional<E>
enum_from_underlying(I raw) noexcept
    requires(std::integral<I> && !std::same_as<I, bool> && !std::same_as<I, char>)
{
    using U = std::underlying_type_t<E>;
    if (!std::in_range<U>(raw))
    {
        return std::nullopt;
    }
    const auto u = static_cast<U>(raw);
    for (const E v : enum_values_v<E>)
    {
        if (std::to_underlying(v) == u)
        {
            return v;
        }
    }
    return std::nullopt;
}
} // namespace reflection
