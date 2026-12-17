/**
 * @file test_adapters.cc
 * @brief Unit tests for a library's own types in nkx's calls: images (nkx::image_ref, to_nk_image), fonts
 * (to_nk_font), identities (enumerators, to_nk_id), enumerations' choices (nkx::choices_for), geometry types opted
 * out (nkx::disable_geometry), any point and rectangle type in style fields, and option fields taking what the
 * matching parameter takes.
 */

// A type whose conversions are declared outside its namespace, in the global one, and before nkx's headers, so
// ordinary lookup at nkx's templates could see them: nkx's own declarations of the names hide them there, and
// argument-dependent lookup doesn't find them, so nkx takes it as no image, font or identity.
struct nk_image;
namespace nkx {
    class font_ref;
    struct id;
}
namespace elsewhere {
    struct thing {
        int value;
    };
}
inline struct nk_image to_nk_image(const elsewhere::thing& t);
inline nkx::font_ref to_nk_font(const elsewhere::thing&);
inline nkx::id to_nk_id(const elsewhere::thing& t);

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/cursor.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/id.hh>
#include <nuklearpp/image.hh>
#include <nuklearpp/image_ref.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/menu.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/tree.hh>

#include "widget_frames.hh"

#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string_view>
#include <type_traits>

using test_support::frames;
using test_support::no_input;

// A renderer's own types, as a game engine has them
namespace engine {
    /// A picture of the engine's: Nuklear sees it as the sub-image `id` of a w x h texture.
    struct picture {
        int id;
        nk_ushort w, h;
    };

    inline struct nk_image to_nk_image(const picture& p) {
        return nk_subimage_id(p.id, p.w, p.h, nk_rect(0, 0, p.w, p.h));
    }

    /// An asset name of the engine's: a string type (data(), size()) that is an image too, the asset's picture.
    struct asset_name {
        std::string_view name;
        [[nodiscard]] const char* data() const noexcept { return name.data(); }
        [[nodiscard]] std::size_t size() const noexcept { return name.size(); }
    };

    inline struct nk_image to_nk_image(const asset_name&) {
        return nk_image_id(9);
    }

    /// An asset path of the engine's: a string type (converting to std::string_view) that is an image too.
    struct asset_path {
        std::string_view path;
        operator std::string_view() const noexcept { return path; } // NOLINT(google-explicit-constructor)
    };

    inline struct nk_image to_nk_image(const asset_path&) {
        return nk_image_id(10);
    }

    /// A font handle of the engine's, naming one of its Nuklear fonts.
    struct font_handle {
        std::size_t index;
    };

    inline nk_user_font& font_table(std::size_t i) {
        static std::array<nk_user_font, 2> table = [] {
            std::array<nk_user_font, 2> t{};
            for (std::size_t k = 0; k < t.size(); ++k) {
                t[k] = test_support::make_font();
                t[k].height = 10.0f + static_cast<float>(k) * 10.0f;
            }
            return t;
        }();
        return table[i];
    }

    inline nkx::font_ref to_nk_font(font_handle h) {
        return font_table(h.index);
    }

    /// A font of the engine's that owns its Nuklear font, which goes with it: a temporary one is refused.
    struct owned_font {
        std::size_t index;
    };

    inline nkx::font_ref to_nk_font(const owned_font& f) {
        return font_table(f.index);
    }

    nkx::font_ref to_nk_font(const owned_font&&) = delete;

    /// A handle of the engine's, naming a unit.
    struct unit_handle {
        std::uint32_t index;
    };

    constexpr nkx::id to_nk_id(unit_handle h) noexcept {
        return nkx::id{h.index};
    }

    /// A position in the game world: the members of a point, but never a UI point.
    struct world_pos {
        float x, y;
    };

    /// A rectangle in the game world.
    struct world_rect {
        float x, y, w, h;
    };

    /// A size in the game world.
    struct world_size {
        float w, h;
    };

    /// A UI-space point of the engine's.
    struct screen_pos {
        float x, y;
    };

    struct screen_rect {
        float x, y, w, h;
    };

    struct rgba {
        std::uint8_t r, g, b, a;
    };

    enum class stance { hold, attack, retreat };

