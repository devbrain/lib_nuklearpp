/**
 * @file test_ui_icon_view.cc
 * @brief Unit tests for the toolkit's icon views: grid and positioned layouts, titles, scroll bars, the mouse (select,
 * activate, click, drag), the keyboard, and the widget's painter; a disabled view lets a held press go
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <optional>
#include <string>
#include <vector>

#include "ui_frames.hh"
#include "widget_frames.hh"

using namespace ui_test;
using nkx::ui::icon_arrangement;
using nkx::ui::icon_item;
using nkx::ui::icon_view_options;
using nkx::ui::icon_view_state;

namespace {
    const nk_user_font font = test_support::make_font(); // 8 pixels a byte, 12 high
    constexpr nkx::ui::scrollbar_metrics bars{.thickness = 16, .thumb_length = 0, .min_thumb = 8, .overlap = 0};

    /// Items with the titles given; an icon_item views its title, so each must outlive the items (a literal does)
    std::vector<icon_item> items_titled(const std::vector<std::string_view>& titles) {
        std::vector<icon_item> out;
        for (const std::string_view t : titles) {
            out.push_back({.title = t});
        }
        return out;
    }

    void lay_out(icon_view_state& s, const std::vector<icon_item>& items, struct nk_rect client,
                 const icon_view_options& o) {
        s.lay_out(nkx::ui::default_widget_painter(), {}, &font, items, client, o, bars);
    }
}

TEST_SUITE("ui::icon_view") {
    TEST_CASE("a grid by rows: cells across the view, icons centered in them, titles under them") {
        icon_view_state s;
        const std::vector<std::string_view> titles{"A", "Bb", "C", "D", "E"};
        const auto items = items_titled(titles);
        lay_out(s, items, nk_rect(10, 20, 170, 400), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        // Two columns of 80 in 170
        CHECK(s.icon_rect(0).x == doctest::Approx(10 + 24));   // (80 - 32) / 2
        CHECK(s.icon_rect(0).y == doctest::Approx(20 + 2));
        CHECK(s.icon_rect(1).x == doctest::Approx(10 + 80 + 24));
        CHECK(s.icon_rect(2).y == doctest::Approx(20 + 70 + 2));
        // "Bb": 16 wide, 3 of padding each side, centered on the icon's middle, 4 under it, a line high
        const struct nk_rect t = s.title_rect(1);
        CHECK(t.w == doctest::Approx(22));
        CHECK(t.x == doctest::Approx(10 + 80 + 24 + 16 - 11));
        CHECK(t.y == doctest::Approx(20 + 2 + 32 + 4));
        CHECK(t.h == doctest::Approx(12));
        CHECK_FALSE(s.vertical().enabled()); // 3 rows of 70 fit in 400
    }

    TEST_CASE("a grid by columns fills down first; a long title wraps to the cell") {
        icon_view_state s;
        const std::vector<std::string_view> titles{"one", "two words here", "three"};
        const auto items = items_titled(titles);
        lay_out(s, items, nk_rect(0, 0, 400, 150), {.arrangement = icon_arrangement::columns, .cell = {80, 70}});
        CHECK(s.icon_rect(1).x == doctest::Approx(24));      // 2 rows of 70 in 150
        CHECK(s.icon_rect(1).y == doctest::Approx(70 + 2));
        CHECK(s.icon_rect(2).x == doctest::Approx(80 + 24));
        // "two words here" in 76 pixels (8 a byte): "two words" (72) / "here"
        CHECK(s.title_rect(1).h == doctest::Approx(2 * 12));
    }

    TEST_CASE("positioned items: their own places; the content's extent brings both scroll bars, overlapping") {
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"far", "near"});
        items[0].position = nk_vec2(300, 200);
        items[1].position = nk_vec2(-20, 0);
        lay_out(s, items, nk_rect(100, 100, 200, 150),
                {.arrangement = icon_arrangement::positioned, .cell = {75, 75}, .icon_offset = {2, 2},
                 .title_gap = 1, .title_center = 16, .bar_overlap = 1});
        CHECK(s.vertical().enabled());
        CHECK(s.horizontal().enabled());
        // Each bar narrows the view by its thickness less the overlap
        CHECK(s.view().w == doctest::Approx(200 - 15));
        CHECK(s.view().h == doctest::Approx(150 - 15));
        // The content starts left of the origin: the horizontal bar reaches back there, to the title's left edge
        // ("near": 32 and 3 a side, centered on the icon's middle, -20 + 2 + 16)
        CHECK(s.horizontal().position() == 0);
        s.horizontal().scroll_lines(-100);
        CHECK(s.horizontal().position() == -2 - 19);
        CHECK(s.on_scrollbar(nk_vec2(100 + 200 - 2, 150)));  // the vertical bar, at the right
        CHECK_FALSE(s.on_scrollbar(nk_vec2(150, 150)));
    }

    TEST_CASE("the mouse: a press selects, a release unmoved is a click, a double click activates, bare clears") {
        icon_view_state s;
        const auto items = items_titled({"A", "B"});
        lay_out(s, items, nk_rect(0, 0, 200, 100), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        const struct nk_rect b = s.icon_rect(1);
        const struct nk_vec2 on_b = nk_vec2(b.x + 5, b.y + 5);
        s.update(on_b, true, false, true);
        nkx::ui::icon_view_events ev = s;
        CHECK(ev.pressed == 1);
        CHECK(s.selected == 1);
        CHECK(s.captured());
        s.update(on_b, false, false, false);
        ev = s;
        CHECK(ev.clicked == 1);
        CHECK_FALSE(s.captured());
        // On its title too
        const struct nk_rect t = s.title_rect(0);
        s.update(nk_vec2(t.x + 1, t.y + 1), false, true, false);
        ev = s;
        CHECK(ev.activated == 0);
        CHECK(s.selected == 0);
        // The bare view
        s.update(nk_vec2(190, 90), true, false, true);
        ev = s;
        CHECK(ev.bare);
        CHECK(s.selected == -1);
    }

    TEST_CASE("a movable item drags: drawn at the mouse, its move reported on release") {
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"A"});
        items[0].position = nk_vec2(10, 10);
        lay_out(s, items, nk_rect(0, 0, 300, 300),
                {.arrangement = icon_arrangement::positioned, .icon_offset = {0, 0}, .movable = true, .scrollbars = false});
        s.update(nk_vec2(20, 20), true, false, true);
        s.update(nk_vec2(60, 45), false, false, true);
        nkx::ui::icon_view_events ev = s;
        CHECK_FALSE(ev.moved.has_value());
        s.update(nk_vec2(60, 45), false, false, false);
        ev = s;
        REQUIRE(ev.moved.has_value());
        CHECK(ev.moved->first == 0);
        CHECK(ev.moved->second.x == doctest::Approx(40));
        CHECK(ev.moved->second.y == doctest::Approx(25));
        CHECK_FALSE(ev.clicked.has_value()); // a drag isn't a click
    }

    TEST_CASE("the keyboard: arrows along the grid, Home and End; the selection scrolls into view") {
        icon_view_state s;
        const auto items = items_titled({"1", "2", "3", "4", "5", "6", "7", "8"});
        lay_out(s, items, nk_rect(0, 0, 176, 150), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        CHECK(s.step(1, 0));          // nothing selected: the first
        CHECK(s.selected == 0);
        CHECK(s.step(1, 0));
        CHECK(s.selected == 1);
        CHECK(s.step(0, 1));          // two columns: down is 2 on
        CHECK(s.selected == 3);
        CHECK(s.step_to(7));
        CHECK(s.selected == 7);
        CHECK(s.vertical().position() > 0); // scrolled to the last row
        CHECK_FALSE(s.step(0, 1));    // nothing below
        CHECK(s.step_to(0));
        CHECK(s.icon_rect(0).y >= s.view().y); // back in view
    }

    TEST_CASE("a grid's arrows stop at its edges; a selection past the items is dropped") {
        icon_view_state s;
        auto items = items_titled({"1", "2", "3", "4"});
        lay_out(s, items, nk_rect(0, 0, 176, 400), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        CHECK(s.step_to(1));           // the first row's right end
        CHECK_FALSE(s.step(1, 0));     // not on to the next row
        CHECK(s.selected == 1);
        CHECK(s.step_to(2));
        CHECK_FALSE(s.step(-1, 0));    // nor back to the previous one
        CHECK(s.selected == 2);
        s.selected = 3;
        items.resize(2);
        lay_out(s, items, nk_rect(0, 0, 176, 400), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        CHECK(s.selected == -1);
    }

    TEST_CASE("a held press: dropped when its item goes; a new press ends it first (a double click isn't lost)") {
        icon_view_state s;
        auto items = items_titled({"A", "B"});
        const icon_view_options o{.arrangement = icon_arrangement::rows, .cell = {80, 70}};
        lay_out(s, items, nk_rect(0, 0, 200, 100), o);
        const struct nk_rect b = s.icon_rect(1);
        s.update(nk_vec2(b.x + 5, b.y + 5), true, false, true);
        REQUIRE(s.captured());
        items.resize(1);
        lay_out(s, items, nk_rect(0, 0, 200, 100), o);
        CHECK_FALSE(s.captured());
        s.update(nk_vec2(b.x + 5, b.y + 5), false, false, false);
        nkx::ui::icon_view_events ev = s;
        CHECK_FALSE(ev.clicked.has_value());

        // The release missed: the next press (a double click) is still seen
        const struct nk_rect a = s.icon_rect(0);
        const struct nk_vec2 on_a = nk_vec2(a.x + 5, a.y + 5);
        s.update(on_a, true, false, true);
        s.update(on_a, false, true, true);
        ev = s;
        CHECK(ev.clicked == 0);
        CHECK(ev.activated == 0);
    }

    TEST_CASE("a dragged item let go is drawn where it was dropped until laid out again") {
        class recorder final : public nkx::ui::widget_painter {
            public:
                mutable std::vector<struct nk_rect> icons;
                void icon_item(const nkx::canvas&, const nkx::ui::icon_item_view& v,
                               const nkx::ui::resolved_theme&) const override {
                    icons.push_back(v.icon);
                }
        };
        menu_frames f;
        recorder painter;
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"A"});
        items[0].position = nk_vec2(10, 10);
        const icon_view_options o{.arrangement = icon_arrangement::positioned, .icon_offset = {0, 0},
                                  .movable = true, .scrollbars = false};
        s.lay_out(painter, {}, &font, items, nk_rect(0, 0, 300, 300), o, bars);
        s.update(nk_vec2(20, 20), true, false, true);
        s.update(nk_vec2(60, 45), false, false, true);
        s.update(nk_vec2(60, 45), false, false, false);
        nkx::ui::icon_view_events ev = s;
        REQUIRE(ev.moved.has_value());
        const auto paint = [&] {
            painter.icons.clear();
            f.run(move(0, 0), [&](nkx::ui::context& ui) {
                nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                    s.paint(painter, nkx::ui::default_scrollbar_painter(), {}, nkx::canvas(ui.ref()), {.active = true, .focused = false});
                }
            });
            REQUIRE(painter.icons.size() == 1);
            return painter.icons[0];
        };
        CHECK(paint().x == doctest::Approx(50)); // dropped, not yet moved by the caller
        items[0].position = nk_vec2(50, 35);
        s.lay_out(painter, {}, &font, items, nk_rect(0, 0, 300, 300), o, bars);
        CHECK(paint().x == doctest::Approx(50)); // moved, the drop's offset gone
        CHECK(paint().y == doctest::Approx(35));
    }

    TEST_CASE("the widget: its painter draws each item, the selection in the active window") {
        class recorder final : public nkx::ui::widget_painter {
            public:
                mutable std::vector<nkx::ui::icon_item_view> items;
                void icon_item(const nkx::canvas&, const nkx::ui::icon_item_view& v,
                               const nkx::ui::resolved_theme&) const override {
                    items.push_back(v);
                }
        };
        menu_frames f;
        recorder painter;
        f.ui->set_widget_painter(&painter);
        icon_view_state s;
        const struct nk_image a = nk_image_id(5), sel = nk_image_id(6);
        std::vector<icon_item> items{{.title = "A", .icon = a, .selected_icon = sel}, {.title = "B", .icon = a}};
        nkx::ui::icon_view_events got;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx::ui::icon_view(ui, "icons", s, items, nk_rect(0, 0, 300, 200), {.cell = {80, 70}});
                got = s;
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(painter.items.size() == 2);
        CHECK(painter.items[0].image->handle.id == 5);
        painter.items.clear();
        f.run(press(30, 10), body);  // A's icon
        f.run(release(30, 10), body);
        CHECK(s.selected == 0);
        painter.items.clear();
        f.run(move(30, 10), body);
        REQUIRE(painter.items.size() == 2);
        CHECK(painter.items[0].selected);
        CHECK(painter.items[0].image->handle.id == 6); // the selected picture, in the active window
        CHECK(painter.items[0].active);
        CHECK(painter.items[0].focused); // the press gave it the keyboard
        f.ui->set_widget_painter(nullptr);
    }

    TEST_CASE("the widget in a group is active with its window") {
        class recorder final : public nkx::ui::widget_painter {
            public:
                mutable std::vector<nkx::ui::icon_item_view> items;
                void icon_item(const nkx::canvas&, const nkx::ui::icon_item_view& v,
                               const nkx::ui::resolved_theme&) const override {
                    items.push_back(v);
                }
        };
        menu_frames f;
        recorder painter;
        f.ui->set_widget_painter(&painter);
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"A"});
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nk_layout_row_dynamic(ui.native(), 150, 1);
                if (nk_group_begin(ui.native(), "g", NK_WINDOW_NO_SCROLLBAR) != 0) {
                    nkx::ui::icon_view(ui, "icons", s, items, nk_rect(10, 10, 200, 100), {.cell = {80, 70}});
                    nk_group_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(painter.items.empty());
        CHECK(painter.items.back().active);
        f.ui->set_widget_painter(nullptr);
    }

    TEST_CASE("cancel lets a held press go: no move, no click; a dragged thumb keeps its position") {
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"A"});
        items[0].position = nk_vec2(10, 10);
        lay_out(s, items, nk_rect(0, 0, 300, 300),
                {.arrangement = icon_arrangement::positioned, .icon_offset = {0, 0}, .movable = true, .scrollbars = false});
        s.update(nk_vec2(20, 20), true, false, true);
        s.update(nk_vec2(60, 45), false, false, true);
        REQUIRE(s.captured());
        s.cancel();
        CHECK_FALSE(s.captured());
        s.update(nk_vec2(60, 45), false, false, false);
        nkx::ui::icon_view_events ev = s;
        CHECK_FALSE(ev.moved.has_value());
        CHECK_FALSE(ev.clicked.has_value());

        // A thumb dragged with live_thumb off: the position it had
        icon_view_state t;
        std::vector<icon_item> many = items_titled(std::vector<std::string_view>(40, "x"));
        const icon_view_options o{.cell = {80, 70}, .bars = {.live_thumb = false}};
        lay_out(t, many, nk_rect(0, 0, 200, 150), o);
        REQUIRE(t.vertical().enabled());
        const struct nk_rect bar = nk_rect(184, 0, 16, 150);
        t.update(nk_vec2(bar.x + 8, 24), true, false, true); // the thumb, under the up arrow
        t.update(nk_vec2(bar.x + 8, 120), false, false, true);
        REQUIRE(t.captured());
        t.cancel();
        CHECK_FALSE(t.captured());
        t.update(nk_vec2(bar.x + 8, 120), false, false, false);
        CHECK(t.vertical().position() == 0);
    }

    TEST_CASE("the widget disabled during a drag reports no move when the button is let go") {
        menu_frames f;
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"A"});
        items[0].position = nk_vec2(10, 10);
        bool off = false;
        nkx::ui::icon_view_events got;
        bool moved = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                const nkx::disabled scope(ui, off);
                nkx::ui::icon_view(ui, "icons", s, items, nk_rect(0, 0, 300, 200),
                                         {.arrangement = icon_arrangement::positioned, .icon_offset = {0, 0},
                                          .movable = true, .scrollbars = false});
                got = s;
                moved = moved || got.moved.has_value();
            }
        };
        f.run(move(20, 20), body);
        f.run(press(20, 20), body);
        f.run(move(60, 45), body);
        REQUIRE(s.captured());
        off = true;
        f.run(move(70, 50), body);
        f.run(release(70, 50), body);
        f.run(move(70, 50), body);
        CHECK_FALSE(moved);
        CHECK_FALSE(s.captured());

        // Enabled again while the button is still down: ignored until the next press
        off = false;
        f.run(press(20, 20), body);
        f.run(move(60, 45), body);
        off = true;
        f.run(move(60, 45), body);
        off = false;
        f.run(move(80, 60), body);
        f.run(release(80, 60), body);
        f.run(move(80, 60), body);
        CHECK_FALSE(moved);
        CHECK_FALSE(got.clicked.has_value());
    }

    TEST_CASE("update(ui, window) outside the window: a press where a window above covers the view is ignored; a "
              "right press selects when asked (§22.3)") {
        menu_frames f;
        icon_view_state s;
        const auto items = items_titled({"A", "B", "C"});
        lay_out(s, items, nk_rect(0, 0, 400, 100), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
        const struct nk_rect a = s.icon_rect(0);
        const struct nk_rect c = s.icon_rect(2);
        bool right = false;
        nkx::ui::icon_view_events ev;
        const auto body = [&](nkx::ui::context& ui) {
            lay_out(s, items, nk_rect(0, 0, 400, 100), {.arrangement = icon_arrangement::rows, .cell = {80, 70}});
            s.update(ui, "Desk", {.right_press = right}); // before its window, at the frame's top level
            ev = s;
            nkx_window(ui, "Desk", nk_rect(0, 0, 400, 300),
                       nkx::window_flags::background | nkx::window_flags::no_scrollbar) {}
            nkx_window(ui, "Over", nk_rect(c.x - 10, c.y - 10, 60, 60), nkx::window_flags::no_scrollbar) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(a.x + 5, a.y + 5), body);
        CHECK(ev.pressed == 0);
        CHECK(s.selected == 0);
        f.run(release(a.x + 5, a.y + 5), body);
        f.run(press(c.x + 5, c.y + 5), body); // under "Over"
        CHECK_FALSE(ev.pressed.has_value());
        CHECK(s.selected == 0);
        f.run(release(c.x + 5, c.y + 5), body);

        const struct nk_rect b = s.icon_rect(1);
        f.run(button(NK_BUTTON_RIGHT, b.x + 5, b.y + 5, true), body);
        CHECK(s.selected == 0); // a right press doesn't select by default
        f.run(button(NK_BUTTON_RIGHT, b.x + 5, b.y + 5, false), body);
        right = true;
        f.run(button(NK_BUTTON_RIGHT, b.x + 5, b.y + 5, true), body);
        CHECK(s.selected == 1);
        f.run(button(NK_BUTTON_RIGHT, b.x + 5, b.y + 5, false), body);
    }

    TEST_CASE("update(ui, window): a drag cancelled by a modal over the mouse reports no move; a right press clicks "
              "on the right button's release and leaves the scroll bars alone (§22.3)") {
        menu_frames f;
        icon_view_state s;
        const auto items = items_titled({"A", "B"});
        bool open = false, right = false;
        nkx::ui::icon_view_events ev;
        std::optional<std::pair<int, nkx::point>> moved;
        int clicked = -1;
        const icon_view_options o{.arrangement = icon_arrangement::rows, .cell = {80, 70}, .movable = true};
        const auto body = [&](nkx::ui::context& ui) {
            lay_out(s, items, nk_rect(0, 0, 400, 100), o);
            s.update(ui, "Desk", {.right_press = right});
            ev = s;
            if (ev.moved) moved = ev.moved;
            if (ev.clicked) clicked = *ev.clicked;
            nkx_window(ui, "Desk", nk_rect(0, 0, 400, 300),
                       nkx::window_flags::background | nkx::window_flags::no_scrollbar) {}
            nkx_ui_modal(ui, "M", open, {.size = {200, 150}, .position = nk_vec2(0, 0)}) {} // over the items
        };
        lay_out(s, items, nk_rect(0, 0, 400, 100), o);
        const struct nk_rect a = s.icon_rect(0);
        f.run(move(0, 0), body);
        f.run(press(a.x + 5, a.y + 5), body);
        f.run(move(a.x + 25, a.y + 15), body);
        REQUIRE(s.captured());
        open = true;
        f.run(move(a.x + 30, a.y + 20), body);
        f.run(move(a.x + 30, a.y + 20), body);
        f.run(release(a.x + 30, a.y + 20), body);
        CHECK_FALSE(moved.has_value());
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);

        right = true;
        f.run(button(NK_BUTTON_RIGHT, a.x + 5, a.y + 5, true), body);
        f.run(move(a.x + 5, a.y + 5), body);
        CHECK(clicked == -1); // held: not yet
        f.run(button(NK_BUTTON_RIGHT, a.x + 5, a.y + 5, false), body);
        CHECK(clicked == 0);
    }

    TEST_CASE("with right_press, a scroll bar held with the left button stops when the left is let go, the right still "
              "down (§22.3)") {
        menu_frames f;
        icon_view_state s;
        std::vector<std::string> titles;
        for (int i = 0; i < 40; ++i) {
            titles.push_back("I" + std::to_string(i));
        }
        const auto items = items_titled(std::vector<std::string_view>(titles.begin(), titles.end())); // (views of `titles`)
        const icon_view_options o{.arrangement = icon_arrangement::rows, .cell = {80, 70}};
        const struct nk_rect client = nk_rect(0, 0, 200, 150); // 2 across, 20 rows: a vertical bar
        const auto body = [&](nkx::ui::context& ui) {
            lay_out(s, items, client, o);
            s.update(ui, "Desk", {.right_press = true});
            nkx_window(ui, "Desk", nk_rect(0, 0, 400, 300),
                       nkx::window_flags::background | nkx::window_flags::no_scrollbar) {}
        };
        f.run(move(0, 0), body);
        const float down_x = client.w - bars.thickness / 2, down_y = client.h - 4; // the down arrow
        REQUIRE(s.on_scrollbar(nkx::point(down_x, down_y)));
        const float top = s.icon_rect(0).y;
        f.run(press(down_x, down_y), body);
        f.run(button(NK_BUTTON_RIGHT, down_x, down_y, true), body);
        f.run(release(down_x, down_y), body); // the left let go, the right still down
        const float at_release = s.icon_rect(0).y;
        CHECK(at_release < top); // it scrolled while held
        for (int i = 0; i < 40; ++i) {
            f.run(move(down_x, down_y), body);
        }
        CHECK(s.icon_rect(0).y == doctest::Approx(at_release)); // and stopped with the left button
        CHECK_FALSE(s.captured());
        f.run(button(NK_BUTTON_RIGHT, down_x, down_y, false), body);
    }
}

TEST_SUITE("ui::icon_view") {
    TEST_CASE("Shift turns the wheel's turns along the horizontal bar (Program Manager's groups, §30.5)") {
        menu_frames f;
        icon_view_state s;
        std::vector<icon_item> items = items_titled({"far", "near"});
        items[0].position = nk_vec2(600, 500); // both bars
        items[1].position = nk_vec2(0, 0);
        const icon_view_options o{.arrangement = icon_arrangement::positioned, .cell = {75, 75}};
        const auto body = [&](nkx::ui::context& ui) {
            lay_out(s, items, nk_rect(0, 0, 300, 200), o);
            s.update(ui, "Desk");
            nkx_window(ui, "Desk", nk_rect(0, 0, 400, 300),
                       nkx::window_flags::background | nkx::window_flags::no_scrollbar) {}
        };
        const auto turn = [&](bool shift) {
            f.run([shift](nk_context* c) {
                nk_input_motion(c, 100, 80);
                nk_input_key(c, NK_KEY_SHIFT, shift ? nk_true : nk_false);
                nk_input_scroll(c, nk_vec2(0, -1)); // a turn down: toward the end
            }, body);
        };
        f.run(move(100, 80), body);
        REQUIRE(s.horizontal().enabled());
        REQUIRE(s.vertical().enabled());
        turn(false);
        CHECK(s.vertical().position() > 0); // plain: down the vertical bar
        CHECK(s.horizontal().position() == 0);
        turn(true);
        CHECK(s.horizontal().position() > 0); // with Shift: along the horizontal one
    }
}

TEST_SUITE("ui::icon_view") {
    TEST_CASE("bare_clears off: a press on no item keeps the selection, as Program Manager's (§30.5)") {
        icon_view_state s;
        const auto items = items_titled({"A", "B"});
        lay_out(s, items, nk_rect(0, 0, 200, 100),
                {.arrangement = icon_arrangement::rows, .cell = {80, 70}, .bare_clears = false});
        s.selected = 1;
        s.update(nk_vec2(190, 90), true, false, true);
        nkx::ui::icon_view_events ev = s;
        CHECK(ev.bare);
        CHECK(s.selected == 1);
    }

    TEST_CASE("the row form: the view in the next row, as tall as asked (0: the rest), as wide as the window's "
              "content (§32.6)") {
        menu_frames f;
        icon_view_state s;
        std::vector<icon_item> items{{.title = "A"}, {.title = "B"}};
        struct nk_rect row{}, after{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                row = nkx::next_widget_bounds(ui);
                nkx::ui::icon_view(ui, "icons", s, items, {.cell = {80, 70}, .height = 120});
                nkx_row(ui, 20, 1) { after = nkx::next_widget_bounds(ui); }
            }
        };
        f.run(move(0, 0), body);
        CHECK(s.view().y == doctest::Approx(row.y));
        CHECK(s.view().h == doctest::Approx(120));
        CHECK(s.view().w == doctest::Approx(after.w)); // (the content's width, as the next row's)
        CHECK(after.y > row.y + 120);
        f.run(press(s.view().x + 40, row.y + 10), body); // A's icon
        f.run(release(s.view().x + 40, row.y + 10), body);
        CHECK(s.selected == 0);
    }
}
