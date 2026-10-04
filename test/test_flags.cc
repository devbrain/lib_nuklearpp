/**
 * @file test_flags.cc
 * @brief Unit tests for nkx::flags and NKX_DECLARE_FLAGS
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/flags.hh>

#include <cstdint>
#include <type_traits>

namespace nkx::test_flags {
    enum class window : nk_flags {
        border = NK_WINDOW_BORDER,
        movable = NK_WINDOW_MOVABLE,
        scalable = NK_WINDOW_SCALABLE,
        title = NK_WINDOW_TITLE
    };

    enum class align : nk_flags { left = 1, right = 2 };

    // Signed underlying type (the enum class default)
    enum class signed_bits { a = 1, b = 2, c = 4 };

    // Narrow underlying type
    enum class small_bits : std::uint8_t { a = 1, b = 2, c = 4 };

    NKX_DECLARE_FLAGS(window);
    NKX_DECLARE_FLAGS(align);
    NKX_DECLARE_FLAGS(signed_bits);
    NKX_DECLARE_FLAGS(small_bits);

    // Deliberately NOT opted in: a "pick one" enum
    enum class tree_type { tab, node };
}

namespace app {
    // User enum outside namespace nk
    enum class mine : unsigned { m = 1, n = 2 };
    NKX_DECLARE_FLAGS(mine);
}

// Enum in the global namespace
enum class global_bits : unsigned { g = 1, h = 2 };
NKX_DECLARE_FLAGS(global_bits);

namespace {
    using nkx::test_flags::window;
    using nkx::test_flags::align;
    using nkx::test_flags::signed_bits;
    using nkx::test_flags::small_bits;
    using nkx::test_flags::tree_type;
    using window_flags = nkx::flags<window>;

    template<typename A, typename B>
    concept can_or = requires(A a, B b) { a | b; };

    template<typename A, typename B>
    concept can_and = requires(A a, B b) { a & b; };

    template<typename A, typename B>
    concept can_eq = requires(A a, B b) { a == b; };

    template<typename A, typename B>
    concept can_add = requires(A a, B b) { a + b; };

    template<typename T>
    concept can_complement = requires(T t) { ~t; };

    template<typename T>
    concept can_flags = requires { typename nkx::flags<T>; };
}

namespace nkx::test_flags_caller {
    struct unrelated {};
    [[maybe_unused]] constexpr unrelated operator|(unrelated, unrelated) noexcept { return {}; }

    constexpr nkx::flags<nkx::test_flags::window> combine() noexcept {
        return nkx::test_flags::window::border | nkx::test_flags::window::title;
    }
}

// Nuklear's unscoped C enums must keep built-in integer semantics, even inside namespace nk
namespace nkx::test_flags {
    inline constexpr auto c_combo = NK_WINDOW_BORDER | NK_WINDOW_MOVABLE;
    static_assert(std::is_integral_v<std::remove_const_t<decltype(c_combo)>>);
}

TEST_SUITE("nuklearpp_flags") {

    // =========================================================================
    // Opt-in trait
    // =========================================================================

    TEST_CASE("is_flags_enum / flags_enum opt-in") {
        static_assert(nkx::is_flags_enum<window>);
        static_assert(nkx::is_flags_enum<app::mine>);
        static_assert(!nkx::is_flags_enum<tree_type>);
        static_assert(!nkx::is_flags_enum<nk_panel_flags>);
        static_assert(!nkx::is_flags_enum<int>);

        static_assert(nkx::flags_enum<window>);
        static_assert(nkx::flags_enum<small_bits>);
        static_assert(!nkx::flags_enum<tree_type>);
        static_assert(!nkx::flags_enum<nk_panel_flags>);

        // flags<E> itself is constrained
        static_assert(can_flags<window>);
        static_assert(!can_flags<tree_type>);
        static_assert(!can_flags<int>);
    }

    TEST_CASE("enums that didn't opt in get no operators") {
        static_assert(!can_or<tree_type, tree_type>);
        static_assert(!can_and<tree_type, tree_type>);
        static_assert(!can_complement<tree_type>);
    }

    TEST_CASE("user enums outside namespace nkx can opt in") {
        constexpr auto f = app::mine::m | app::mine::n;
        static_assert(std::is_same_v<std::remove_const_t<decltype(f)>, nkx::flags<app::mine>>);
        static_assert(f.raw() == 3u);
        CHECK(f.has(app::mine::m));

        constexpr auto g = global_bits::g | global_bits::h;
        static_assert(std::is_same_v<std::remove_const_t<decltype(g)>, nkx::flags<global_bits>>);
        static_assert(nkx::is_flags_enum<global_bits>);
    }

    TEST_CASE("operators are found from an unrelated namespace") {
        // ADL must locate the operators even when the caller's namespace declares its own operator|
        CHECK(nkx::test_flags_caller::combine() == (window::border | window::title));
    }

    // =========================================================================
    // Construction
    // =========================================================================

    TEST_CASE("construction") {
        constexpr window_flags none;
        static_assert(none.empty());
        static_assert(none.raw() == 0u);

        constexpr window_flags one = window::border;
        static_assert(one.raw() == NK_WINDOW_BORDER);

        constexpr window_flags from_raw(NK_WINDOW_BORDER | NK_WINDOW_TITLE);
        static_assert(from_raw.has(window::border | window::title));

        // E converts implicitly; raw integers only explicitly
        static_assert(std::is_convertible_v<window, window_flags>);
        static_assert(!std::is_convertible_v<nk_flags, window_flags>);
        static_assert(std::is_constructible_v<window_flags, nk_flags>);

        // Different enums don't convert into each other's flags
        static_assert(!std::is_convertible_v<align, window_flags>);
        static_assert(!std::is_constructible_v<window_flags, align>);
        CHECK(true);
    }

    // =========================================================================
    // Operators
    // =========================================================================

    TEST_CASE("operators accept every combination of E and flags<E>") {
        constexpr window_flags f = window::border;

        static_assert(std::is_same_v<decltype(window::border | window::movable), window_flags>);
        static_assert(std::is_same_v<decltype(f | window::movable), window_flags>);
        static_assert(std::is_same_v<decltype(window::movable | f), window_flags>);
        static_assert(std::is_same_v<decltype(f | f), window_flags>);
        static_assert(std::is_same_v<decltype(window::border & window::movable), window_flags>);
        static_assert(std::is_same_v<decltype(window::border ^ window::movable), window_flags>);
        static_assert(std::is_same_v<decltype(~window::border), window_flags>);

        static_assert((window::border | window::movable).raw() == (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE));
        static_assert((window::movable | f).raw() == (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE));
        static_assert((window::border & window::movable).empty());
        static_assert(((window::border | window::movable) & window::movable) == window::movable);
        static_assert(((window::border | window::movable) ^ window::border) == window::movable);
        static_assert((window::border ^ window::border).empty());
        static_assert((window::border | window::movable | window::title).has(window::title));
        static_assert(~~window_flags(window::border) == window::border);
        CHECK(true);
    }

    TEST_CASE("compound assignment") {
        window_flags f;
        f |= window::border;
        f |= window::movable | window::title;
        CHECK(f.raw() == (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_TITLE));

        f &= ~window::movable; // clear one flag
        CHECK(f == (window::border | window::title));

        f ^= window::title; // toggle off
        CHECK(f == window::border);
        f ^= window::title; // toggle on
        CHECK(f == (window::border | window::title));

        f &= window::scalable; // keep only a flag that isn't set
        CHECK(f.empty());
    }

    TEST_CASE("complement inverts all underlying bits") {
        static_assert((~window_flags{}).raw() == ~nk_flags{0});
        static_assert((~small_bits::a).raw() == 0xFE);
        CHECK(true);
    }

    // =========================================================================
    // Queries
    // =========================================================================

    TEST_CASE("has / any / empty / bool") {
        constexpr auto f = window::border | window::title;

        static_assert(f.has(window::border));
        static_assert(f.has(window::border | window::title));
        static_assert(!f.has(window::border | window::movable));
        static_assert(f.has(window_flags{})); // the empty set is always contained

        static_assert(f.any(window::border | window::movable));
        static_assert(!f.any(window::movable | window::scalable));
        static_assert(!f.any(window_flags{}));

        static_assert(!f.empty());
        static_assert(window_flags{}.empty());

        // Explicit bool: usable in conditions, not as an implicit conversion
        static_assert(!std::is_convertible_v<window_flags, bool>);
        static_assert(std::is_constructible_v<bool, window_flags>);
        CHECK(static_cast<bool>(f));
        CHECK_FALSE(static_cast<bool>(window_flags{}));
        if (f) {
            CHECK(true);
        } else {
            FAIL("non-empty flags tested false");
        }
    }

    TEST_CASE("equality") {
        static_assert(window_flags(window::border) == window::border);
        static_assert(window::border == window_flags(window::border));
        static_assert((window::border | window::movable) == (window::movable | window::border));
        static_assert((window::border | window::movable) != window::border);
        CHECK(true);
    }

    // =========================================================================
    // Type safety
    // =========================================================================

    TEST_CASE("flags of different enums don't mix") {
        using align_flags = nkx::flags<align>;

        static_assert(!can_eq<window_flags, align_flags>);
        static_assert(!can_or<window_flags, align_flags>);
        static_assert(!can_or<window, align>);
        static_assert(!can_or<window_flags, align>);
        static_assert(!can_and<window_flags, align_flags>);
        CHECK(true);
    }

    TEST_CASE("flags don't decay to integers") {
        static_assert(!std::is_convertible_v<window_flags, nk_flags>);
        static_assert(!std::is_convertible_v<window_flags, int>);
        static_assert(!can_add<window_flags, int>);
        static_assert(!can_or<window_flags, nk_flags>);
        static_assert(!can_or<window_flags, int>);
        static_assert(!can_eq<window_flags, nk_flags>);
        CHECK(true);
    }

    // =========================================================================
    // Nuklear interop
    // =========================================================================

    TEST_CASE("to_nk converts to nk_flags for any underlying type") {
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(window_flags{})), nk_flags>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(nkx::flags<signed_bits>{})), nk_flags>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(nkx::flags<small_bits>{})), nk_flags>);
        static_assert(noexcept(nkx::detail::to_nk(window_flags{})));

        static_assert(nkx::detail::to_nk(window::border | window::movable) == (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE));
        static_assert(nkx::detail::to_nk(signed_bits::a | signed_bits::c) == 5u);
        static_assert(nkx::detail::to_nk(small_bits::b | small_bits::c) == 6u);
        CHECK(true);
    }

    TEST_CASE("to_nk result drives the real Nuklear API") {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };

        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));

        const auto wf = window::border | window::title;
        CHECK(nk_begin(&ctx, "FlagsTest", nk_rect(0, 0, 200, 100), nkx::detail::to_nk(wf)));
        const nk_flags panel = ctx.current->flags;
        nk_end(&ctx);

        CHECK((panel & NK_WINDOW_BORDER) != 0);
        CHECK((panel & NK_WINDOW_TITLE) != 0);
        CHECK((panel & NK_WINDOW_MOVABLE) == 0);
        nk_free(&ctx);
    }
}
