/**
 * @file test_wm.cc
 * @brief The window manager's geometry, checked against a Windows 3.1 screenshot (Program Manager at 64,48,
 * 512x336, BorderWidth=3)
 */

#include "wm/scrollbar.hh"
#include "wm/window.hh"
#include "wm/window_look.hh"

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

    TEST_CASE("hit testing (the toolkit's, on Windows 3.1's frame): corner zones reach the system menu box; the "
              "caption's line belongs to it") {
        using nkx::ui::frame_part;
        nkx::ui::frame_view v{};
        v.bounds = nkx::rect(outer.x, outer.y, outer.w, outer.h);
        v.buttons = nkx::ui::caption_buttons::minimize | nkx::ui::caption_buttons::maximize;
        v.system_box = true;
        v.sizable = true;
        const nkx::ui::frame_layout l = window_look::frame_layout_of(v, m);
        const auto hit = [&](int x, int y) { return nkx::ui::hit_test(v, l, at(x, y)); };
        CHECK(hit(63, 48) == frame_part::none);
        CHECK(hit(64, 48) == frame_part::top_left);
        CHECK(hit(65, 69) == frame_part::top_left);  // left border, within 22 of the top
        CHECK(hit(65, 70) == frame_part::left);
        CHECK(hit(85, 49) == frame_part::top_left);  // top border, within 22 of the left
        CHECK(hit(86, 49) == frame_part::top);
        CHECK(hit(575, 383) == frame_part::bottom_right);
        CHECK(hit(573, 200) == frame_part::right);
        CHECK(hit(300, 382) == frame_part::bottom);
        CHECK(hit(70, 60) == frame_part::system_box);
        CHECK(hit(200, 60) == frame_part::caption);
        CHECK(hit(200, 70) == frame_part::caption); // the caption's line
        CHECK(hit(540, 60) == frame_part::minimize);
        CHECK(hit(560, 60) == frame_part::maximize);
        CHECK(hit(200, 71) == frame_part::client);  // (a menu bar row is the client's: §30.1)

        nkx::ui::frame_view fixed = v;
        fixed.buttons = nkx::ui::caption_buttons::none;
        fixed.sizable = false;
        const nkx::ui::frame_layout d = window_look::frame_layout_of(fixed, m);
        CHECK(nkx::ui::hit_test(fixed, d, at(64, 200)) == frame_part::frame);
        CHECK(d.minimize.w == 0);
        CHECK(d.title.x + d.title.w == d.caption.x + d.caption.w); // no buttons: the title reaches the right edge
    }

    TEST_CASE("scroll bar thumb: it overlaps the arrows' black edges at both ends; a drag to the end scrolls there") {
        // As in a Windows 3.1 screenshot: a 106-pixel vertical bar, its thumb at rows 16-32 at the top
        nkx::ui::scrollbar_state bar(nkx::ui::scroll_axis::vertical);
        const struct nk_rect r = nkx::rect(0, 0, scrollbar_look::thickness, 106);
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
        const nkx::ui::popup_geometry g = nkx::ui::lay_out_popup(items, m, nkx::point(97, 266));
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
