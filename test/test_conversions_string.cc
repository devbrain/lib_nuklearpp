/**
 * @file test_conversions_string.cc
 * @brief Unit tests for nuklearpp string conversions, null-termination and UTF-8 helpers
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/string.hh>

#include <array>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

using namespace std::string_view_literals;

namespace {
    // Minimal user-defined text type exposing data()/size()
    struct custom_text {
        const char* ptr;
        std::size_t len;
        [[nodiscard]] const char* data() const { return ptr; }
        [[nodiscard]] std::size_t size() const { return len; }
    };

    struct vec_xy { float x, y; };

    using nts = nkx::detail::null_terminated_string;

    // True when c_str() points into the wrapper object itself, i.e. no heap and no borrowed source
    bool stored_inline(const nts& s) {
        const auto* first = reinterpret_cast<const char*>(&s);
        const auto* last = first + sizeof(s);
        const char* p = s.c_str();
        return !std::less<const char*>{}(p, first) && std::less<const char*>{}(p, last);
    }
}

TEST_SUITE("nuklearpp_conversions_string") {

    // =========================================================================
    // Concepts
    // =========================================================================

    TEST_CASE("string_like: implicitly convertible to std::string_view") {
        static_assert(nkx::detail::string_like<std::string>);
        static_assert(nkx::detail::string_like<const std::string&>);
        static_assert(nkx::detail::string_like<std::string_view>);
        static_assert(nkx::detail::string_like<const char*>);
        static_assert(nkx::detail::string_like<char*>);
        static_assert(nkx::detail::string_like<char[8]>);
        static_assert(nkx::detail::string_like<const char (&)[6]>);
        static_assert(nkx::detail::string_like<nkx::detail::string_span>);

        static_assert(!nkx::detail::string_like<std::span<const char>>);
        static_assert(!nkx::detail::string_like<std::vector<char>>);
        static_assert(!nkx::detail::string_like<std::wstring>);
        static_assert(!nkx::detail::string_like<int>);
    }

    TEST_CASE("string_custom_like: data()/size() types that aren't string_like") {
        static_assert(nkx::detail::string_custom_like<std::span<const char>>);
        static_assert(nkx::detail::string_custom_like<std::vector<char>>);
        static_assert(nkx::detail::string_custom_like<std::array<char, 4>>);
        static_assert(nkx::detail::string_custom_like<custom_text>);

        // Mutually exclusive with string_like
        static_assert(!nkx::detail::string_custom_like<std::string>);
        static_assert(!nkx::detail::string_custom_like<std::string_view>);

        // Wrong element type
        static_assert(!nkx::detail::string_custom_like<std::vector<int>>);
        static_assert(!nkx::detail::string_custom_like<std::wstring>);
        static_assert(!nkx::detail::string_custom_like<std::u8string>);
    }

    TEST_CASE("text_like is the union of string_like and string_custom_like") {
        static_assert(nkx::detail::text_like<std::string>);
        static_assert(nkx::detail::text_like<std::string_view>);
        static_assert(nkx::detail::text_like<const char*>);
        static_assert(nkx::detail::text_like<char[4]>);
        static_assert(nkx::detail::text_like<std::span<const char>>);
        static_assert(nkx::detail::text_like<std::vector<char>>);
        static_assert(nkx::detail::text_like<custom_text>);

        static_assert(!nkx::detail::text_like<int>);
        static_assert(!nkx::detail::text_like<vec_xy>);
        static_assert(!nkx::detail::text_like<struct nk_vec2>);
        static_assert(!nkx::detail::text_like<struct nk_color>);
        static_assert(!nkx::detail::text_like<std::wstring>);
    }

    TEST_CASE("c_string_like: types guaranteed to be null-terminated") {
        static_assert(nkx::detail::c_string_like<std::string>);
        static_assert(nkx::detail::c_string_like<const char*>);
        static_assert(nkx::detail::c_string_like<char*>);
        static_assert(nkx::detail::c_string_like<char[4]>);
        static_assert(nkx::detail::c_string_like<const char (&)[4]>);

        static_assert(!nkx::detail::c_string_like<std::string_view>);
        static_assert(!nkx::detail::c_string_like<std::span<const char>>);
        static_assert(!nkx::detail::c_string_like<std::vector<char>>);
        static_assert(!nkx::detail::c_string_like<custom_text>);

        // Pointers/arrays of non-char element types are not C strings
        static_assert(!nkx::detail::c_string_like<int*>);
        static_assert(!nkx::detail::c_string_like<const int*>);
        static_assert(!nkx::detail::c_string_like<int[3]>);
        static_assert(!nkx::detail::c_string_like<const wchar_t*>);
        static_assert(!nkx::detail::c_string_like<const char8_t*>);
        static_assert(!nkx::detail::c_string_like<const unsigned char*>);
        static_assert(!nkx::detail::c_string_like<void*>);
        static_assert(!nkx::detail::c_string_like<const char**>);
        static_assert(!nkx::detail::c_string_like<std::nullptr_t>);

        // cv-qualified char pointers remain C strings
        static_assert(nkx::detail::c_string_like<const volatile char*>);
        static_assert(nkx::detail::c_string_like<char* const>);
    }

    // =========================================================================
    // string_span
    // =========================================================================

    TEST_CASE("string_span basics") {
        SUBCASE("default constructed is empty") {
            constexpr nkx::detail::string_span s{};
            static_assert(s.data == nullptr);
            static_assert(s.length == 0);
            static_assert(s.empty());
            static_assert(s.view().empty());
        }
        SUBCASE("view() over valid data") {
            const char* text = "hello world";
            nkx::detail::string_span s{text, 5};
            CHECK(!s.empty());
            CHECK(s.view() == "hello");
            CHECK(s.view().data() == text);
        }
        SUBCASE("null data with non-zero length yields an empty view") {
            nkx::detail::string_span s{nullptr, 10};
            CHECK(s.view().empty());
        }
        SUBCASE("negative length is treated as empty") {
            nkx::detail::string_span s{"abc", -1};
            CHECK(s.empty());
            CHECK(s.view().empty());
        }
        SUBCASE("implicit conversion to std::string_view") {
            nkx::detail::string_span s{"abcdef", 3};
            std::string_view sv = s;
            CHECK(sv == "abc");
        }
        SUBCASE("usable in constant expressions") {
            constexpr nkx::detail::string_span s{"constexpr", 5};
            static_assert(s.view() == "const"sv);
            static_assert(!s.empty());
        }
    }

    // =========================================================================
    // to_nk / to_nk_text
    // =========================================================================

    TEST_CASE("to_nk returns string_span and is noexcept") {
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(std::string{})), nkx::detail::string_span>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk("x")), nkx::detail::string_span>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(std::span<const char>{})), nkx::detail::string_span>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_text("x")), nkx::detail::string_span>);
        static_assert(noexcept(nkx::detail::to_nk(std::string{})));
        static_assert(noexcept(nkx::detail::to_nk("x")));
    }

    TEST_CASE("to_nk from string_like types is zero-copy") {
        SUBCASE("std::string") {
            std::string str = "Hello Nuklear Wrapper";
            auto s = nkx::detail::to_nk(str);
            CHECK(s.data == str.data());
            CHECK(s.length == 21);
            CHECK(s.view() == str);
        }
        SUBCASE("empty std::string") {
            std::string str;
            auto s = nkx::detail::to_nk(str);
            CHECK(s.data == str.data());
            CHECK(s.length == 0);
            CHECK(s.empty());
        }
        SUBCASE("std::string with embedded nulls keeps full length") {
            std::string str("ab\0cd", 5);
            auto s = nkx::detail::to_nk(str);
            CHECK(s.length == 5);
            CHECK(s.view() == std::string_view("ab\0cd", 5));
        }
        SUBCASE("std::string_view") {
            std::string_view sv = "String View Slice";
            auto s = nkx::detail::to_nk(sv);
            CHECK(s.data == sv.data());
            CHECK(s.length == 17);
        }
        SUBCASE("std::string_view sub-slice is not null-terminated") {
            std::string_view full = "Hello, World";
            auto slice = full.substr(7, 5);
            auto s = nkx::detail::to_nk(slice);
            CHECK(s.data == full.data() + 7);
            CHECK(s.length == 5);
            CHECK(s.view() == "World");
        }
        SUBCASE("default std::string_view") {
            auto s = nkx::detail::to_nk(std::string_view{});
            CHECK(s.length == 0);
            CHECK(s.empty());
        }
    }

    TEST_CASE("to_nk from C strings measures with strlen") {
        SUBCASE("const char*") {
            const char* cstr = "C String Literal";
            auto s = nkx::detail::to_nk(cstr);
            CHECK(s.data == cstr);
            CHECK(s.length == 16);
        }
        SUBCASE("mutable char*") {
            char buf[] = "mutable";
            char* p = buf;
            auto s = nkx::detail::to_nk(p);
            CHECK(s.data == buf);
            CHECK(s.length == 7);
        }
        SUBCASE("string literal") {
            auto s = nkx::detail::to_nk("literal");
            CHECK(s.length == 7);
            CHECK(s.view() == "literal");
        }
        SUBCASE("char array stops at the first null, not at the array size") {
            char arr[32] = "short";
            auto s = nkx::detail::to_nk(arr);
            CHECK(s.data == arr);
            CHECK(s.length == 5);
        }
        SUBCASE("embedded null truncates a C string") {
            auto s = nkx::detail::to_nk("ab\0cd");
            CHECK(s.length == 2);
        }
        SUBCASE("empty C string") {
            auto s = nkx::detail::to_nk("");
            CHECK(s.data != nullptr);
            CHECK(s.length == 0);
            CHECK(s.empty());
        }
        SUBCASE("nullptr C string yields an empty span") {
            const char* null_cstr = nullptr;
            auto s = nkx::detail::to_nk(null_cstr);
            CHECK(s.data == nullptr);
            CHECK(s.length == 0);
            CHECK(s.empty());
            CHECK(s.view().empty());
        }
    }

    TEST_CASE("to_nk from custom data()/size() types") {
        SUBCASE("std::span<const char>") {
            std::string backing = "span backing";
            std::span<const char> sp(backing.data(), 4);
            auto s = nkx::detail::to_nk(sp);
            CHECK(s.data == backing.data());
            CHECK(s.length == 4);
            CHECK(s.view() == "span");
        }
        SUBCASE("std::vector<char> (no null terminator)") {
            std::vector<char> v{'a', 'b', 'c'};
            auto s = nkx::detail::to_nk(v);
            CHECK(s.data == v.data());
            CHECK(s.length == 3);
            CHECK(s.view() == "abc");
        }
        SUBCASE("std::array<char, N>") {
            std::array<char, 3> a{'x', 'y', 'z'};
            auto s = nkx::detail::to_nk(a);
            CHECK(s.data == a.data());
            CHECK(s.length == 3);
        }
        SUBCASE("user-defined type") {
            const char* text = "custom text";
            auto s = nkx::detail::to_nk(custom_text{text, 6});
            CHECK(s.data == text);
            CHECK(s.length == 6);
            CHECK(s.view() == "custom");
        }
        SUBCASE("empty span") {
            auto s = nkx::detail::to_nk(std::span<const char>{});
            CHECK(s.length == 0);
            CHECK(s.empty());
        }
    }

    TEST_CASE("to_nk_text matches to_nk") {
        std::string str = "alias";
        auto a = nkx::detail::to_nk(str);
        auto b = nkx::detail::to_nk_text(str);
        CHECK(a.data == b.data);
        CHECK(a.length == b.length);

        std::vector<char> v{'q'};
        CHECK(nkx::detail::to_nk_text(v).length == 1);
    }

    TEST_CASE("to_nk is usable in constant expressions") {
        constexpr auto a = nkx::detail::to_nk("constexpr");
        static_assert(a.length == 9);

        constexpr auto b = nkx::detail::to_nk("view"sv);
        static_assert(b.length == 4);
        static_assert(b.view() == "view"sv);

        constexpr const char* np = nullptr;
        constexpr auto c = nkx::detail::to_nk(np);
        static_assert(c.empty() && c.data == nullptr);
        CHECK(true);
    }

    // =========================================================================
    // to_c_str
    // =========================================================================

    TEST_CASE("to_c_str returns the underlying pointer without copying") {
        std::string str = "std::string";
        const char* cstr = "c string";
        char arr[] = "array";

        static_assert(std::is_same_v<decltype(nkx::detail::to_c_str(str)), const char*>);
        static_assert(noexcept(nkx::detail::to_c_str(str)));

        CHECK(nkx::detail::to_c_str(str) == str.c_str());
        CHECK(nkx::detail::to_c_str(cstr) == cstr);
        CHECK(nkx::detail::to_c_str(arr) == arr);
        CHECK(std::strcmp(nkx::detail::to_c_str("literal"), "literal") == 0);

        constexpr const char* lit = "ce";
        static_assert(nkx::detail::to_c_str(lit) == lit);
    }

    // =========================================================================
    // null_terminated_string / to_null_terminated
    // =========================================================================

    TEST_CASE("null_terminated_string construction") {
        SUBCASE("default constructed yields an empty, non-null C string") {
            nkx::detail::null_terminated_string s;
            REQUIRE(s.c_str() != nullptr);
            CHECK(s.c_str()[0] == '\0');
        }
        SUBCASE("from nullptr yields an empty, non-null C string") {
            const char* np = nullptr;
            nkx::detail::null_terminated_string s(np);
            REQUIRE(s.c_str() != nullptr);
            CHECK(std::strcmp(s.c_str(), "") == 0);
        }
        SUBCASE("c_string_like sources are borrowed (no copy)") {
            std::string str = "borrowed";
            nkx::detail::null_terminated_string a(str);
            CHECK(a.c_str() == str.c_str());

            const char* cstr = "pointer";
            nkx::detail::null_terminated_string b(cstr);
            CHECK(b.c_str() == cstr);

            char arr[] = "array";
            nkx::detail::null_terminated_string c(arr);
            CHECK(c.c_str() == arr);
        }
        SUBCASE("string_view sources are copied and terminated") {
            std::string_view full = "Hello, World";
            nkx::detail::null_terminated_string s(full.substr(0, 5));
            CHECK(s.c_str() != full.data());
            CHECK(std::strcmp(s.c_str(), "Hello") == 0);
            CHECK(s.c_str()[5] == '\0');
        }
        SUBCASE("long string_view (beyond small-string buffer) is copied intact") {
            const std::string big(1000, 'x');
            nkx::detail::null_terminated_string s{std::string_view(big)};
            CHECK(std::strlen(s.c_str()) == 1000);
            CHECK(s.c_str() != big.c_str());
        }
        SUBCASE("empty string_view yields an empty C string") {
            nkx::detail::null_terminated_string s{std::string_view{}};
            REQUIRE(s.c_str() != nullptr);
            CHECK(s.c_str()[0] == '\0');
        }
        SUBCASE("implicit conversion to const char*") {
            nkx::detail::null_terminated_string s{std::string_view("implicit")};
            const char* p = s;
            CHECK(p == s.c_str());
            CHECK(std::strcmp(p, "implicit") == 0);
        }
        SUBCASE("constexpr construction from a literal") {
            static_assert(std::char_traits<char>::length(nkx::detail::null_terminated_string("lit").c_str()) == 3);
            static_assert(nkx::detail::null_terminated_string().c_str()[0] == '\0');
        }
        SUBCASE("string_view constructor is explicit") {
            static_assert(!std::is_convertible_v<std::string_view, nkx::detail::null_terminated_string>);
            static_assert(std::is_convertible_v<const char*, nkx::detail::null_terminated_string>);
            static_assert(std::is_convertible_v<const std::string&, nkx::detail::null_terminated_string>);
        }
    }

    TEST_CASE("null_terminated_string copies own their buffer") {
        nkx::detail::null_terminated_string original{std::string_view("first")};
        nkx::detail::null_terminated_string copy = original;
        CHECK(std::strcmp(copy.c_str(), "first") == 0);

        // Mutating the original's storage must not affect the copy
        original = nkx::detail::null_terminated_string{std::string_view("XXXXX")};
        CHECK(std::strcmp(copy.c_str(), "first") == 0);
    }

    TEST_CASE("null_terminated_string moves keep a valid buffer") {
        nkx::detail::null_terminated_string source{std::string_view("moved")};
        nkx::detail::null_terminated_string target = std::move(source);
        CHECK(std::strcmp(target.c_str(), "moved") == 0);

        // Reusing the moved-from object must not affect the target
        source = nkx::detail::null_terminated_string{std::string_view("YYYYY")};
        CHECK(std::strcmp(target.c_str(), "moved") == 0);
    }

    TEST_CASE("null_terminated_string: short string_view uses the inline buffer") {
        static_assert(nts::inline_capacity == 127);

        SUBCASE("typical title") {
            nts s{std::string_view("Demo Window Settings")};
            CHECK(stored_inline(s));
            CHECK(std::strcmp(s.c_str(), "Demo Window Settings") == 0);
        }
        SUBCASE("empty view") {
            nts s{std::string_view{}};
            CHECK(stored_inline(s));
            CHECK(s.c_str()[0] == '\0');
        }
        SUBCASE("exactly inline_capacity characters") {
            const std::string text(nts::inline_capacity, 'a');
            nts s{std::string_view(text)};
            CHECK(stored_inline(s));
            CHECK(std::strlen(s.c_str()) == nts::inline_capacity);
            CHECK(std::string_view(s.c_str()) == text);
        }
        SUBCASE("one past inline_capacity falls back to the heap") {
            const std::string text(nts::inline_capacity + 1, 'b');
            nts s{std::string_view(text)};
            CHECK_FALSE(stored_inline(s));
            CHECK(s.c_str() != text.c_str());
            CHECK(std::string_view(s.c_str()) == text);
        }
        SUBCASE("non-terminated slice is terminated inline") {
            std::string_view full = "Hello, World";
            nts s{full.substr(7, 5)};
            CHECK(stored_inline(s));
            CHECK(std::strcmp(s.c_str(), "World") == 0);
        }
        SUBCASE("c_string_like sources stay borrowed") {
            const char* cstr = "borrowed";
            nts s(cstr);
            CHECK(s.c_str() == cstr);
            CHECK_FALSE(stored_inline(s));
        }
        SUBCASE("to_null_terminated on custom types uses the inline buffer") {
            std::vector<char> v{'v', 'e', 'c'};
            auto s = nkx::detail::to_null_terminated(v);
            CHECK(stored_inline(s));
            CHECK(std::strcmp(s.c_str(), "vec") == 0);
        }
    }

    TEST_CASE("null_terminated_string: copies and moves own their storage in every mode") {
        const std::string long_text(300, 'L');

        SUBCASE("inline") {
            nts original{std::string_view("inline text")};
            nts copy = original;
            CHECK(stored_inline(copy));
            CHECK(copy.c_str() != original.c_str());

            nts moved = std::move(original);
            CHECK(stored_inline(moved));
            original = nts{std::string_view("XXXXXXXXXXX")}; // NOLINT(bugprone-use-after-move)
            CHECK(std::strcmp(copy.c_str(), "inline text") == 0);
            CHECK(std::strcmp(moved.c_str(), "inline text") == 0);
        }
        SUBCASE("heap") {
            nts original{std::string_view(long_text)};
            nts copy = original;
            CHECK(copy.c_str() != original.c_str());

            nts moved = std::move(original);
            original = nts{std::string_view(std::string(300, 'X'))}; // NOLINT(bugprone-use-after-move)
            CHECK(std::string_view(copy.c_str()) == long_text);
            CHECK(std::string_view(moved.c_str()) == long_text);
        }
        SUBCASE("assignment switches between modes") {
            nts s{std::string_view(long_text)};
            s = nts{std::string_view("short")};
            CHECK(stored_inline(s));
            CHECK(std::strcmp(s.c_str(), "short") == 0);

            const char* cstr = "borrowed";
            s = nts(cstr);
            CHECK(s.c_str() == cstr);

            s = nts{std::string_view(long_text)};
            CHECK(std::string_view(s.c_str()) == long_text);
        }
    }

    TEST_CASE("null_terminated_string: string_view construction is constexpr") {
        static_assert(std::char_traits<char>::length(nts(std::string_view("abc")).c_str()) == 3);
        static_assert(nts(std::string_view{}).c_str()[0] == '\0');
        // Heap path: transient constexpr allocation
        static_assert(std::char_traits<char>::length(
            nts(std::string_view("0123456789012345678901234567890123456789012345678901234567890123"
                                 "0123456789012345678901234567890123456789012345678901234567890123"
                                 "0123456789")).c_str()) == 138);
        CHECK(true);
    }

    TEST_CASE("to_null_terminated") {
        SUBCASE("c_string_like inputs are borrowed") {
            std::string str = "already terminated";
            auto a = nkx::detail::to_null_terminated(str);
            CHECK(a.c_str() == str.c_str());

            const char* cstr = "pointer";
            auto b = nkx::detail::to_null_terminated(cstr);
            CHECK(b.c_str() == cstr);

            char arr[] = "array";
            auto c = nkx::detail::to_null_terminated(arr);
            CHECK(c.c_str() == arr);
        }
        SUBCASE("string_view slice is copied and terminated") {
            std::string_view sv = "String View Slice";
            auto nt = nkx::detail::to_null_terminated(sv.substr(7, 4));
            CHECK(std::strcmp(nt.c_str(), "View") == 0);
            CHECK(nt.c_str()[4] == '\0');
        }
        SUBCASE("custom data()/size() types are copied and terminated") {
            std::vector<char> v{'v', 'e', 'c'};
            auto a = nkx::detail::to_null_terminated(v);
            CHECK(std::strcmp(a.c_str(), "vec") == 0);

            std::string backing = "spanned text";
            auto b = nkx::detail::to_null_terminated(std::span<const char>(backing.data(), 7));
            CHECK(std::strcmp(b.c_str(), "spanned") == 0);

            auto c = nkx::detail::to_null_terminated(custom_text{"custom!", 6});
            CHECK(std::strcmp(c.c_str(), "custom") == 0);
        }
        SUBCASE("nullptr C string") {
            const char* np = nullptr;
            auto nt = nkx::detail::to_null_terminated(np);
            REQUIRE(nt.c_str() != nullptr);
            CHECK(nt.c_str()[0] == '\0');
        }
    }

    // =========================================================================
    // UTF-8 helpers
    // =========================================================================

    TEST_CASE("utf8_encoded defaults") {
        nkx::detail::utf8_encoded e{};
        CHECK(e.length == 0);
        CHECK(e.view().empty());
        CHECK(e.c_str()[0] == '\0');
    }

    TEST_CASE("utf8_rune_count") {
        SUBCASE("ASCII") {
            CHECK(nkx::detail::utf8_rune_count("Nuklear") == 7);
            CHECK(nkx::detail::utf8_rune_count("a") == 1);
        }
        SUBCASE("empty (non-null) string") {
            CHECK(nkx::detail::utf8_rune_count("") == 0);
        }
        SUBCASE("default string_view with null data") {
            CHECK(nkx::detail::utf8_rune_count(std::string_view{}) == 0);
        }
        SUBCASE("multi-byte sequences of every length") {
            CHECK(nkx::detail::utf8_rune_count("Тест") == 4);        // 2-byte Cyrillic
            CHECK(nkx::detail::utf8_rune_count("日本語") == 3);       // 3-byte CJK
            CHECK(nkx::detail::utf8_rune_count("🚀🎉") == 2);         // 4-byte emoji
            CHECK(nkx::detail::utf8_rune_count("GUI 🚀 2026") == 10); // mixed
        }
        SUBCASE("respects string_view bounds, not the null terminator") {
            std::string_view sv = "abcdef";
            CHECK(nkx::detail::utf8_rune_count(sv.substr(1, 3)) == 3);
        }
        SUBCASE("truncated trailing sequence is not counted") {
            std::string_view full = "AТ"; // 'A' + 2-byte 'Т'
            CHECK(nkx::detail::utf8_rune_count(full.substr(0, 2)) == 1);
        }
        SUBCASE("stray continuation bytes count as one rune each") {
            CHECK(nkx::detail::utf8_rune_count("\x80\x80"sv) == 2);
        }
    }

    TEST_CASE("utf8_decode") {
        SUBCASE("ASCII") {
            auto [rune, bytes] = nkx::detail::utf8_decode("ABC");
            CHECK(rune == 'A');
            CHECK(bytes == 1);
        }
        SUBCASE("2-byte sequence") {
            auto [rune, bytes] = nkx::detail::utf8_decode("Тест");
            CHECK(rune == 0x0422);
            CHECK(bytes == 2);
        }
        SUBCASE("3-byte sequence") {
            auto [rune, bytes] = nkx::detail::utf8_decode("€");
            CHECK(rune == 0x20AC);
            CHECK(bytes == 3);
        }
        SUBCASE("4-byte sequence") {
            auto [rune, bytes] = nkx::detail::utf8_decode("🚀");
            CHECK(rune == 0x1F680);
            CHECK(bytes == 4);
        }
        SUBCASE("only the first rune is consumed") {
            auto [rune, bytes] = nkx::detail::utf8_decode("éa");
            CHECK(rune == 0xE9);
            CHECK(bytes == 2);
        }
        SUBCASE("default string_view with null data") {
            auto [rune, bytes] = nkx::detail::utf8_decode(std::string_view{});
            CHECK(rune == 0);
            CHECK(bytes == 0);
        }
        SUBCASE("top code point of each length class") {
            for (auto [text, expected, len] : {std::tuple{"\x7F"sv, nk_rune{0x7F}, 1},
                                               std::tuple{"\xDF\xBF"sv, nk_rune{0x7FF}, 2},
                                               std::tuple{"\xEF\xBF\xBF"sv, nk_rune{0xFFFF}, 3},
                                               std::tuple{"\xF4\x8F\xBF\xBF"sv, nk_rune{0x10FFFF}, 4}}) {
                CAPTURE(expected);
                auto [rune, bytes] = nkx::detail::utf8_decode(text);
                CHECK(rune == expected);
                CHECK(bytes == len);
            }
        }
        SUBCASE("last surrogate U+DFFF is rejected") {
            auto [rune, bytes] = nkx::detail::utf8_decode("\xED\xBF\xBF"sv);
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 3);
        }
        SUBCASE("above U+10FFFF is rejected") {
            auto [rune, bytes] = nkx::detail::utf8_decode("\xF4\x90\x80\x80"sv); // U+110000
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 4);
        }
        SUBCASE("empty (non-null) input") {
            auto [rune, bytes] = nkx::detail::utf8_decode("");
            CHECK(rune == 0);
            CHECK(bytes == 0);
        }
        SUBCASE("stray continuation byte decodes to U+FFFD, consuming 1 byte") {
            auto [rune, bytes] = nkx::detail::utf8_decode("\x80"sv);
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 1);
        }
        SUBCASE("truncated sequence decodes to U+FFFD, consuming 0 bytes") {
            std::string_view euro = "€";
            auto [rune, bytes] = nkx::detail::utf8_decode(euro.substr(0, 2));
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 0);
        }
        SUBCASE("overlong encoding is rejected") {
            auto [rune, bytes] = nkx::detail::utf8_decode("\xC0\x80"sv);
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 2);
        }
        SUBCASE("encoded UTF-16 surrogate is rejected") {
            auto [rune, bytes] = nkx::detail::utf8_decode("\xED\xA0\x80"sv); // U+D800
            CHECK(rune == NK_UTF_INVALID);
            CHECK(bytes == 3);
        }
    }

    TEST_CASE("utf8_encode") {
        SUBCASE("1-byte") {
            auto e = nkx::detail::utf8_encode('Z');
            CHECK(e.length == 1);
            CHECK(e.view() == "Z");
            CHECK(e.c_str()[1] == '\0');
        }
        SUBCASE("2-byte") {
            auto e = nkx::detail::utf8_encode(0x0422);
            CHECK(e.length == 2);
            CHECK(e.view() == "Т");
            CHECK(e.c_str()[2] == '\0');
        }
        SUBCASE("3-byte") {
            auto e = nkx::detail::utf8_encode(0x20AC);
            CHECK(e.length == 3);
            CHECK(e.view() == "€");
            CHECK(e.c_str()[3] == '\0');
        }
        SUBCASE("4-byte") {
            auto e = nkx::detail::utf8_encode(0x1F680);
            CHECK(e.length == 4);
            CHECK(e.view() == "🚀");
            CHECK(e.c_str()[4] == '\0');
            CHECK(std::strcmp(e.c_str(), "🚀") == 0);
        }
        SUBCASE("length boundaries") {
            CHECK(nkx::detail::utf8_encode(0x7F).length == 1);
            CHECK(nkx::detail::utf8_encode(0x80).length == 2);
            CHECK(nkx::detail::utf8_encode(0x7FF).length == 2);
            CHECK(nkx::detail::utf8_encode(0x800).length == 3);
            CHECK(nkx::detail::utf8_encode(0xFFFF).length == 3);
            CHECK(nkx::detail::utf8_encode(0x10000).length == 4);
            CHECK(nkx::detail::utf8_encode(0x10FFFF).length == 4);
            CHECK(nkx::detail::utf8_encode(0x10FFFF).view() == "\xF4\x8F\xBF\xBF"sv);
        }
        SUBCASE("surrogates and out-of-range runes encode as U+FFFD") {
            for (nk_rune bad : {nk_rune{0xD800}, nk_rune{0xDBFF}, nk_rune{0xDC00}, nk_rune{0xDFFF}, nk_rune{0x110000}, nk_rune{0xFFFFFFFF}}) {
                CAPTURE(bad);
                auto e = nkx::detail::utf8_encode(bad);
                CHECK(e.length == 3);
                CHECK(e.view() == "\xEF\xBF\xBD"sv);
            }
        }
    }

    TEST_CASE("utf8 encode/decode round trip over the Unicode range") {
        // Surrogates are not Unicode scalar values and are skipped
        auto skip = [](nk_rune cp) { return cp >= 0xD800 && cp <= 0xDFFF; };

        int mismatches = 0;
        nk_rune first_bad = 0;
        for (nk_rune cp = 1; cp <= 0x10FFFF; ++cp) {
            if (skip(cp)) continue;
            auto enc = nkx::detail::utf8_encode(cp);
            auto [dec, bytes] = nkx::detail::utf8_decode(enc.view());
            if (dec != cp || bytes != enc.length || nkx::detail::utf8_rune_count(enc.view()) != 1) {
                if (mismatches++ == 0) first_bad = cp;
            }
        }
        CAPTURE(first_bad);
        CHECK(mismatches == 0);
    }

    TEST_CASE("utf8 helpers interoperate with to_nk") {
        std::string text = "Привет, мир! 🌍";
        auto span = nkx::detail::to_nk(text);
        CHECK(span.length == static_cast<int>(text.size()));
        CHECK(nkx::detail::utf8_rune_count(span) == 14);

        std::string rebuilt;
        std::string_view rest = span;
        while (!rest.empty()) {
            auto [rune, bytes] = nkx::detail::utf8_decode(rest);
            REQUIRE(bytes > 0);
            rebuilt += nkx::detail::utf8_encode(rune).view();
            rest.remove_prefix(static_cast<std::size_t>(bytes));
        }
        CHECK(rebuilt == text);
    }
}
