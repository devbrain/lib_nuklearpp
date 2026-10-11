/**
 * @file test_menu.cc
 * @brief Unit tests for nkx::menubar, nkx::menu, nkx::menu_item and nkx::close_menu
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
                    nkx_menu(ctx, {120, 200}, "File") { content = true; }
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
                    nkx_menu(ctx, {120, 200}, "File") {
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

    TEST_CASE("menu_options::id keeps a menu one while its title changes; a zero size is the header's width and no "
              "height limit (§32.2, §32.4)") {
        frames f;
        struct nk_rect header{};
        int count = 3;
        bool open = false, other_open = false;
        float popup_w = 0, popup_bottom = 0, window_bottom = 0;
        auto body = [&](nkx::context_ref ctx) {
            open = other_open = false;
            window_bottom = ctx.native()->current->bounds.y + ctx.native()->current->bounds.h;
            nkx_menubar(ctx) {
                nkx_row(ctx, 25, 2) {
                    header = nkx::next_widget_bounds(ctx);
                    nkx_menu(ctx, {.id = "recent"}, {0, 0}, "Recent (" + std::to_string(count) + ")") {
                        open = true;
                        popup_w = ctx.native()->current->bounds.w;
                        popup_bottom = ctx.native()->current->bounds.y + ctx.native()->current->bounds.h;
                        nkx_row(ctx, 25, 1) { nkx::label(ctx, "item"); }
                    }
                    // A menu titled as the other's title was: another menu
                    nkx_menu(ctx, {120, 200}, "Recent (3)") { other_open = true; }
                }
            }
        };
        f.run(no_input, body);
        click(f, header, body);
        f.run(no_input, body);
        REQUIRE(open);
        CHECK_FALSE(other_open);
        CHECK(popup_w == doctest::Approx(header.w));
        CHECK(popup_bottom <= window_bottom + 1); // (a zero height: down to the window's bottom, not unlimited)
        ++count; // the title changes: still open
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(open);
        CHECK(f.drew("Recent (4)"));
        CHECK_FALSE(other_open);
        // The other one, titled as the first is now, opens as itself; the first stays shut
        --count;
        click(f, header, body); // (closes the first)
        f.run(no_input, body);
        REQUIRE_FALSE(open);
        click(f, nk_rect(header.x + header.w + 4, header.y, header.w, header.h), body);
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(other_open);
        CHECK_FALSE(open);
    }

    TEST_CASE("close_menu closes the menu from inside") {
        frames f;
        struct nk_rect header{};
        bool open = false;
        bool close_now = false;
        auto body = [&](nkx::context_ref ctx) {
            open = false;
            nkx_row(ctx, 25, 1, 100.0f) { // a menu works outside a menubar too
                header = nkx::next_widget_bounds(ctx);
                nkx_menu(ctx, {120, 200}, "Tools") {
                    open = true;
                    nkx_row(ctx, 25, 1) { nkx::label(ctx, "inside"); }
                    if (close_now) {
                        nkx::close_menu(ctx);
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

    TEST_CASE("symbol headers: the symbol's side follows the argument order; an nkx::id shows no text") {
        // Nuklear draws the plus symbol as a "+" glyph, so its position shows in the text commands
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, {120, 200}, nkx::symbol::plus, "Left") {} }
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, {120, 200}, "Right", nkx::symbol::minus) {} }
            nkx_row(ctx, 25, 1) { nkx_menu(ctx, {120, 200}, nkx::id{"tools"}, nkx::symbol::x) {} }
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
                nkx_menu(ctx, {.align = nkx::align::center}, {150, 200}, "Menu") {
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