    constexpr std::array<nkx::combo_choice<stance>, 3> choices(nkx::choices_for<stance>) {
        return {{{stance::hold, "Hold"}, {stance::attack, "Attack"}, {stance::retreat, "Retreat"}}};
    }

    enum class unlisted { a, b };

    /// A picture of an atlas whose table holds its Nuklear images: the hook returns a reference into the table.
    struct atlas_picture {
        std::size_t index;
    };

    inline const struct nk_image& to_nk_image(const atlas_picture& p) {
        static const std::array<struct nk_image, 2> table{nk_subimage_id(3, 64, 64, nk_rect(0, 0, 32, 32)),
                                                          nk_subimage_id(3, 64, 64, nk_rect(32, 0, 32, 32))};
        return table[p.index];
    }

    /// A font of a theme, whose table holds the references: the hook returns one of them.
    struct theme_font {
        std::size_t index;
    };

    inline const nkx::font_ref& to_nk_font(const theme_font& f) {
        static const std::array<nkx::font_ref, 2> table{font_table(0), font_table(1)};
        return table[f.index];
    }

    /// A squad of the engine's, whose identity is kept in a table: the hook returns a reference into it.
    struct squad_handle {
        std::size_t index;
    };

    inline const nkx::id& to_nk_id(const squad_handle& h) {
        static const std::array<nkx::id, 2> table{nkx::id{"red"}, nkx::id{"blue"}};
        return table[h.index];
    }

    /// An enumeration whose choices are generated: a view of choices made on the fly, returned by value.
    enum class level { low, mid, high };

    inline constexpr std::array<std::string_view, 3> level_names{"Low", "Mid", "High"};

    constexpr auto choices(nkx::choices_for<level>) {
        return std::views::iota(0, 3) | std::views::transform([](int i) {
            return nkx::combo_choice<level>{static_cast<level>(i), level_names[static_cast<std::size_t>(i)]};
        });
    }
}

// (the conversions of elsewhere::thing, declared before nkx's headers above)
inline struct nk_image to_nk_image(const elsewhere::thing& t) {
    return nk_image_id(t.value);
}

inline nkx::font_ref to_nk_font(const elsewhere::thing&) {
    return engine::font_table(0);
}

inline nkx::id to_nk_id(const elsewhere::thing& t) {
    return nkx::id{t.value};
}

template<>
inline constexpr bool nkx::disable_geometry<engine::world_pos> = true;
template<>
inline constexpr bool nkx::disable_geometry<engine::world_rect> = true;
template<>
inline constexpr bool nkx::disable_geometry<engine::world_size> = true;

namespace {
    constexpr engine::picture k_coin{7, 32, 16};

    template<typename T>
    concept takes_point = requires(const T& t) { nkx::point(t); };

    template<typename T>
    concept takes_rect = requires(const T& t) { nkx::rect(t); };

    template<typename T>
    concept takes_size = requires(const T& t) { nkx::size(t); };
}

