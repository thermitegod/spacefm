/**
 * Copyright (C) 2026 Brandon Zorn <brandonzorn@cock.li>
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

#include <array>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <cstddef>
#include <cstdint>

#include <doctest/doctest.h>

#include "reflection/enum.hxx"

using namespace std::string_view_literals;

namespace
{
enum class test_enum
{
    value1,
    value2,
    value3,
};

enum class single_enum
{
    single,
};

enum class empty_enum
{
};

enum class u8_enum : std::uint8_t
{
    min = std::numeric_limits<std::uint8_t>::min(),
    mid = 128,
    max = std::numeric_limits<std::uint8_t>::max(),
};

enum class i8_enum : std::int8_t
{
    min = std::numeric_limits<std::int8_t>::min(),
    zero = 0,
    max = std::numeric_limits<std::int8_t>::max(),
};

enum class u64_enum : std::uint64_t
{
    zero = 0,
    max = std::numeric_limits<std::uint64_t>::max(),
};

enum class alias_enum
{
    first = 1,
    second = 1,
    third = 2,
};

enum unscoped_enum
{
    unscoped_a,
    unscoped_b = 10,
};

enum class opaque_enum : std::int32_t;
} // namespace

#define CHECK_EMPTY(expr) CHECK_FALSE((expr).has_value())

TEST_SUITE("reflection")
{
    TEST_CASE("reflection::enumeration concepts")
    {
        static_assert(reflection::enumeration<test_enum>);
        static_assert(reflection::enumeration<single_enum>);
        static_assert(reflection::enumeration<empty_enum>);
        static_assert(reflection::enumeration<u8_enum>);
        static_assert(reflection::enumeration<i8_enum>);
        static_assert(reflection::enumeration<u64_enum>);
        static_assert(reflection::enumeration<alias_enum>);
        static_assert(reflection::enumeration<unscoped_enum>);
        static_assert(!reflection::enumeration<opaque_enum>);

        static_assert(!reflection::enumeration<const test_enum>);
        static_assert(!reflection::enumeration<test_enum&>);
        static_assert(!reflection::enumeration<test_enum*>);
    }

    TEST_CASE("reflection::enum_count")
    {
        CHECK(reflection::enum_count<test_enum>() == 3);
        CHECK(reflection::enum_count<single_enum>() == 1);
        CHECK(reflection::enum_count<empty_enum>() == 0);
        CHECK(reflection::enum_count<u8_enum>() == 3);
        CHECK(reflection::enum_count<i8_enum>() == 3);
        CHECK(reflection::enum_count<u64_enum>() == 2);
        CHECK(reflection::enum_count<alias_enum>() == 3);
        CHECK(reflection::enum_count<unscoped_enum>() == 2);

        CHECK(reflection::enum_count_v<test_enum> == reflection::enum_count<test_enum>());
        CHECK(reflection::enum_count_v<single_enum> == reflection::enum_count<single_enum>());
        CHECK(reflection::enum_count_v<empty_enum> == reflection::enum_count<empty_enum>());
        CHECK(reflection::enum_count_v<u8_enum> == reflection::enum_count<u8_enum>());
        CHECK(reflection::enum_count_v<i8_enum> == reflection::enum_count<i8_enum>());
        CHECK(reflection::enum_count_v<u64_enum> == reflection::enum_count<u64_enum>());
        CHECK(reflection::enum_count_v<alias_enum> == reflection::enum_count<alias_enum>());
        CHECK(reflection::enum_count_v<unscoped_enum> == reflection::enum_count<unscoped_enum>());
    }

    TEST_CASE("reflection::enum_values")
    {
        CHECK(reflection::enum_values<test_enum>().size() == 3);
        CHECK(reflection::enum_values<single_enum>().size() == 1);
        CHECK(reflection::enum_values<empty_enum>().size() == 0);
        CHECK(reflection::enum_values<u8_enum>().size() == 3);
        CHECK(reflection::enum_values<i8_enum>().size() == 3);
        CHECK(reflection::enum_values<u64_enum>().size() == 2);
        CHECK(reflection::enum_values<alias_enum>().size() == 3);
        CHECK(reflection::enum_values<unscoped_enum>().size() == 2);

        CHECK_FALSE(reflection::enum_values<test_enum>().empty());
        CHECK_FALSE(reflection::enum_values<single_enum>().empty());
        CHECK(reflection::enum_values<empty_enum>().empty());
        CHECK_FALSE(reflection::enum_values<u8_enum>().empty());
        CHECK_FALSE(reflection::enum_values<i8_enum>().empty());
        CHECK_FALSE(reflection::enum_values<u64_enum>().empty());
        CHECK_FALSE(reflection::enum_values<alias_enum>().empty());
        CHECK_FALSE(reflection::enum_values<unscoped_enum>().empty());

        SUBCASE("test_enum")
        {
            constexpr auto values = reflection::enum_values<test_enum>();
            CHECK(values.size() == 3);
            CHECK(values[0] == test_enum::value1);
            CHECK(values[1] == test_enum::value2);
            CHECK(values[2] == test_enum::value3);
            static_assert(values[1] == test_enum::value2);

            using values_t = std::remove_cvref_t<decltype(reflection::enum_values<test_enum>())>;
            static_assert(std::is_same_v<values_t, std::array<test_enum, 3>>);

            static_assert(
                std::is_lvalue_reference_v<decltype(reflection::enum_values<test_enum>())>);
            CHECK(&reflection::enum_values<test_enum>() == &reflection::enum_values_v<test_enum>);
        }
    }

    TEST_CASE("reflection::enum_names")
    {
        CHECK(reflection::enum_names<test_enum>().size() == 3);
        CHECK(reflection::enum_names<single_enum>().size() == 1);
        CHECK(reflection::enum_names<empty_enum>().size() == 0);
        CHECK(reflection::enum_names<u8_enum>().size() == 3);
        CHECK(reflection::enum_names<i8_enum>().size() == 3);
        CHECK(reflection::enum_names<u64_enum>().size() == 2);
        CHECK(reflection::enum_names<alias_enum>().size() == 3);
        CHECK(reflection::enum_names<unscoped_enum>().size() == 2);

        CHECK_FALSE(reflection::enum_names<test_enum>().empty());
        CHECK_FALSE(reflection::enum_names<single_enum>().empty());
        CHECK(reflection::enum_names<empty_enum>().empty());
        CHECK_FALSE(reflection::enum_names<u8_enum>().empty());
        CHECK_FALSE(reflection::enum_names<i8_enum>().empty());
        CHECK_FALSE(reflection::enum_names<u64_enum>().empty());
        CHECK_FALSE(reflection::enum_names<alias_enum>().empty());
        CHECK_FALSE(reflection::enum_names<unscoped_enum>().empty());

        SUBCASE("test_enum")
        {
            constexpr auto names = reflection::enum_names<test_enum>();
            CHECK(names.size() == 3);
            CHECK(names[0] == "value1");
            CHECK(names[1] == "value2");
            CHECK(names[2] == "value3");
            static_assert(names[2] == "value3"sv);

            using names_t = std::remove_cvref_t<decltype(reflection::enum_names<test_enum>())>;
            static_assert(std::is_same_v<names_t, std::array<std::string_view, 3>>);
            static_assert(
                std::is_lvalue_reference_v<decltype(reflection::enum_names<test_enum>())>);
            CHECK(&reflection::enum_names<test_enum>() == &reflection::enum_names_v<test_enum>);
        }
    }

    TEST_CASE("reflection::enum_index")
    {
        CHECK(reflection::enum_index(test_enum::value1) == 0);
        CHECK(reflection::enum_index(test_enum::value2) == 1);
        CHECK(reflection::enum_index(test_enum::value3) == 2);
    }

    TEST_CASE("reflection::enum_index")
    {
        CHECK(reflection::enum_index(test_enum::value1) == 0);
        CHECK(reflection::enum_index(test_enum::value2) == 1);
        CHECK(reflection::enum_index(test_enum::value3) == 2);

        CHECK_EMPTY(reflection::enum_index(static_cast<test_enum>(-100)));
        CHECK_EMPTY(reflection::enum_index(static_cast<test_enum>(100)));
    }

    TEST_CASE("reflection::enum_contains")
    {
        CHECK(reflection::enum_contains(test_enum::value1));
        CHECK(reflection::enum_contains(test_enum::value2));
        CHECK(reflection::enum_contains(test_enum::value3));
        CHECK_FALSE(reflection::enum_contains(static_cast<test_enum>(3)));
        CHECK_FALSE(reflection::enum_contains(static_cast<test_enum>(-1)));
    }

    TEST_CASE("reflection::enum_name")
    {
        CHECK(reflection::enum_name(test_enum::value1) == "value1");
        CHECK(reflection::enum_name(test_enum::value2) == "value2");
        CHECK(reflection::enum_name(test_enum::value3) == "value3");

        CHECK_EMPTY(reflection::enum_name(static_cast<test_enum>(-100)));
        CHECK_EMPTY(reflection::enum_name(static_cast<test_enum>(100)));
    }

    TEST_CASE("reflection::enum_from_name")
    {
        SUBCASE("basic")
        {
            constexpr auto value1 = reflection::enum_from_name<test_enum>("value1");
            CHECK(value1.value() == test_enum::value1);

            constexpr auto value2 = reflection::enum_from_name<test_enum>("value2");
            CHECK(value2.value() == test_enum::value2);

            constexpr auto value3 = reflection::enum_from_name<test_enum>("value3");
            CHECK(value3.value() == test_enum::value3);
        }

        SUBCASE("fail")
        {
            CHECK_EMPTY(reflection::enum_from_name<test_enum>(""));
            CHECK_EMPTY(reflection::enum_from_name<test_enum>("value"));
            CHECK_EMPTY(reflection::enum_from_name<test_enum>("value4"));
            CHECK_EMPTY(reflection::enum_from_name<test_enum>("value5"));
            CHECK_EMPTY(reflection::enum_from_name<test_enum>("test_enum::value1"));
        }

        SUBCASE("substr")
        {
            constexpr std::string_view extra = "value1_extra";
            CHECK_EMPTY(reflection::enum_from_name<test_enum>(extra.substr(0, 5)));
            CHECK(reflection::enum_from_name<test_enum>(extra.substr(0, 6)) == test_enum::value1);
        }

        SUBCASE("string types")
        {
            const char* str1 = "value1";
            const std::string str2 = "value2";
            const std::string_view str3 = "value3";

            CHECK(reflection::enum_from_name<test_enum>(str1) == test_enum::value1);
            CHECK(reflection::enum_from_name<test_enum>(str2) == test_enum::value2);
            CHECK(reflection::enum_from_name<test_enum>(str3) == test_enum::value3);
        }
    }

    TEST_CASE("reflection::enum_from_underlying")
    {
        CHECK(reflection::enum_from_underlying<test_enum>(0) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(1) == test_enum::value2);
        CHECK(reflection::enum_from_underlying<test_enum>(2) == test_enum::value3);
        CHECK_EMPTY(reflection::enum_from_underlying<test_enum>(-100));
        CHECK_EMPTY(reflection::enum_from_underlying<test_enum>(100));

        CHECK(reflection::enum_from_underlying<test_enum>(std::int8_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::int16_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::int32_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::int64_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::ptrdiff_t{0}) == test_enum::value1);

        CHECK(reflection::enum_from_underlying<test_enum>(std::uint8_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::uint16_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::uint32_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::uint64_t{0}) == test_enum::value1);
        CHECK(reflection::enum_from_underlying<test_enum>(std::size_t{0}) == test_enum::value1);
    }

    TEST_CASE_TEMPLATE("round trip", TestType, test_enum, unscoped_enum)
    {
        constexpr auto& values = reflection::enum_values_v<TestType>;
        constexpr auto& names = reflection::enum_names_v<TestType>;
        static_assert(values.size() == names.size());
        static_assert(values.size() == reflection::enum_count_v<TestType>);

        for (std::size_t i = 0; i < values.size(); ++i)
        {
            CAPTURE(i);
            CHECK(reflection::enum_index(values[i]) == i);
            CHECK(reflection::enum_contains(values[i]));
            CHECK(reflection::enum_name(values[i]) == names[i]);
            CHECK(reflection::enum_from_name<TestType>(names[i]) == values[i]);
            CHECK(reflection::enum_from_underlying<TestType>(std::to_underlying(values[i])) ==
                  values[i]);
        }
    }
}
