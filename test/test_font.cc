/**
 * @file test_font.cc
 * @brief Unit tests for nkx::set_font, nkx::font_height and nkx::font_scope
 */

#include <doctest/doctest.h>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

#include "widget_frames.hh"

#include <array>
#include <string>
#include <type_traits>

using test_support::frames;
using test_support::no_input;

namespace {
    /// A fake font: `char_width` pixels per byte, `height` tall
    nk_user_font make_font(float height, float char_width) {
        nk_user_font font{};
        font.height = height;
        font.userdata = nk_handle_ptr(nullptr);
        font.userdata.id = static_cast<int>(char_width);
        font.width = [](nk_handle h, float, const char*, int len) -> float {
            return static_cast<float>(len) * static_cast<float>(h.id);
        };
        return font;
    }

    [[nodiscard]] const test_support::drawn_text* find(const frames& f, const std::string& text) {
        for (const auto& t : f.texts) {
            if (t.text == text) {
                return &t;
            }
        }
        return nullptr;
    }
}

TEST_SUITE("nuklearpp_font") {

    TEST_CASE("set_font replaces the font; font_height reports it") {
        frames f;
        nk_user_font big = make_font(30.0f, 16.0f);
        const nkx::context_ref ctx(f.ctx);
        CHECK(nkx::font_height(ctx) == doctest::Approx(12.0f)); // the harness's font
        nkx::set_font(ctx, big);
        CHECK(nkx::font_height(ctx) == doctest::Approx(30.0f));
        f.run(no_input, [](nkx::context_ref c) { nkx_row(c, 1) { nkx::label(c, "big"); } });
        REQUIRE(find(f, "big") != nullptr);
        CHECK(find(f, "big")->font == &big);
    }

    TEST_CASE("font_scope draws its widgets with the font and restores the previous one") {
        frames f;
        nk_user_font heading = make_font(24.0f, 12.0f);
        const struct nk_user_font* normal = f.ctx.style.font;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nkx::label(ctx, "before"); }
            nkx_font_scope(ctx, heading) {
                CHECK(nkx::font_height(ctx) == doctest::Approx(24.0f));
                nkx_row(ctx, 30, 1) { nkx::label(ctx, "inside"); }
            }
            nkx_row(ctx, 30, 1) { nkx::label(ctx, "after"); }
        });
        CHECK(find(f, "before")->font == normal);
        CHECK(find(f, "inside")->font == &heading);
        CHECK(find(f, "after")->font == normal);
        CHECK(f.ctx.style.font == normal);
    }

    TEST_CASE("rows with an automatic height grow with the font") {
        frames f;
        nk_user_font tall = make_font(40.0f, 8.0f);
        float small_h = 0, tall_h = 0, after_h = 0;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 1) { small_h = nkx::next_widget_bounds(ctx).h; nkx::label(ctx, "a"); }
            nkx_font_scope(ctx, tall) {
                nkx_row(ctx, 1) { tall_h = nkx::next_widget_bounds(ctx).h; nkx::label(ctx, "b"); }
            }
            nkx_row(ctx, 1) { after_h = nkx::next_widget_bounds(ctx).h; nkx::label(ctx, "c"); }
        });
        // Nuklear sizes automatic rows from the font of the window's start; the scope resizes them for its font
        CHECK(tall_h > small_h + 20.0f);
        CHECK(after_h == doctest::Approx(small_h)); // and gives the minimum back
    }

    TEST_CASE("nested scopes restore in order, to the full depth, and on an early return") {
        frames f;
        std::array<nk_user_font, 8> fonts{};
        for (std::size_t i = 0; i < fonts.size(); ++i) {
            fonts[i] = make_font(10.0f + static_cast<float>(i), 8.0f);
        }
        const struct nk_user_font* original = f.ctx.style.font;
        const nkx::context_ref ctx(f.ctx);

        // Eight nested scopes (Nuklear's NK_FONT_STACK_SIZE), each sees its own font
        const auto nest = [&](auto&& self, std::size_t depth) -> void {
            if (depth == fonts.size()) {
                return;
            }
            nkx_font_scope(ctx, fonts[depth]) {
                CHECK(f.ctx.style.font == &fonts[depth]);
                self(self, depth + 1);
                CHECK(f.ctx.style.font == &fonts[depth]); // the inner scope gave it back
            }
        };
        nest(nest, 0);
        CHECK(f.ctx.style.font == original);

        // An early return leaves the scope too
        const auto early = [&]() -> int {
            nkx_font_scope(ctx, fonts[0]) {
                return 1;
            }
            return 0;
        };
        CHECK(early() == 1);
        CHECK(f.ctx.style.font == original);

        // The declared form
        {
            nkx::font_scope scope(ctx, fonts[3]);
            CHECK(nkx::font_height(ctx) == doctest::Approx(13.0f));
        }
        CHECK(f.ctx.style.font == original);
    }

    TEST_CASE("text_width measures as Nuklear does; no font or no text is 0 (§22.2)") {
        const nk_user_font font = make_font(12, 7);
        nk_user_font sized = font; // a width that depends on the height it is given
        sized.width = [](nk_handle, float h, const char*, int len) -> float { return static_cast<float>(len) * h; };
        CHECK(nkx::text_width(sized, "ab") == doctest::Approx(24));
        CHECK(nkx::text_width(font, "abc") == doctest::Approx(21));
        CHECK(nkx::text_width(&font, "abcd") == doctest::Approx(28));
        CHECK(nkx::text_width(font, "") == doctest::Approx(0));
        CHECK(nkx::text_width(static_cast<const nk_user_font*>(nullptr), "abc") == doctest::Approx(0));
        CHECK(nkx::text_width(font, std::string_view("abcdef", 2)) == doctest::Approx(14)); // its length, not to a 0
    }

    TEST_CASE("text_width in the current font (§25.10)") {
        nk_user_font font = make_font(12, 6);
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        CHECK(nkx::text_width(&ctx, "abcd") == doctest::Approx(24)); // a raw context converts (§25.4)
        nk_free(&ctx);
    }

    TEST_CASE("font_ref: a font by reference, a pointer that may be null, or anything converting to one (§26.2)") {
        struct backend_font {
            nk_user_font font;
            operator const nk_user_font&() const { return font; } // NOLINT: as the SDL backend's font
        };
        const nk_user_font font = make_font(12, 7);
        const backend_font backend{make_font(14, 8)};
        const nkx::font_ref by_ref = font, by_ptr = &font, none = nullptr, from_backend = backend;
        CHECK(by_ref.native() == &font);
        CHECK(by_ptr == &font);
        CHECK(none == nullptr);
        CHECK(from_backend->height == doctest::Approx(14));
        CHECK(nkx::text_width(from_backend, "ab") == doctest::Approx(16)); // reads as Nuklear's pointer
        const nkx::canvas_text_options options{.font = backend}; // no &backend.font
        static_assert(!std::is_constructible_v<nkx::font_ref, nk_user_font&&>);   // a temporary would be gone
        static_assert(!std::is_constructible_v<nkx::font_ref, backend_font&&>);
        CHECK(options.font.native() == &backend.font);
    }
}

TEST_SUITE("nuklearpp_font") {
    TEST_CASE("set_font and font_scope refuse a temporary font: Nuklear keeps a pointer (§28.6)") {
        static_assert(!std::is_invocable_v<decltype(nkx::set_font), nkx::context_ref, struct nk_user_font>);
        static_assert(std::is_invocable_v<decltype(nkx::set_font), nkx::context_ref, struct nk_user_font&>);
        static_assert(!std::is_constructible_v<nkx::font_scope, nkx::context_ref, struct nk_user_font>);
        static_assert(std::is_constructible_v<nkx::font_scope, nkx::context_ref, const struct nk_user_font&>);
        CHECK(nkx::text_width(nkx::font_ref{}, "abc") == 0); // (no font: nothing measured)
    }
}
