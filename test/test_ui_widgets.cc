/**
 * @file test_ui_widgets.cc
 * @brief Unit tests for the toolkit's splitter, status bar, toolbar, tab bar and list view
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/callback_failure.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <new>
#include <string>
#include <type_traits>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;

namespace {
    /// The default painter, remembering where it was asked to draw
    struct recorder final : nkx::ui::widget_painter {
        mutable std::vector<struct nk_rect> tabs;
        mutable struct nk_rect gap{};
        mutable struct nk_rect status{};
        mutable std::vector<struct nk_rect> sections;
        mutable std::vector<struct nk_rect> headers;
        mutable std::vector<struct nk_rect> rows;

        void tab_bar(const nkx::canvas& c, const nkx::ui::tab_bar_view& bar,
                     const nkx::ui::resolved_theme& t) const override {
            tabs.clear();
            for (const auto& v : bar.tabs) {
                tabs.push_back(v.bounds);
            }
            widget_painter::tab_bar(c, bar, t);
        }
        void splitter_gap(const nkx::canvas& c, const nkx::ui::splitter_gap_view& g,
                          const nkx::ui::resolved_theme& t) const override {
            gap = g.bounds;
            widget_painter::splitter_gap(c, g, t);
        }
        void list_header(const nkx::canvas& c, const nkx::ui::list_header_view& header,
                         const nkx::ui::resolved_theme& t) const override {
            headers.clear();
            for (const auto& h : header.cells) {
                headers.push_back(h.bounds);
            }
            widget_painter::list_header(c, header, t);
        }
        /// A list row as the painter saw it
        struct row_seen {
            std::size_t cells{0};
            std::vector<std::string> texts;
            const struct nk_image* icon{nullptr};
            bool selected{false};
            bool focused{false};
            bool hovered{false};
            const struct nk_user_font* font{nullptr};
        };
        mutable std::vector<row_seen> row_views;

        void list_row(const nkx::canvas& c, const nkx::ui::list_row_view& row,
                      const nkx::ui::resolved_theme& t) const override {
            rows.push_back(row.bounds);
            row_views.push_back({.cells = row.cells.size(), .texts = {row.texts.begin(), row.texts.end()},
                                 .icon = row.icon, .selected = row.selected, .focused = row.focused,
                                 .hovered = row.hovered, .font = row.font});
            widget_painter::list_row(c, row, t);
        }
        void status_bar(const nkx::canvas& c, const nkx::ui::status_bar_view& bar,
                        const nkx::ui::resolved_theme& t) const override {
            status = bar.bounds;
            sections.clear();
            for (const auto& v : bar.sections) {
                sections.push_back(v.bounds);
            }
            widget_painter::status_bar(c, bar, t);
        }
    };

    struct nk_vec2 center(struct nk_rect r) { return nk_vec2(r.x + r.w / 2, r.y + r.h / 2); }

    constexpr auto flags = nkx::window_flags::no_scrollbar;
}

TEST_SUITE("ui::widgets") {
    TEST_CASE("splitter: two panes; dragging the gap moves the share, within the minimum") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        nkx::ui::splitter_state split;
        int panes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            panes = 0;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_ui_splitter(ui, "s", split, {.height = 200, .initial = 0.5f, .min_pane = 50}) {
                    nkx_ui_pane(ui) { ++panes; }
                    nkx_ui_pane(ui) { ++panes; }
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK(panes == 2);
        CHECK(paint.gap.h == doctest::Approx(200));
        const float before = paint.gap.x;
        const struct nk_vec2 g = center(paint.gap);
        f.run(press(g.x, g.y), body);
        f.run(move(g.x + 40, g.y), body);
        f.run(move(g.x + 40, g.y), body);
        CHECK(paint.gap.x == doctest::Approx(before + 40));
        f.run(move(g.x + 400, g.y), body); // past the end: the second pane keeps its minimum
        f.run(release(g.x + 400, g.y), body);
        CHECK(paint.gap.x + paint.gap.w <= 400 - 50);
        CHECK_FALSE(split.dragging);
    }

    TEST_CASE("status bar: at the window's bottom; fixed sections, the others share the rest") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        const auto body = [](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_row(ui, 20, 1) { nkx::label(ui, "content"); }
                nkx_ui_status_bar(ui) {
                    nkx::ui::status_section(ui, "Ready");
                    nkx::ui::status_section(ui, "Ln 1", 80);
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK(paint.status.y + paint.status.h > 300 - 12); // within the window's padding of its bottom
        CHECK(paint.status.y + paint.status.h <= 300);
        REQUIRE(paint.sections.size() == 2);
        CHECK(paint.sections[1].w == doctest::Approx(80));
        CHECK(paint.sections[0].w > 200);
        CHECK(f.where("Ready").has_value());
    }

    TEST_CASE("toolbar: buttons left to right; grayed ones don't fire") {
        menu_frames f;
        bool open = false, save = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_ui_toolbar(ui) {
                    if (nkx::ui::tool_button(ui, "Open")) open = true;
                    nkx::ui::tool_separator(ui);
                    if (nkx::ui::tool_button(ui, "Save", {.disabled = true})) save = true;
                }
            }
        };
        f.run(move(0, 0), body);
        const auto o = f.where("Open");
        const auto s = f.where("Save");
        REQUIRE(o.has_value());
        REQUIRE(s.has_value());
        CHECK(s->x > o->x);
        CHECK(s->y == doctest::Approx(o->y));
        f.run(press_at(*o), body);
        f.run(release_at(*o), body);
        CHECK(open);
        f.run(press_at(*s), body);
        f.run(release_at(*s), body);
        CHECK_FALSE(save);
    }

    TEST_CASE("tab bar: a press on a tab makes it current, kept under the bar's name; only its page is built") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        int tab = -1;
        std::string page;
        const auto body = [&](nkx::ui::context& ui) {
            page.clear();
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                tab = nkx::ui::tab_bar(ui, "tabs", {"&General", "&Display"});
                nkx_ui_tab_page(ui, "page") {
                    page = tab == 0 ? "general" : "display";
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK(tab == 0);
        CHECK(page == "general");
        REQUIRE(paint.tabs.size() == 2);
        const struct nk_vec2 second = center(paint.tabs[1]);
        f.run(press(second.x, second.y), body);
        f.run(release(second.x, second.y), body);
        CHECK(tab == 1);
        CHECK(page == "display");
        f.run(move(0, 0), body);
        CHECK(tab == 1); // kept
    }

    TEST_CASE("list view: visible rows only; click, Ctrl and Shift selection; double click; header sorting") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        int built = 0, activated = -1;
        std::vector<int> selection;
        int sort = -2;
        bool sort_changed = false;
        const auto body = [&](nkx::ui::context& ui) {
            built = 0;
            paint.rows.clear();
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_ui_list(ui, "files", 1000, {.height = 200, .columns = {{"Name", 0}, {"Size", 80}}, .multi = true}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        ++built;
                        const std::string name = "row" + std::to_string(i);
                        if (nkx::ui::list_row(ui, i, {name, "1"}).activated) activated = i;
                    }
                }
                selection = nkx::ui::list_state_of(ui, "files").selection;
                sort = nkx::ui::list_state_of(ui, "files").sort_column;
                sort_changed = nkx::ui::list_state_of(ui, "files").sort_changed;
            }
        };
        f.run(move(0, 0), body);
        CHECK(built > 3);
        CHECK(built < 20); // 1000 rows, only those in view
        REQUIRE(paint.rows.size() >= 3);
        const struct nk_vec2 r0 = center(paint.rows[0]);
        const struct nk_vec2 r2 = center(paint.rows[2]);
        f.run(press(r0.x, r0.y), body);
        f.run(release(r0.x, r0.y), body);
        f.run([&](nk_context* c) {
            nk_input_key(c, NK_KEY_SHIFT, nk_true);
            nk_input_motion(c, static_cast<int>(r2.x), static_cast<int>(r2.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(r2.x), static_cast<int>(r2.y), nk_true);
        }, body);
        f.run([&](nk_context* c) {
            nk_input_key(c, NK_KEY_SHIFT, nk_false);
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(r2.x), static_cast<int>(r2.y), nk_false);
        }, body);
        const auto read = body;
        f.run(move(r2.x, r2.y), read);
        CHECK(selection == std::vector<int>{0, 1, 2});

        // Ctrl toggles one row out
        const struct nk_vec2 r1 = center(paint.rows[1]);
        f.run([&](nk_context* c) {
            nk_input_key(c, NK_KEY_CTRL, nk_true);
            nk_input_motion(c, static_cast<int>(r1.x), static_cast<int>(r1.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(r1.x), static_cast<int>(r1.y), nk_true);
        }, body);
        f.run([&](nk_context* c) {
            nk_input_key(c, NK_KEY_CTRL, nk_false);
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(r1.x), static_cast<int>(r1.y), nk_false);
        }, read);
        CHECK(selection == std::vector<int>{0, 2});

        // A double click activates
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(r1.x), static_cast<int>(r1.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(r1.x), static_cast<int>(r1.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(r1.x), static_cast<int>(r1.y), nk_true);
        }, body);
        CHECK(activated == 1);
        f.run(release(r1.x, r1.y), body);

        // A click on the Size header sorts by it
        REQUIRE(paint.headers.size() == 2);
        const struct nk_vec2 h = center(paint.headers[1]);
        f.run(press(h.x, h.y), body);
        CHECK(sort == 1);
        CHECK(sort_changed); // (§30.7)
        f.run(release(h.x, h.y), read);
        CHECK(sort == 1);
        CHECK_FALSE(sort_changed); // until the list next starts
        f.run(press(h.x, h.y), body); // again: the other way
        CHECK(sort_changed);
        f.run(release(h.x, h.y), read);
    }

    TEST_CASE("list view: dragging a header divider resizes the column") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        nkx::ui::list_state files;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_ui_list(ui, "files", files, 10, {.height = 200, .columns = {{"Name", 120}, {"Size", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"a", "b"});
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(paint.headers.size() == 2);
        const float edge = paint.headers[0].x + paint.headers[0].w;
        const float y = paint.headers[0].y + 4;
        f.run(press(edge, y), body);
        f.run(move(edge + 30, y), body);
        f.run(release(edge + 30, y), body);
        CHECK(files.widths[0] == doctest::Approx(150));
        CHECK(files.sort_column == -1); // a divider drag isn't a click on the header
    }

    TEST_CASE("named tab bars with the caller's state: the same labels, separate focus; renaming keeps it") {
        menu_frames f;
        int first = 0, second = 0;
        std::string two = "Two";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::tab_bar(ui, "upper", first, {"One", "Two"});
                (void)nkx::ui::tab_bar(ui, "lower", second, {std::string_view("One"), std::string_view(two)});
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false); // the second bar
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), body);
        CHECK(first == 0);
        CHECK(second == 1);
        two = "Second"; // renamed: still the focused bar
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::left, true);
        f.ui->key_event(nkx::ui::key::left, false);
        f.run(move(0, 0), body);
        CHECK(second == 0);
        CHECK(first == 0);
    }

    TEST_CASE("a list longer than Nuklear can show: End and Enter stay within the rows it shows (§19.5)") {
        ui_test::menu_frames f;
        nkx::ui::list_state rows;
        int last_built = -1;
        f.ctx.style.window.spacing.y = 4;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "huge", rows, 1'000'000, {.height = 200, .row_height = 20}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        last_built = std::max(last_built, i);
                        nkx::ui::list_row(ui, i, {"row"});
                    }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::press(100, 60), body); // a row: the list has the keyboard
        f.run(ui_test::release(100, 60), body);
        f.ui->key_event(nkx::ui::key::end, true);
        f.ui->key_event(nkx::ui::key::end, false);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(ui_test::move(0, 0), body);
        const int shown = nkx::detail::list_view_rows(nkx::context_ref(&f.ctx), 20, 1'000'000);
        REQUIRE(shown < 1'000'000);
        CHECK(rows.focus_row == shown - 1);
        CHECK(rows.activated == shown - 1);
        CHECK(last_built == shown - 1); // the last row is the one drawn last
    }

    TEST_CASE("when a list's row limit falls, its focus, anchor and selection stay within the rows shown (§19.5)") {
        ui_test::menu_frames f;
        nkx::ui::list_state rows;
        float row_height = 20;
        f.ctx.style.window.spacing.y = 4;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "huge", rows, 1'000'000, {.height = 200, .row_height = row_height, .multi = true}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row"});
                    }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::press(100, 60), body);
        f.run(ui_test::release(100, 60), body);
        f.ui->key_event(nkx::ui::key::end, true);
        f.ui->key_event(nkx::ui::key::end, false);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const int before = nkx::detail::list_view_rows(nkx::context_ref(&f.ctx), 20, 1'000'000);
        REQUIRE(rows.anchor == before - 1);
        row_height = 40; // fewer rows fit Nuklear's limit
        f.run(ui_test::move(0, 0), body);
        const int after = nkx::detail::list_view_rows(nkx::context_ref(&f.ctx), 40, 1'000'000);
        REQUIRE(after < before);
        CHECK(rows.focus_row == after - 1);
        CHECK(rows.anchor == after - 1);
        CHECK(rows.selection.empty()); // its selected row is past the rows shown
        f.ui->key_event(nkx::ui::key::home, true, {.shift = true, .ctrl = false, .alt = false});
        f.ui->key_event(nkx::ui::key::home, false, {.shift = true, .ctrl = false, .alt = false});
        f.run(ui_test::move(0, 0), body);
        REQUIRE_FALSE(rows.selection.empty());
        CHECK(rows.selection.back() == after - 1); // Shift+Home: from the last shown row, not past it
        CHECK(static_cast<int>(rows.selection.size()) == after);
    }

    TEST_CASE("a list row's painter gets its view: the cells, the texts padded to the columns, the icon, the states "
              "(§21.6)") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        const struct nk_image icon = nk_image_id(7);
        const auto body = [&](nkx::ui::context& ui) {
            paint.rows.clear();
            paint.row_views.clear();
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), flags) {
                nkx_ui_list(ui, "files", 2, {.height = 200, .columns = {{"Name", 120}, {"Size", 80}, {"Type", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"a", "b"}, {.icon = i == 1 ? nkx::optional<struct nk_image>(icon) : std::nullopt});
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(paint.row_views.size() == 2);
        const auto& first = paint.row_views[0];
        CHECK(first.cells == 3);
        CHECK(first.texts == std::vector<std::string>{"a", "b", ""});
        CHECK(first.icon == nullptr);
        CHECK(paint.row_views[1].icon != nullptr); // (the options' image, given while it paints)
        CHECK(first.font == f.ctx.style.font);
        CHECK_FALSE(first.selected);
        CHECK_FALSE(first.focused);
        // A click on the second row selects and focuses it; the mouse over it hovers it
        const struct nk_vec2 p = center(paint.rows[1]);
        f.run(press(p.x, p.y), body);
        f.run(release(p.x, p.y), body);
        f.run(move(p.x, p.y), body);
        REQUIRE(paint.row_views.size() == 2);
        CHECK(paint.row_views[1].selected);
        CHECK(paint.row_views[1].focused);
        CHECK(paint.row_views[1].hovered);
        CHECK_FALSE(paint.row_views[0].hovered);
    }

    TEST_CASE("a list row tests as its click (§25.6)") {
        static_assert(!std::is_convertible_v<nkx::ui::list_row_result, bool>); // explicit, as the other results
        CHECK(static_cast<bool>(nkx::ui::list_row_result{.clicked = true}));
        CHECK_FALSE(static_cast<bool>(nkx::ui::list_row_result{.activated = true}));
    }

    TEST_CASE("lists the application draws: step_selection, press_in by the hit test, the wheel over the view (§26.3)") {
        menu_frames f;
        int selected = -1;
        bool moved = false;
        nkx::ui::press_event got;
        nkx::ui::scrollbar_state bar;
        bar.set_range(0, 50, 5, 1);
        const nkx::rect area{10, 10, 200, 100};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), flags) {
                moved = nkx::ui::step_selection(ui, selected, 10, 4);
                got = nkx::ui::press_in(ui, area);
                (void)bar.wheel(ui, area);
            }
            nkx_window(ui, "Over", nk_rect(150, 10, 100, 100), flags) {} // covers the area's right part
        };
        const auto key = [&](nkx::ui::key k) {
            f.ui->key_event(k, true);
            f.ui->key_event(k, false);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        key(nkx::ui::key::page_down);
        CHECK(selected == 3); // none selected: as from before the first, the page's last row
        selected = -1;
        key(nkx::ui::key::down);
        CHECK(selected == 0); // none selected: the first
        key(nkx::ui::key::page_down);
        CHECK(selected == 4);
        key(nkx::ui::key::end);
        CHECK(selected == 9);
        key(nkx::ui::key::down);
        CHECK(selected == 9); // at the end: stays
        CHECK_FALSE(moved);
        key(nkx::ui::key::home);
        CHECK(selected == 0);

        f.run(press(180, 50), body); // in the area, under the window above (a press on W would raise it)
        CHECK_FALSE(got.pressed);
        f.run(release(180, 50), body);
        f.run(press(50, 50), body);
        CHECK(got.pressed);
        CHECK(got.at.y == doctest::Approx(50));
        f.run(release(50, 50), body);

        f.run([](nk_context* c) {
            nk_input_motion(c, 50, 50);
            nk_input_scroll(c, nk_vec2(0, -1));
        }, body);
        CHECK(bar.position() == 3); // one notch down: three lines
        f.run([](nk_context* c) {
            nk_input_motion(c, 250, 180);
            nk_input_scroll(c, nk_vec2(0, -1));
        }, body);
        CHECK(bar.position() == 3); // outside the area: nothing
        f.run([](nk_context* c) {
            nk_input_motion(c, 50, 50);
            nk_input_scroll(c, nk_vec2(0, -0.5f));
        }, body);
        CHECK(bar.position() == 4); // a touchpad's half notch: a line (half a line left over)
        const auto turn = [&](float y) {
            f.run([y](nk_context* c) {
                nk_input_motion(c, 50, 50);
                nk_input_scroll(c, nk_vec2(0, y));
            }, body);
        };
        turn(-0.1f); // (0.3 of a line: 0.8 now)
        CHECK(bar.position() == 4);
        turn(0.4f);  // (1.2 lines back: the 0.8 left over is dropped, so a line back, not none)
        CHECK(bar.position() == 3);
        turn(-0.1f); // (0.3 forward: the 0.2 back left over is dropped)
        CHECK(bar.position() == 3);
        turn(-0.3f); // (0.3 + 0.9: a line)
        CHECK(bar.position() == 4);
    }

    TEST_CASE("status_bar_height leaves the bar its room; parse and escape mnemonics (§26.5)") {
        menu_frames f;
        recorder paint;
        f.ui->set_widget_painter(&paint);
        float above = 0, rest_after = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), flags) {
                above = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
                nkx_row(ui, above, 1) { (void)nkx::cell(ui); }
                nkx_ui_status_bar(ui) { nkx::ui::status_section(ui, "Ready"); }
                rest_after = nkx::remaining_height(ui);
            }
        };
        f.run(move(0, 0), body);
        CHECK(above > 0);
        CHECK(paint.status.h == doctest::Approx(nkx::ui::status_bar_height(*f.ui) - f.ctx.style.window.spacing.y));
        CHECK(rest_after < 1); // the rows and the bar fill the window, nothing to spare

        const nkx::ui::mnemonic_text m = nkx::ui::parse_mnemonics("Save &As && Close");
        CHECK(m.plain == "Save As & Close");
        CHECK(m.mark == 5);
        CHECK(nkx::ui::parse_mnemonics("no marks").mark == std::string::npos);
        CHECK(nkx::ui::escape_mnemonics("R&D") == "R&&D");
        CHECK(nkx::ui::parse_mnemonics(nkx::ui::escape_mnemonics("R&D")).plain == "R&D");
    }
}

TEST_SUITE("ui::widgets") {
    TEST_CASE("a caller-state tab bar returns the whole result: its bounds and the mouse on it (§29 review)") {
        menu_frames f;
        int current = 0;
        nkx::widget_result named{}, labelled{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                named = nkx::ui::tab_bar(ui, "tabs", current, {"One", "Two"});
                int other = 0;
                labelled = nkx::ui::tab_bar(ui, other, {"A", "B"});
            }
        };
        f.run(move(390, 290), body);
        REQUIRE(named.bounds.w > 0);
        CHECK(labelled.bounds.w > 0);
        CHECK(labelled.bounds.y > named.bounds.y); // its own row
        CHECK_FALSE(named.hovered);
        const auto two = f.where("Two");
        REQUIRE(two.has_value());
        f.run(at(*two), body);
        CHECK(named.hovered);
        CHECK(named.entered);
        CHECK_FALSE(named.changed);
        f.run(press_at(*two), body);
        CHECK(named.changed);
        CHECK(named.active);
        CHECK(current == 1);
        f.run(release_at(*two), body);
        CHECK_FALSE(named.changed); // one frame
    }

    TEST_CASE("a control painter's edit_field look: what it sets draws the field, the rest is the style's; the style "
              "is restored after (§32.1)") {
        struct look final : nkx::ui::control_painter {
            [[nodiscard]] nkx::ui::edit_look edit_field(const nkx::ui::resolved_theme&) const override {
                return {.background = nkx::color(1, 2, 3)};
            }
        } painter;
        menu_frames f;
        f.ui->set_control_painter(&painter);
        std::string text = "abc";
        const struct nk_style_edit before = f.ctx.style.edit;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui.ref(), "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit(ui, "e", text); }
            }
        };
        f.run(move(0, 0), body);
        const bool drawn = std::ranges::any_of(f.fill_colors, [](const struct nk_color& c) {
            return c.r == 1 && c.g == 2 && c.b == 3;
        });
        CHECK(drawn);
        CHECK(f.ctx.style.edit.normal.data.color.r == before.normal.data.color.r);
        CHECK(f.ctx.style.edit.padding.x == before.padding.x);
        f.ui->set_control_painter(nullptr);
    }

    TEST_CASE("a toolkit edit or edit_combo whose clipboard copy fails throws it, the style, its panels and the "
              "window's layout as before the call") {
        struct look final : nkx::ui::control_painter {
            [[nodiscard]] nkx::ui::edit_look edit_field(const nkx::ui::resolved_theme&) const override {
                return {.background = nkx::color(1, 2, 3)};
            }
        } painter;
        for (const bool combo : {false, true}) {
            CAPTURE(combo);
            menu_frames f;
            f.ui->set_control_painter(&painter);
            f.ctx.clip.copy = [](nk_handle, const char*, int) {
                try {
                    throw std::bad_alloc();
                } catch (...) {
                    nkx::detail::keep_callback_failure();
                }
            };
            std::string text = "hello";
            int thrown = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        try {
                            if (combo) {
                                (void) nkx::ui::edit_combo(ui, "e", text, {"one", "two"});
                            } else {
                                (void) nkx::ui::edit(ui, "e", text);
                            }
                        } catch (const std::bad_alloc&) {
                            ++thrown;
                        }
                    }
                    nkx_row(ui, 28, 1) { nkx::label(ui, "after"); }
                }
            };
            f.run(move(0, 0), body);
            nkx::ui::activate_window(*f.ui, "W");
            const struct nk_style_edit before = f.ctx.style.edit;
            f.ui->key_event(nkx::ui::key::tab, true); // (focused by the keyboard: its text selected)
            f.ui->key_event(nkx::ui::key::tab, false);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            REQUIRE(f.ui->text_focus().has_value());
            f.run(key(NK_KEY_COPY, true), body);
            CHECK(thrown == 1);
            CHECK(text == "hello");
            CHECK(f.ctx.style.edit.normal.data.color.r == before.normal.data.color.r);
            CHECK(f.ctx.style.edit.normal.data.color.g == before.normal.data.color.g);
            // The next row is the window's, under the field's (not inside the field's group)
            const auto after = f.where("after");
            REQUIRE(after.has_value());
            CHECK(after->y > 28.0f);
            f.run(key(NK_KEY_COPY, false), body);
            f.ui->set_control_painter(nullptr);
        }
    }
}
