/**
 * @file test_wm.cc
 * @brief The window manager's geometry, checked against a Windows 3.1 screenshot (Program Manager at 64,48,
 * 512x336, BorderWidth=3)
 */

#include "wm/menu.hh"
#include "wm/scrollbar.hh"
#include "wm/window.hh"

#include <doctest/doctest.h>

using namespace win311::wm;

namespace {
    const metrics m = metrics::from(3);
    const frame_style progman{.sizable = true, .minimize_box = true, .maximize_box = true, .menu_bar = true};
    const irect outer{64, 48, 512, 336};

    struct nk_vec2 at(int x, int y) { return nk_vec2(static_cast<float>(x), static_cast<float>(y)); }

    win311::res::menu_item item(std::string text, std::uint16_t id, bool grayed = false) {
        win311::res::menu_item i;
        i.text = std::move(text);
        i.id = id;
        i.grayed = grayed;
        return i;
    }

    win311::res::menu_item separator() {
        win311::res::menu_item i;
        i.separator = true;
        return i;
    }

    /// USER.EXE's system menu for a minimized window, and the system font's widths of its longest texts
    std::vector<win311::res::menu_item> system_menu() {
        return {item("&Restore", 1), item("&Move", 2), item("&Size", 3, true), item("Mi&nimize", 4, true),
                item("Ma&ximize", 5), separator(), item("&Close\tAlt+F4", 6), separator(),
                item("S&witch To...\tCtrl+Esc", 7)};
    }

    const menu_metrics vga_menu{.text_width = [](std::string_view s) {
                                    return s == "S&witch To..." ? 74 : s == "Ctrl+Esc" ? 54 : s == "Alt+F4" ? 40 : 50;
                                },
                                .average_char = 8, .check = 14, .item_height = 18, .separator_height = 7};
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
        scrollbar bar(scrollbar::orientation::vertical);
        const irect r{0, 0, scrollbar::thickness, 106};
        bar.set_range(0, 10, 3, 1);
        CHECK(bar.thumb_offset(r) == 16);
        bar.set_position(10);
        CHECK(bar.thumb_offset(r) == 73); // rows 73-89: the down arrow starts at 89

        bar.set_position(0);
        CHECK_FALSE(bar.update(r, at(8, 20), true, true)); // grab the thumb
        CHECK_FALSE(bar.update(r, at(8, 200), false, true));
        CHECK(bar.update(r, at(8, 200), false, false));
        CHECK(bar.position() == 10);
    }

    TEST_CASE("a popup's layout: as Windows 3.1's system menu of a minimized Notepad at VGA") {
        const popup_layout l = layout_popup(system_menu(), vga_menu, 97, 266);
        CHECK(l.outer == irect{97, 266, 167, 142});
        CHECK(l.items[0] == irect{98, 267, 165, 18});
        CHECK(l.items[5] == irect{98, 357, 165, 7}); // the separator: its line at 360
        CHECK(l.items[6] == irect{98, 364, 165, 18});
        CHECK(l.label_x == 113);
        CHECK(l.shortcut_x == 195);
        // Kept on the screen: moved left, and above when it doesn't fit below
        CHECK(place_popup({167, 142}, {600, 100}, 80, {640, 480}).x == 473);
        CHECK(place_popup({167, 142}, {10, 400}, 380, {640, 480}).y == 238);
    }

    TEST_CASE("menu tracking: press, drag along the titles, release on an item; clicks keep it open") {
        std::vector<menu_title> titles(2);
        titles[0] = {.hot = {0, 0, 40, 18}, .items = system_menu(), .below = {0, 19}, .above_y = 0, .owner = 7,
                     .system = false};
        titles[1] = {.hot = {40, 0, 40, 18}, .items = system_menu(), .below = {40, 19}, .above_y = 0, .owner = 8,
                     .system = false};
        const ipoint screen{640, 480};
        menu_tracker t;
        t.open(0);
        (void)t.update(titles, vga_menu, screen, at(10, 5), false, true);
        CHECK(t.layout().outer.x == 0);
        (void)t.update(titles, vga_menu, screen, at(50, 5), false, true); // dragged onto the next title
        CHECK(t.open_title() == 1);
        CHECK(t.layout().outer.x == 40);
        (void)t.update(titles, vga_menu, screen, at(60, 20 + 18 + 5), false, true); // over Move
        CHECK(t.highlighted() == 1);
        auto r = t.update(titles, vga_menu, screen, at(60, 20 + 18 + 5), false, false);
        CHECK(r.command == 2);
        CHECK(r.owner == 8);
        CHECK_FALSE(t.active());

        // Released on its title: it stays open; a click elsewhere closes it, choosing nothing
        t.open(0);
        r = t.update(titles, vga_menu, screen, at(10, 5), false, false);
        CHECK(t.active());
        r = t.update(titles, vga_menu, screen, at(300, 300), true, true);
        CHECK_FALSE(t.active());
        CHECK(r.command == 0);

        // A grayed item highlights but isn't chosen; a click on the open title closes it
        t.open(0);
        (void)t.update(titles, vga_menu, screen, at(10, 20 + 2 * 18 + 5), false, true); // over Size
        CHECK(t.highlighted() == 2);
        r = t.update(titles, vga_menu, screen, at(10, 20 + 2 * 18 + 5), false, false);
        CHECK(r.command == 0);
        CHECK_FALSE(t.active());
        t.open(0, false);
        (void)t.update(titles, vga_menu, screen, at(10, 5), true, true);
        CHECK_FALSE(t.active());
    }
}
