/**
 * @file test_menu.cc
 * @brief Unit tests for nkx::menubar, nkx::menu, nkx::menu_item and nkx::menu_close
 */

#include <doctest/doctest.h>
#include <nuklearpp/menu.hh>

#include "widget_frames.hh"

#include <string>

using test_support::frames;
using test_support::no_input;

namespace {
    // A full click at the center of `r`: press in one frame, release in the next
    template<typename Body>
    void click(frames& f, struct nk_rect r, Body&& body) {
        const int x = static_cast<int>(r.x + r.w / 2);
        const int y = static_cast<int>(r.y + r.h / 2);
        f.run([x, y](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([x, y](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
    }

    float text_x(const frames& f, const std::string& text) {
        for (const auto& t : f.texts) {
            if (t.text == text) {
                return t.x;
            }
        }
        FAIL("text not drawn: " << text);
        return 0.0f;
    }
}

TEST_SUITE("nuklearpp_menu") {

    TEST_CASE("a menubar keeps its rows above the content; a closed menu shows only its header") {
        frames f;
        bool content = false;
        float header_y = 0.0f;
        float after_y = 0.0f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_menubar(ctx) {
                nkx_row(ctx, 25, 1) {
                    header_y = nkx::next_widget_bounds(ctx).y;
                    nkx_menu(ctx, "File", {120, 200}) { content = true; }
                }
            }
            nkx_row(ctx, 25, 1) {
                after_y = nkx::next_widget_bounds(ctx).y;
                nkx::label(ctx, "body");
            }
        });
        CHECK(f.drew("File"));
        CHECK_FALSE(content);
        CHECK(after_y > header_y);
    }

    TEST_CASE("clicking the header opens the menu; clicking an item fires it and closes the menu") {
        frames f;
        struct nk_rect header{};
        struct nk_rect item{};
        bool open = false;
        bool fired = false; // on whichever frame of a click the item fires (press or release, per the build)
        auto body = [&](nkx::context_ref ctx) {
            open = false;
            nkx_menubar(ctx) {
                nkx_row(ctx, 25, 1) {
                    header = nkx::next_widget_bounds(ctx);
                    nkx_menu(ctx, "File", {120, 200}) {
                        open = true;
                        nkx_row(ctx, 25, 1) {
                            item = nkx::next_widget_bounds(ctx);
                            fired = fired || nkx::menu_item(ctx, "Open ", 1).clicked;
                        }
                    }
                }
            }
        };
        f.run(no_input, body);
        click(f, header, body);
        f.run(no_input, body);
        CHECK(open);
        CHECK(f.drew("Open 1"));

        fired = false;
        click(f, item, body);
        CHECK(fired);
        f.run(no_input, body);
        CHECK_FALSE(open);
    }

    TEST_CASE("menu_close closes the menu from inside") {
        frames f;
        struct nk_rect header{};
        bool open = false;
        bool close_now = false;
        auto body = [&](nkx::context_ref ctx) {
            open = false;
            nkx_row(ctx, 25, 1, 100.0f) { // a menu works outside a menubar too
                header = nkx::next_widget_bounds(ctx);
                nkx_menu(ctx, "Tools", {120, 200}) {
                    open = true;
                    nkx_row(ctx, 25, 1) { nkx::label(ctx, "inside"); }
                    if (close_now) {
                        nkx::menu_close(ctx);
                    }
                }
            }
        };
        f.run(no_input, body);
        click(f, header, body);
        f.run(no_input, body);
        REQUIRE(open);

        close_now = true;
        f.run(no_input, body);
        close_now = false;
        f.run(no_input, body);
        CHECK_FALSE(open);
    }

    TEST_CASE("symbol headers: the symbol's side follows the argument order; menu_id shows no text") {
        // Nuklear draws the plus symbol as a "+" glyph, so its position shows in the text commands
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, nkx::symbol::plus, "Left", {120, 200}) {} }
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, "Right", nkx::symbol::minus, {120, 200}) {} }
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, nkx::menu_id{"tools"}, nkx::symbol::x, {120, 200}) {} }
        });
        CHECK(text_x(f, "+") < text_x(f, "Left"));
        CHECK(text_x(f, "-") > text_x(f, "Right"));
        CHECK_FALSE(f.drew("tools"));
    }

    TEST_CASE("menu items with symbols and alignment") {
        frames f;
        struct nk_rect header{};
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 100.0f) {
                header = nkx::next_widget_bounds(ctx);
                nkx_menu(ctx, {.align = nkx::align::center}, "Menu", {150, 200}) {
                    nkx_grid(ctx, 25, 1) {
                        (void)nkx::menu_item(ctx, nkx::symbol::plus, "New");
                        (void)nkx::menu_item(ctx, "Quit", nkx::symbol::minus);
                        (void)nkx::menu_item(ctx, {.align = nkx::align::right}, "About");
                    }
                }
            }
        };
        f.run(no_input, body);
        click(f, header, body);
        f.run(no_input, body);
        CHECK(text_x(f, "+") < text_x(f, "New"));
        CHECK(text_x(f, "-") > text_x(f, "Quit"));
        CHECK(f.drew("About"));
    }
}
