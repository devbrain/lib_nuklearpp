/**
 * @file test_wm.cc
 * @brief The window manager's geometry, checked against a Windows 3.1 screenshot (Program Manager at 64,48,
 * 512x336, BorderWidth=3)
 */

#include "wm/scrollbar.hh"
#include "wm/window.hh"

#include <doctest/doctest.h>
#include <nuklearpp/ui/menu.hh>

#include <array>
#include <string_view>

using namespace win311::wm;

namespace {
    const metrics m = metrics::from(3);
    const frame_style progman{.sizable = true, .minimize_box = true, .maximize_box = true, .menu_bar = true};
    const irect outer{64, 48, 512, 336};

    struct nk_vec2 at(int x, int y) { return nkx::point(x, y); }

    /// The system font's widths of the longest texts of a minimized window's system menu (others: narrower)
    nk_user_font vga_font() {
        nk_user_font f{};
        f.height = 16;
        f.width = [](nk_handle, float, const char* text, int len) -> float {
            const std::string_view t(text, static_cast<std::size_t>(len));
            return t == "Switch To..." ? 74.0f : t == "Ctrl+Esc" ? 54.0f : t == "Alt+F4" ? 40.0f : 50.0f;
        };
        return f;
    }
}

TEST_SUITE("win311 wm") {
    TEST_CASE("a framed window's layout: frame, caption, buttons, menu bar, client") {
        CHECK(m.frame == 4);
        CHECK(m.corner() == 22);
        const frame_layout l = layout_frame(outer, progman, m);
        CHECK(l.caption == irect{68, 52, 504, 18});
        CHECK(l.sysmenu == irect{68, 52, 18, 18});
        CHECK(l.title == irect{87, 52, 447, 18});      // after the system menu box's line, up to the buttons
        CHECK(l.minimize == irect{534, 52, 19, 18});
        CHECK(l.maximize == irect{553, 52, 19, 18});
        CHECK(l.menu_bar == irect{68, 71, 504, 18});
        CHECK(l.client == irect{68, 90, 504, 290});
        CHECK(outer_for_client(l.client, progman, m) == outer);

        const frame_style child{.sizable = true, .minimize_box = true, .maximize_box = true, .mdi_child = true};
        const frame_layout c = layout_frame({68, 90, 416, 202}, child, m);
        CHECK(c.menu_bar.empty());
        CHECK(c.client == irect{72, 113, 408, 175});
        CHECK(outer_for_client(c.client, child, m) == irect{68, 90, 416, 202});
    }

    TEST_CASE("hit testing: corner zones reach the system menu box; the caption's line belongs to it") {
        const frame_layout l = layout_frame(outer, progman, m);
        CHECK(hit_test(l, progman, m, at(63, 48)) == part::none);
        CHECK(hit_test(l, progman, m, at(64, 48)) == part::top_left);
        CHECK(hit_test(l, progman, m, at(65, 69)) == part::top_left);  // left border, within 22 of the top
        CHECK(hit_test(l, progman, m, at(65, 70)) == part::left);
        CHECK(hit_test(l, progman, m, at(85, 49)) == part::top_left);  // top border, within 22 of the left
        CHECK(hit_test(l, progman, m, at(86, 49)) == part::top);
        CHECK(hit_test(l, progman, m, at(575, 383)) == part::bottom_right);
        CHECK(hit_test(l, progman, m, at(573, 200)) == part::right);
        CHECK(hit_test(l, progman, m, at(300, 382)) == part::bottom);
        CHECK(hit_test(l, progman, m, at(70, 60)) == part::sysmenu);
        CHECK(hit_test(l, progman, m, at(200, 60)) == part::caption);
        CHECK(hit_test(l, progman, m, at(200, 70)) == part::caption);
        CHECK(hit_test(l, progman, m, at(540, 60)) == part::minimize);
        CHECK(hit_test(l, progman, m, at(560, 60)) == part::maximize);
        CHECK(hit_test(l, progman, m, at(200, 80)) == part::menu_bar);
        CHECK(hit_test(l, progman, m, at(200, 89)) == part::menu_bar);
        CHECK(hit_test(l, progman, m, at(200, 90)) == part::client);

        const frame_style dialog{.sizable = false, .minimize_box = false, .maximize_box = false};
        const frame_layout d = layout_frame(outer, dialog, m);
        CHECK(hit_test(d, dialog, m, at(65, 200)) == part::frame);
        CHECK(d.minimize.empty());
        CHECK(d.title.right() == d.caption.right()); // no buttons: the title reaches the right edge
    }

    TEST_CASE("drags: moving follows the mouse; sizing keeps the minimum and the opposite edges") {
        drag d;
        d.start = outer;
        d.press = at(300, 60);
        d.what = drag::kind::move;
        CHECK(dragged_rect(d, at(310, 50), 100, 50) == irect{74, 38, 512, 336});

        d.what = drag::kind::size;
        d.grip = part::left;
        CHECK(dragged_rect(d, at(320, 60), 100, 50) == irect{84, 48, 492, 336});
        CHECK(dragged_rect(d, at(900, 60), 100, 50) == irect{476, 48, 100, 336}); // the right edge stays
        d.grip = part::bottom_right;
        CHECK(dragged_rect(d, at(290, 40), 100, 50) == irect{64, 48, 502, 316});
        CHECK(dragged_rect(d, at(-500, -500), 100, 50) == irect{64, 48, 100, 50});
        d.grip = part::top;
        CHECK(dragged_rect(d, at(300, 80), 100, 50) == irect{64, 68, 512, 316});
    }

    TEST_CASE("scroll bar thumb: it overlaps the arrows' black edges at both ends; a drag to the end scrolls there") {
        // As in a Windows 3.1 screenshot: a 106-pixel vertical bar, its thumb at rows 16-32 at the top
        nkx::ui::scrollbar_state bar(nkx::ui::scroll_axis::vertical);
        const struct nk_rect r = nk_rect(0, 0, scrollbar_look::thickness, 106);
        bar.set_range(0, 10, 3, 1);
        CHECK(bar.view(r, scroll_metrics).thumb.y == 16);
        bar.set_position(10);
        CHECK(bar.view(r, scroll_metrics).thumb.y == 73); // rows 73-89: the down arrow starts at 89

        bar.set_position(0);
        CHECK_FALSE(bar.update(r, scroll_metrics, at(8, 20), true, true, scroll_options)); // grab the thumb
        CHECK_FALSE(bar.update(r, scroll_metrics, at(8, 200), false, true, scroll_options));
        CHECK(bar.update(r, scroll_metrics, at(8, 200), false, false, scroll_options));
        CHECK(bar.position() == 10);
    }

    TEST_CASE("the toolkit's popup layout with Windows 3.1's metrics: a minimized Notepad's system menu at VGA") {
        using nkx::ui::menu_item_kind;
        const nk_user_font font = vga_font();
        // What look::menu_look gives for VGA: check mark 14, average character 8, menu bar 18
        const nkx::ui::menu_metrics m{.font = &font, .border = 1, .item_height = 18, .separator_height = 7,
                                      .label_left = 15, .shortcut_gap = 8, .right_margin = 14, .title_padding = 8,
                                      .submenu_overlap = 0};
        const std::array<nkx::ui::popup_item_desc, 9> items{{
            {"&Restore", "", menu_item_kind::command}, {"&Move", "", menu_item_kind::command},
            {"&Size", "", menu_item_kind::command}, {"Mi&nimize", "", menu_item_kind::command},
            {"Ma&ximize", "", menu_item_kind::command}, {"", "", menu_item_kind::separator},
            {"&Close", "Alt+F4", menu_item_kind::command}, {"", "", menu_item_kind::separator},
            {"S&witch To...", "Ctrl+Esc", menu_item_kind::command},
        }};
        const nkx::ui::popup_geometry g = nkx::ui::lay_out_popup(items, m, nk_vec2(97, 266));
        const auto same = [](struct nk_rect r, irect e) {
            return r.x == static_cast<float>(e.x) && r.y == static_cast<float>(e.y) && r.w == static_cast<float>(e.w) &&
                   r.h == static_cast<float>(e.h);
        };
        CHECK(same(g.bounds, {97, 266, 167, 142}));
        CHECK(same(g.items[0], {98, 267, 165, 18}));
        CHECK(same(g.items[5], {98, 357, 165, 7})); // the separator: its line at 360
        CHECK(same(g.items[6], {98, 364, 165, 18}));
        CHECK(g.label_x == 113.0f);
        CHECK(g.shortcut_x == 195.0f);
    }
}