TEST_SUITE("nuklearpp_adapters") {

    // =========================================================================
    // Geometry types opted out
    // =========================================================================

    TEST_CASE("a type opted out with disable_geometry is no point, size or rectangle; its twin still is") {
        static_assert(!nkx::detail::vector2_like<engine::world_pos>);
        static_assert(!nkx::detail::rect_like<engine::world_rect>);
        static_assert(!nkx::detail::size_like<engine::world_rect>); // not a size either, for its w and h
        static_assert(!nkx::detail::size_like<engine::world_size>);
        static_assert(!takes_point<engine::world_pos>);
        static_assert(!takes_rect<engine::world_rect>);
        static_assert(!takes_size<engine::world_size>);
        static_assert(!std::is_convertible_v<engine::world_pos, nkx::point>);

        static_assert(nkx::detail::vector2_like<engine::screen_pos>);
        static_assert(nkx::detail::rect_like<engine::screen_rect>);
        static_assert(std::is_convertible_v<engine::screen_pos, nkx::point>);
        CHECK(nkx::point(engine::screen_pos{3, 4}).x == doctest::Approx(3));
    }

    // =========================================================================
    // Option fields
    // =========================================================================

    TEST_CASE("an option field takes what the matching parameter takes") {
        const nkx::image_options tinted{.tint = engine::rgba{255, 0, 0, 128}};
        REQUIRE(tinted.tint.has_value());
        CHECK(tinted.tint->a == 128);

        const nkx::optional<nkx::point> at = engine::screen_pos{5, 6};
        REQUIRE(at.has_value());
        CHECK(at->y == doctest::Approx(6));

        const nkx::optional<nkx::image_ref> icon = k_coin;
        REQUIRE(icon.has_value());
        CHECK(icon->native().handle.id == 7);

        static_assert(!std::is_constructible_v<nkx::optional<nkx::point>, engine::world_pos>);
    }

    // =========================================================================
    // Images
    // =========================================================================

    TEST_CASE("image_ref: from an nk_image or a type with to_nk_image; image_like says which") {
        static_assert(nkx::image_like<struct nk_image>);
        static_assert(nkx::image_like<nkx::image_ref>);
        static_assert(nkx::image_like<engine::picture>);
        static_assert(!nkx::image_like<int>);
        static_assert(!nkx::image_like<engine::world_pos>);
        static_assert(std::is_trivially_copyable_v<nkx::image_ref>);

        const nkx::image_ref coin = k_coin;
        CHECK(coin.native().handle.id == 7);
        CHECK(coin.native().w == 32);
        CHECK(coin.native().region[2] == 32);
        CHECK(coin.native().region[3] == 16);
        const nkx::image_ref plain = nk_image_id(3);
        CHECK(plain.native().handle.id == 3);
    }

    TEST_CASE("an engine picture is an image in nkx::image, buttons, selectables and trees") {
        frames f;
        bool selected = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 5) {
                nkx::image(ctx, k_coin);
                nkx::image(ctx, {.tint = engine::rgba{0, 255, 0, 255}}, k_coin);
                (void)nkx::button(ctx, k_coin);
                (void)nkx::button(ctx, k_coin, "Buy");
                (void)nkx::selectable(ctx, selected, k_coin, "Coin");
            }
            nkx_tree(ctx, nkx::tree_kind::node, k_coin, "Treasury") {}
        });
        REQUIRE(f.images.size() == 6);
        for (const auto& image : f.images) {
            CHECK(image.id == 7);
        }
        CHECK(f.images[1].tint.r == 0);
        CHECK(f.drew("Buy"));
        CHECK(f.drew("Treasury"));
    }

    TEST_CASE("a string type that is an image too is text in a label, alone or among other arguments") {
        static_assert(nkx::detail::text_like<engine::asset_name> && nkx::image_like<engine::asset_name>);
        static_assert(nkx::detail::text_like<engine::asset_path> && nkx::image_like<engine::asset_path>);
        frames f;
        const engine::asset_name sword{"sword"};
        const engine::asset_path shield{"shield.png"};
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                (void)nkx::label(ctx, sword);
                (void)nkx::label(ctx, "Asset: ", sword);
            }
            nkx_row(ctx, 30, 2) {
                (void)nkx::label(ctx, shield);
                (void)nkx::label(ctx, "Path: ", shield);
            }
        });
        CHECK(f.drew("sword"));
        CHECK(f.drew("Asset: sword"));
        CHECK(f.drew("shield.png"));
        CHECK(f.drew("Path: shield.png"));
        CHECK(f.images.empty());
    }

    TEST_CASE("a string type that is an image too is text in buttons as in labels: no icon is taken from it") {
        static_assert(!nkx::detail::is_image_v<engine::asset_name> && !nkx::detail::is_icon_v<engine::asset_path>);
        frames f;
        const engine::asset_name sword{"sword"};
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                (void)nkx::button(ctx, sword, " x2");
                (void)nkx::button(ctx, "Take ", sword, "?");
            }
        });
        CHECK(f.drew("sword x2"));
        CHECK(f.drew("Take sword?"));
        CHECK(f.images.empty());
    }

    TEST_CASE("a canvas draws an engine picture and a nine-slice of one") {
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx::canvas(ctx).image(nk_rect(10, 60, 32, 16), k_coin); // inside the window's clip
            nkx::canvas(ctx).nine_slice(nk_rect(10, 100, 100, 40), nkx::nine_slice_image(k_coin, 4, 4, 4, 4));
        });
        REQUIRE(f.images.size() == 10); // one, then nine slices
        for (const auto& image : f.images) {
            CHECK(image.id == 7);
        }
    }

    TEST_CASE("nine_slice_image keeps the image and the borders") {
        const struct nk_nine_slice slice = nkx::nine_slice_image(k_coin, 1, 2, 3, 4);
        CHECK(slice.img.handle.id == 7);
        CHECK(slice.img.region[2] == 32);
        CHECK(slice.l == 1);
        CHECK(slice.t == 2);
        CHECK(slice.r == 3);
        CHECK(slice.b == 4);
    }

    TEST_CASE("cursor_image keeps the image, its size and its hotspot") {
        const struct nk_cursor arrow = nkx::cursor_image(k_coin, {16, 16}, {1, 2});
        CHECK(arrow.img.handle.id == 7);
        CHECK(arrow.size.x == doctest::Approx(16));
        CHECK(arrow.offset.y == doctest::Approx(2));
    }

    TEST_CASE("style items and style fields take an engine picture, a nine-slice and any color") {
        const struct nk_style_item background = nkx::item(k_coin);
        CHECK(background.type == NK_STYLE_ITEM_IMAGE);
        CHECK(background.data.image.handle.id == 7);

        using item_override = nkx::style_override<struct nk_style_item>;
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, engine::picture>);
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, nkx::image_ref>);
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, struct nk_nine_slice>);
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, engine::rgba>);

        struct nk_style_item field = nkx::item(nk_rgb(1, 2, 3));
        {
            nkx::style_override image(field, k_coin);
            CHECK(field.type == NK_STYLE_ITEM_IMAGE);
            CHECK(field.data.image.handle.id == 7);
        }
        CHECK(field.type == NK_STYLE_ITEM_COLOR);
        {
            nkx::style_override slice(field, nkx::nine_slice_image(k_coin, 4, 4, 4, 4));
            CHECK(field.type == NK_STYLE_ITEM_NINE_SLICE);
        }
        CHECK(field.type == NK_STYLE_ITEM_COLOR);
    }

    TEST_CASE("style fields take any point, size and rectangle type, and refuse opted-out ones") {
        using vec_override = nkx::style_override<struct nk_vec2>;
        using rect_override = nkx::style_override<struct nk_rect>;
        static_assert(std::is_constructible_v<vec_override, struct nk_vec2&, engine::screen_pos>);
        static_assert(std::is_constructible_v<rect_override, struct nk_rect&, engine::screen_rect>);
        static_assert(!std::is_constructible_v<vec_override, struct nk_vec2&, engine::world_pos>);
        static_assert(!std::is_constructible_v<vec_override, struct nk_vec2&, engine::world_size>);
        static_assert(!std::is_constructible_v<rect_override, struct nk_rect&, engine::world_rect>);

        struct nk_vec2 padding{1, 1};
        struct nk_rect bounds{0, 0, 1, 1};
        {
            nkx::style_override p(padding, engine::screen_pos{4, 5});
            nkx::style_override b(bounds, engine::screen_rect{1, 2, 3, 4});
            CHECK(padding.x == doctest::Approx(4));
            CHECK(padding.y == doctest::Approx(5));
            CHECK(bounds.w == doctest::Approx(3));
        }
        CHECK(padding.x == doctest::Approx(1));
        CHECK(bounds.w == doctest::Approx(1));
    }

    // =========================================================================
    // Fonts
    // =========================================================================

    TEST_CASE("a conversion may return its type by reference; one declared outside the type's namespace isn't found") {
        static_assert(nkx::image_like<engine::atlas_picture>);
        static_assert(nkx::font_like<engine::theme_font>);
        static_assert(nkx::id_like<engine::squad_handle>);
        static_assert(!nkx::image_like<elsewhere::thing>);
        static_assert(!nkx::font_like<elsewhere::thing>);
        static_assert(!nkx::id_like<elsewhere::thing>);

        const nkx::image_ref right = engine::atlas_picture{1};
        CHECK(right.native().handle.id == 3);
        CHECK(right.native().region[0] == 32);
        const nkx::font_ref big = engine::theme_font{1};
        CHECK(big == &engine::font_table(1));
        const nkx::id blue = engine::squad_handle{1};
        CHECK(blue == nkx::id{"blue"});
        // (the global functions are real: called directly, they work)
        CHECK(to_nk_id(elsewhere::thing{5}) == nkx::id{5});
        CHECK(to_nk_image(elsewhere::thing{5}).handle.id == 5);
        CHECK(to_nk_font(elsewhere::thing{5}) == &engine::font_table(0));
    }

    TEST_CASE("a font handle with to_nk_font is a font, temporaries included") {
        static_assert(nkx::font_like<engine::font_handle>);
        static_assert(nkx::font_like<nk_user_font>);
        static_assert(!nkx::font_like<int>);

        const nkx::font_ref big = engine::font_handle{1};
        CHECK(big == &engine::font_table(1));
        CHECK(big->height == doctest::Approx(20));

        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx::set_font(ctx, engine::font_handle{1});
            CHECK(nkx::font_height(ctx) == doctest::Approx(20));
            nkx::set_font(ctx, f.font);
        });
    }

    TEST_CASE("a font handle that owns its font is a font as an lvalue; a temporary one doesn't compile") {
        static_assert(nkx::font_like<engine::owned_font>);
        static_assert(std::is_constructible_v<nkx::font_ref, engine::owned_font&>);
        static_assert(std::is_constructible_v<nkx::font_ref, const engine::owned_font&>);
        static_assert(!std::is_constructible_v<nkx::font_ref, engine::owned_font>);
        static_assert(!std::is_constructible_v<nkx::font_ref, engine::owned_font&&>);
        static_assert(!std::is_constructible_v<nkx::font_ref, const engine::owned_font&&>);
        static_assert(!std::is_convertible_v<engine::owned_font, nkx::font_ref>);
        // A handle whose library keeps its font stays a font as a temporary
        static_assert(std::is_convertible_v<engine::font_handle, nkx::font_ref>);

        const engine::owned_font big{1};
        const nkx::font_ref ref = big;
        CHECK(ref == &engine::font_table(1));

        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx::set_font(ctx, big);
            CHECK(nkx::font_height(ctx) == doctest::Approx(20));
            nkx::set_font(ctx, f.font);
        });
    }

    // =========================================================================
    // Identities
    // =========================================================================

    TEST_CASE("an enumerator is the key of its value; a handle with to_nk_id is its library's identity") {
        enum class small : std::int8_t { minus = -1, one = 1 };
        static_assert(nkx::id_like<engine::stance>);
        static_assert(nkx::id_like<engine::unit_handle>);
        static_assert(!nkx::id_like<engine::world_pos>);

        const nkx::id attack = engine::stance::attack;
        CHECK(attack.given);
        CHECK(attack.value == 1);
        CHECK(nkx::id{small::one}.value == 1);
        CHECK(nkx::id{small::minus} == nkx::id{std::int8_t{-1}});

        const nkx::id unit = engine::unit_handle{42};
        CHECK(unit == nkx::id{42u});

        const nkx::tree_options node{.open = true, .id = engine::unit_handle{42}}; // an option field takes one too
        CHECK(node.id == unit);
    }

    // =========================================================================
    // Enumerations' choices
    // =========================================================================

    TEST_CASE("an enumeration that declares its choices is picked by nkx::combo directly") {
        static_assert(nkx::has_choices<engine::stance>);
        static_assert(!nkx::has_choices<engine::unlisted>);
        static_assert(!nkx::has_choices<int>);

        frames f;
        engine::stance s = engine::stance::attack;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 200.0f) {
                (void)nkx::combo(ctx, s);
            }
        });
        CHECK(f.drew("Attack"));
        CHECK_FALSE(f.drew("Hold"));
        CHECK(nkx::detail::choices_hook::index_of(nkx::detail::choices_hook::of<engine::stance>(),
                                                  engine::stance::retreat) == 2);
    }

    TEST_CASE("an enumeration's choices may be generated: a view returned by value") {
        static_assert(nkx::has_choices<engine::level>);
        frames f;
        engine::level l = engine::level::mid;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 200.0f) {
                (void)nkx::combo(ctx, l);
            }
        });
        CHECK(f.drew("Mid"));
        CHECK(nkx::detail::choices_hook::index_of(nkx::detail::choices_hook::of<engine::level>(), engine::level::high) ==
              2);
    }
}
