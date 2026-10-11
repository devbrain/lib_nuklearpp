/**
 * @file test_ui_hit.cc
 * @brief One hit test, and the keyboard follows the window clicked (docs/design/toolkit.md §16.1): a covered or
 * clipped control takes no press and no focus; a press in another window parks the focus, a press back restores it;
 * bars that don't activate and application popups leave it; a closed modal gives it back
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    void hit_key(nkx::ui::context& ui, K k) {
        ui.key_event(k, true);
        ui.key_event(k, false);
    }

    /// Window A with a toolkit button (its Tab stop), window B with one too
    struct two_windows {
        bool go = false;
        bool other = false;
        void operator()(nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go = nkx::ui::button(ui, "Go") || go; }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { other = nkx::ui::button(ui, "Other") || other; }
            }
        }
    };

    template<typename Body>
    void click_at(menu_frames& f, struct nk_vec2 p, Body& body) {
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(move(0, 0), body);
    }
}

TEST_SUITE("ui::hit") {
    TEST_CASE("a click on a window above doesn't focus the toolkit button under it; Space then doesn't press it") {
        menu_frames f;
        bool below = false;
        struct nk_rect button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Below", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    button = nkx::next_widget_bounds(ui);
                    below = nkx::ui::button(ui, "Below") || below;
                }
            }
            nkx_window(ui, "Above", nk_rect(0, 0, 400, 60), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::button(ui, "Core"); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(button.y < 60);
        click_at(f, nk_vec2(button.x + 10, button.y + 5), body); // on "Above", over "Below"'s button
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(below);
    }

    TEST_CASE("a press in another window parks the focus; a press back in its window restores it") {
        menu_frames f;
        bool go = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go = nkx::ui::button(ui, "Go") || go; }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::button(ui, "Core"); }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body); // A, its empty part
        hit_key(*f.ui, K::tab);              // Go
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(300, 150), body); // B
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(go); // parked: B has the keyboard
        click_at(f, nk_vec2(100, 150), body); // back in A
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go); // restored
    }

    TEST_CASE("a combo box outside its group's visible part takes no press") {
        menu_frames f;
        int kind = 0;
        const std::vector<std::string> kinds{"Window", "Dialog"};
        struct nk_rect hidden{}, group{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 1) {
                    group = nkx::next_widget_bounds(ui);
                    if (nk_group_begin(ui.native(), "g", NK_WINDOW_NO_SCROLLBAR) != 0) {
                        nk_layout_row_dynamic(ui.native(), 28, 1);
                        nk_label(ui.native(), "first", NK_TEXT_LEFT);
                        nk_layout_row_dynamic(ui.native(), 28, 1);
                        hidden = nkx::next_widget_bounds(ui);
                        nkx::ui::combo_box(ui, "kind", kind, kinds);
                        nk_group_end(ui.native());
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(hidden.y >= group.y + group.h); // below the group's visible part
        click_at(f, nk_vec2(hidden.x + 20, hidden.y + 5), body);
        CHECK_FALSE(f.where("Dialog").has_value());
    }

    TEST_CASE("a press back in a window restores its focus while another window has the focus") {
        menu_frames f;
        two_windows w;
        const auto body = [&](nkx::ui::context& ui) { w(ui); };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(300, 150), body);
        hit_key(*f.ui, K::tab); // Other
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body); // back in A
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
        CHECK_FALSE(w.other);
    }

    TEST_CASE("a press on a bar that doesn't activate (a taskbar) leaves the focus where it is") {
        menu_frames f;
        two_windows w;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_bar(ui, "Taskbar", nk_rect(0, 260, 450, 30)) { nkx_row(ui, 24, 1) { nkx::label(ui, "bar"); } }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(300, 275), body); // the bar
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
    }

    TEST_CASE("a click in an application popup leaves the owner's focus, back when the popup closes") {
        menu_frames f;
        two_windows w;
        bool in_popup = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_popup(ui, "p", {120, 80}) {
                nkx_row(ui, 28, 1) { in_popup = nkx::ui::button(ui, "Pop") || in_popup; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {300, 250, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto pop = f.where("Pop");
        REQUIRE(pop.has_value());
        click_at(f, nk_vec2(pop->x + 2, pop->y + 2), body);
        REQUIRE(in_popup);
        in_popup = false;
        hit_key(*f.ui, K::space); // the click focused it
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(in_popup);
        hit_key(*f.ui, K::escape);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(f.where("Pop").has_value());
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
    }

    TEST_CASE("a closed modal gives the focus back to its owner's control") {
        menu_frames f;
        two_windows w;
        bool open = false;
        bool inside = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_modal(ui, "Modal", open, {.size = {240, 160}}) {
                nkx_row(ui, 30, 1) { inside = nkx::ui::button(ui, "Inside") || inside; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space); // the modal's button has the focus
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(inside);
        REQUIRE_FALSE(w.go);
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
    }

    TEST_CASE("a core drop-down's open popup covers the toolkit button under it") {
        menu_frames f;
        bool pressed = false;
        struct nk_rect header{}, button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 1) {
                    header = nkx::next_widget_bounds(ui);
                    nkx_dropdown(ui, {200, 200}, "Pick") {
                        nkx_row(ui, 160, 1) { nkx::label(ui, "inside"); } // tall: a popup fits its content
                    }
                }
                nkx_row(ui, 100, 1) { nkx::label(ui, ""); } // below the popup's content
                nkx_row(ui, 28, 1) {
                    button = nkx::next_widget_bounds(ui);
                    pressed = nkx::ui::button(ui, "Under") || pressed;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(header.x + 10, header.y + 5), body); // opens it
        REQUIRE(f.where("inside").has_value());
        REQUIRE(button.y + button.h < header.y + header.h + 160); // under the popup
        const struct nk_vec2 p = nk_vec2(button.x + 10, button.y + button.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(move(0, 0), body);
        REQUIRE(f.where("inside").has_value()); // still open: the press was in it
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(pressed); // neither pressed nor focused by the press
    }

    TEST_CASE("Tab moves between the controls of an open application popup") {
        menu_frames f;
        two_windows w;
        bool first = false, second = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_popup(ui, "p", {120, 100}) {
                nkx_row(ui, 28, 1) { first = nkx::ui::button(ui, "One") || first; }
                nkx_row(ui, 28, 1) { second = nkx::ui::button(ui, "Two") || second; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {300, 250, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto one = f.where("One");
        REQUIRE(one.has_value());
        click_at(f, nk_vec2(one->x + 2, one->y + 2), body);
        REQUIRE(first);
        hit_key(*f.ui, K::tab); // Two
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(second);
        CHECK_FALSE(w.go);
    }

    TEST_CASE("a press on the desktop (a background window) leaves the keyboard with the window") {
        menu_frames f;
        bool go = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Desktop", nk_rect(0, 0, 600, 400),
                       nkx::window_flags::background | nkx::window_flags::no_scrollbar) {}
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go = nkx::ui::button(ui, "Go") || go; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(400, 300), body); // the desktop
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go);
    }

    TEST_CASE("a right press parks and restores the focus as a left one does") {
        menu_frames f;
        two_windows w;
        const auto body = [&](nkx::ui::context& ui) { w(ui); };
        const auto right_click = [&](struct nk_vec2 p) {
            f.run(at(p), body);
            f.run(button(NK_BUTTON_RIGHT, p.x, p.y, true), body);
            f.run(button(NK_BUTTON_RIGHT, p.x, p.y, false), body);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        right_click(nk_vec2(300, 150)); // B
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(w.go);
        right_click(nk_vec2(100, 150)); // back in A
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
    }

    TEST_CASE("a remembered control disabled when its window got the keyboard back doesn't take it when enabled") {
        menu_frames f;
        bool go = false;
        bool off = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go = nkx::ui::button(ui, "Go", {.disabled = off}) || go; }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::button(ui, "Core"); }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(300, 150), body); // B: parked
        off = true;
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body); // back in A: Go isn't a stop now
        off = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(go);
    }

    TEST_CASE("a control under its window's open popup isn't left again on every frame the mouse rests there") {
        menu_frames f;
        int kind = 0;
        const std::vector<std::string> kinds{"Window", "Dialog"};
        struct nk_rect header{}, box{};
        nkx::widget_result got;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 1) {
                    header = nkx::next_widget_bounds(ui);
                    nkx_dropdown(ui, {200, 200}, "Pick") {
                        nkx_row(ui, 160, 1) { nkx::label(ui, "inside"); }
                    }
                }
                nkx_row(ui, 100, 1) { nkx::label(ui, ""); }
                nkx_row(ui, 28, 1) {
                    box = nkx::next_widget_bounds(ui);
                    got = nkx::ui::combo_box(ui, "kind", kind, kinds);
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(header.x + 10, header.y + 5), body);
        REQUIRE(f.where("inside").has_value());
        const struct nk_vec2 p = nk_vec2(box.x + 10, box.y + box.h / 2);
        f.run(at(p), body);
        f.run(at(p), body);
        CHECK_FALSE(got.hovered);
        CHECK_FALSE(got.exited);
    }

    TEST_CASE("an application popup opened over a modal has the keyboard; the modal doesn't take it back") {
        menu_frames f;
        two_windows w;
        bool open = true, inside = false, first = false, second = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_modal(ui, "Modal", open, {.size = {240, 160}}) {
                nkx_row(ui, 30, 1) { inside = nkx::ui::button(ui, "Inside") || inside; }
            }
            nkx_ui_popup(ui, "p", {120, 100}) {
                nkx_row(ui, 28, 1) { first = nkx::ui::button(ui, "One") || first; }
                nkx_row(ui, 28, 1) { second = nkx::ui::button(ui, "Two") || second; }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {20, 300, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto one = f.where("One");
        REQUIRE(one.has_value());
        click_at(f, nk_vec2(one->x + 2, one->y + 2), body);
        REQUIRE(first);
        hit_key(*f.ui, K::tab); // Two, not the modal's button
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(second);
        CHECK_FALSE(inside);
    }

    TEST_CASE("a popup opened from code takes the keyboard from the owner's control; closed, gives it back") {
        menu_frames f;
        two_windows w;
        bool first = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_popup(ui, "p", {120, 100}) {
                nkx_row(ui, 28, 1) { first = nkx::ui::button(ui, "One") || first; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {300, 250, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space); // not Go's
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(w.go);
        hit_key(*f.ui, K::tab); // One
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(first);
        nkx::ui::close_popup(*f.ui, "p");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go);
    }

    TEST_CASE("controls under a window above take no click: tabs, list rows and headers, tree rows, sections (§17.1)") {
        menu_frames f;
        int tab = 0;
        nkx::ui::tree_state tree;
        std::vector<int> selection;
        int sort = -1;
        bool section_open = true;
        bool above = false;
        nkx::ui::splitter_state split;
        nkx::ui::scrollbar_state bar;
        bar.set_range(0, 50, 10, 5);
        struct nk_rect gap{}, second_pane{}; // gap: the first pane, then the gap after it
        const std::vector<std::string> labels{"General", "Display"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Below", nk_rect(0, 0, 400, 500), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::tab_bar(ui, "tabs", tab, labels);
                nkx_ui_list(ui, "files", 3, {.height = 90, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                selection = nkx::ui::list_state_of(ui, "files").selection;
                sort = nkx::ui::list_state_of(ui, "files").sort_column;
                nkx_ui_tree(ui, "tree", tree, {.height = 80, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "leafy", {.leaf = true}) {}
                }
                nkx_ui_property_grid(ui, "props", {.height = 80, .name_ratio = 0.4f, .row_height = 24}) {
                    section_open = false;
                    nkx_ui_property_section(ui, "Section") { section_open = true; }
                }
                nkx_ui_splitter(ui, "split", split, {.direction = nkx::ui::split::horizontal, .height = 60, .gap = 10}) {
                    nkx_ui_pane(ui) { gap = nk_window_get_content_region(ui.native()); }
                    nkx_ui_pane(ui) { second_pane = nk_window_get_content_region(ui.native()); }
                }
                nkx::ui::scrollbar(ui, bar, nk_rect(380, 20, 16, 200));
            }
            if (above) {
                nkx_window(ui, "Above", nk_rect(0, 0, 400, 500), nkx::window_flags::no_scrollbar) {}
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto display = f.where("Display");
        const auto header = f.where("Name");
        const auto row = f.where("row1");
        const auto leaf = f.where("leafy");
        const auto section = f.where("Section");
        REQUIRE(display.has_value());
        REQUIRE(header.has_value());
        REQUIRE(row.has_value());
        REQUIRE(leaf.has_value());
        REQUIRE(section.has_value());
        REQUIRE(section_open);
        {
            // (the gap drags when uncovered)
            const struct nk_vec2 g = nk_vec2((gap.x + gap.w + second_pane.x) / 2, gap.y + 10);
            f.run(at(g), body);
            f.run(press_at(g), body);
            f.run(at(nk_vec2(g.x + 60, g.y)), body);
            f.run(release_at(nk_vec2(g.x + 60, g.y)), body);
            REQUIRE(split.ratio > 0.5f);
            split = {};
        }
        above = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        for (const struct nk_vec2 p : {*display, *header, *row, *leaf, *section, nk_vec2(388, 214)}) {
            click_at(f, p, body); // ... and the scroll bar's forward arrow
        }
        const struct nk_vec2 g = nk_vec2((gap.x + gap.w + second_pane.x) / 2, gap.y + 10); // the splitter's gap, dragged
        f.run(at(g), body);
        f.run(press_at(g), body);
        f.run(at(nk_vec2(g.x + 60, g.y)), body);
        f.run(release_at(nk_vec2(g.x + 60, g.y)), body);
        CHECK(tab == 0);
        CHECK(sort == -1);
        CHECK(selection.empty());
        CHECK(tree.selected.empty());
        CHECK(section_open);
        CHECK(bar.position() == 0);
        CHECK(split.ratio < 0); // never dragged
    }

    TEST_CASE("a scroll bar under its window's open core popup takes no press") {
        menu_frames f;
        nkx::ui::scrollbar_state bar;
        bar.set_range(0, 50, 10, 5);
        struct nk_rect header{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                // Built before the popup begins this frame (Nuklear then makes the window read-only only after)
                nkx::ui::scrollbar(ui, bar, nk_rect(50, 40, 16, 140));
                nkx_row(ui, 24, 1, 200.0f) {
                    header = nkx::next_widget_bounds(ui);
                    nkx_dropdown(ui, {200, 200}, "Pick") {
                        nkx_row(ui, 160, 1) { nkx::label(ui, "inside"); } // tall: a popup fits its content
                    }
                }
            }
        };
        const struct nk_vec2 arrow = nk_vec2(58, 174); // the forward arrow
        f.run(move(0, 0), body);
        click_at(f, arrow, body);
        REQUIRE(bar.position() == 5); // uncovered, it scrolls
        click_at(f, nk_vec2(header.x + 150, header.y + 5), body); // opens it
        REQUIRE(f.where("inside").has_value());
        click_at(f, arrow, body);
        REQUIRE(f.where("inside").has_value()); // the press was in it
        CHECK(bar.position() == 5);
    }

    TEST_CASE("focus set from code gives its window the keyboard: Tab moves on within it (§17.2)") {
        menu_frames f;
        bool go = false, second = false, now = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go = nkx::ui::button(ui, "Go") || go; }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "First"); }
                nkx_row(ui, 28, 1) { second = nkx::ui::button(ui, "Second") || second; }
                if (now) {
                    nkx::ui::set_focus(ui, "First");
                    now = false;
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body); // A has the keyboard
        hit_key(*f.ui, K::tab);              // Go
        f.run(move(0, 0), body);
        now = true;
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::tab); // Second, in B
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(second);
        CHECK_FALSE(go);
    }

    TEST_CASE("a click focuses a button that isn't a Tab stop; a label clicked takes no focus (§17.3)") {
        menu_frames f;
        int prev = 0, plain = 0;
        struct nk_rect plain_bounds{}, label_bounds{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { prev += nkx::ui::button(ui, "Prev") ? 1 : 0; }
                nkx_row(ui, 28, 1) {
                    plain_bounds = nkx::next_widget_bounds(ui);
                    plain += nkx::ui::button(ui, "Plain", {.tab_stop = false}) ? 1 : 0;
                }
                nkx_row(ui, 28, 1) {
                    label_bounds = nkx::next_widget_bounds(ui);
                    nkx::ui::label(ui, "A label");
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(150, 150), body);
        hit_key(*f.ui, K::tab); // Prev
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(plain_bounds.x + 10, plain_bounds.y + 5), body);
        REQUIRE(plain == 1);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(plain == 2); // the click focused it
        CHECK(prev == 0);
        click_at(f, nk_vec2(label_bounds.x + 10, label_bounds.y + 5), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(plain == 3); // still on Plain: the label took no focus
    }

    TEST_CASE("a single-selection list keeps one row selected on Ctrl+click and Shift+click (§17.4)") {
        menu_frames f;
        std::vector<int> selection;
        bool multi = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, multi ? "many" : "one", 4, {.height = 150, .columns = {{"Name", 0}}, .multi = multi}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                selection = nkx::ui::list_state_of(ui, multi ? "many" : "one").selection;
            }
        };
        const auto click_with = [&](const char* row, nk_keys key) {
            const auto p = f.where(row);
            REQUIRE(p.has_value());
            const int x = static_cast<int>(p->x), y = static_cast<int>(p->y);
            f.run([&](nk_context* c) { nk_input_motion(c, x, y); }, body);
            f.run([&](nk_context* c) {
                nk_input_key(c, key, nk_true);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            }, body);
            f.run([&](nk_context* c) {
                nk_input_key(c, key, nk_false);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false);
            }, body);
            f.run(move(0, 0), body);
        };
        for (const bool m : {false, true}) {
            CAPTURE(m);
            multi = m;
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            click_with("row0", NK_KEY_NONE);
            click_with("row2", NK_KEY_CTRL);
            CHECK(selection.size() == (m ? 2U : 1U));
            click_with("row3", NK_KEY_SHIFT);
            CHECK(selection.size() == (m ? 2U : 1U)); // a range from row2 to row3 when multi
            CHECK(selection.back() == 3);
        }
    }

    TEST_CASE("a menu bar title and a context menu's trigger under a window above open nothing (§17.1)") {
        menu_frames f;
        bool above = false, file = false, context = false;
        struct nk_rect trigger{};
        const auto body = [&](nkx::ui::context& ui) {
            file = context = false;
            nkx_window(ui, "Below", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") {
                        file = true;
                        (void)nkx::ui::menu_item(ui, "&Open");
                    }
                }
                nkx_row(ui, 28, 1) {
                    trigger = nkx::next_widget_bounds(ui);
                    nkx::label(ui, "row");
                }
                nkx_ui_context_menu(ui, "row", trigger) {
                    context = true;
                    (void)nkx::ui::menu_item(ui, "&Copy");
                }
            }
            if (above) {
                nkx_window(ui, "Above", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto title = f.where("File");
        REQUIRE(title.has_value());
        const struct nk_vec2 row = nk_vec2(trigger.x + 10, trigger.y + 5);
        const auto right_click = [&](struct nk_vec2 p) {
            f.run(at(p), body);
            f.run(button(NK_BUTTON_RIGHT, p.x, p.y, true), body);
            f.run(button(NK_BUTTON_RIGHT, p.x, p.y, false), body);
            f.run(move(p.x, p.y), body);
        };
        // Uncovered, both open
        click_at(f, *title, body);
        f.run(move(0, 0), body);
        REQUIRE(file);
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(file);
        right_click(row);
        REQUIRE(context);
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(context);
        // Covered, neither does
        above = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, *title, body);
        f.run(move(0, 0), body);
        CHECK_FALSE(file);
        right_click(row);
        CHECK_FALSE(context);
    }

    TEST_CASE("tabs and list rows under their window's open core popup take no click (§17.1)") {
        menu_frames f;
        int tab = 0;
        std::vector<int> selection;
        struct nk_rect header{};
        const std::vector<std::string> labels{"General", "Display"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 1, 380.0f) {
                    header = nkx::next_widget_bounds(ui);
                    nkx_dropdown(ui, {380, 300}, "Pick") {
                        nkx_row(ui, 260, 1) { nkx::label(ui, "inside"); }
                    }
                }
                // Under the popup's list (these don't test Nuklear's read-only flag: the hit test is theirs)
                (void)nkx::ui::tab_bar(ui, "tabs", tab, labels);
                nkx_ui_list(ui, "files", 3, {.height = 90, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                selection = nkx::ui::list_state_of(ui, "files").selection;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto display = f.where("Display");
        const auto row = f.where("row1");
        REQUIRE(display.has_value());
        REQUIRE(row.has_value());
        click_at(f, nk_vec2(header.x + 300, header.y + 5), body);
        REQUIRE(f.where("inside").has_value());
        for (const struct nk_vec2 p : {*display, *row}) {
            click_at(f, p, body);
            REQUIRE(f.where("inside").has_value()); // the presses were in it
        }
        CHECK(tab == 0);
        CHECK(selection.empty());
    }

    TEST_CASE("a thumb dragged under an on-top bar keeps following the mouse it captured (§17.1)") {
        menu_frames f;
        nkx::ui::window_state state; // 40, 40, 320 x 240
        nkx::ui::scrollbar_state bar;
        bar.set_range(0, 100, 10, 1);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", state) { nkx::ui::scrollbar(ui, bar, nk_rect(300, 80, 16, 150)); }
            nkx_ui_bar(ui, "Taskbar", nk_rect(0, 200, 400, 60)) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const float thumb = bar.view(nk_rect(300, 80, 16, 150), nkx::ui::current_scrollbar_metrics(*f.ui)).thumb.y;
        const struct nk_vec2 grab = nk_vec2(308, thumb + 3);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(308, thumb + 60)), body); // uncovered
        const int uncovered = bar.position();
        REQUIRE(uncovered > 0);
        f.run(at(nk_vec2(308, thumb + 110)), body); // under the bar
        CHECK(bar.position() > uncovered);
        f.run(release_at(nk_vec2(308, thumb + 110)), body);
        CHECK(bar.position() > uncovered);
    }

    TEST_CASE("Nuklear's own scroll bar dragged under an on-top bar keeps its drag (§17.1)") {
        menu_frames f;
        nkx::ui::window_state state;
        state.bounds = nk_rect(40, 40, 320, 300);
        float scroll_y = 0;
        struct nk_rect group{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", state) {
                nk_layout_row_dynamic(ui.native(), 200, 1);
                group = nkx::next_widget_bounds(ui);
                if (nk_group_begin(ui.native(), "g", 0) != 0) {
                    for (int i = 0; i < 40; ++i) {
                        nk_layout_row_dynamic(ui.native(), 20, 1);
                        nk_label(ui.native(), "line", NK_TEXT_LEFT);
                    }
                    nk_group_end(ui.native());
                }
                nk_uint x = 0, y = 0;
                nk_group_get_scroll(ui.native(), "g", &x, &y);
                scroll_y = static_cast<float>(y);
            }
            nkx_ui_bar(ui, "Taskbar", nk_rect(0, 150, 400, 190)) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // The group's scroll bar runs down its right edge; its thumb starts at the top
        const float sx = group.x + group.w - 4;
        const struct nk_vec2 grab = nk_vec2(sx, group.y + 6);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        REQUIRE(group.y + 60 < 150);
        f.run(at(nk_vec2(sx, group.y + 60)), body); // uncovered
        const float uncovered = scroll_y;
        REQUIRE(uncovered > 0);
        for (float y = group.y + 80; y <= group.y + 170; y += 10) { // down under the bar
            f.run(at(nk_vec2(sx, y)), body);
        }
        CHECK(scroll_y > uncovered + 300); // it went on under the bar
        f.run(release_at(nk_vec2(sx, group.y + 170)), body);
    }

    TEST_CASE("a context menu's trigger under its window's open core popup opens nothing (§17.1)") {
        menu_frames f;
        bool context = false;
        struct nk_rect header{}, trigger{};
        const auto body = [&](nkx::ui::context& ui) {
            context = false;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 1, 380.0f) {
                    header = nkx::next_widget_bounds(ui);
                    nkx_dropdown(ui, {380, 300}, "Pick") { nkx_row(ui, 260, 1) { nkx::label(ui, "inside"); } }
                }
                nkx_row(ui, 100, 1) {
                    trigger = nkx::next_widget_bounds(ui);
                    nkx::label(ui, "area");
                }
                nkx_ui_context_menu(ui, "area", trigger) {
                    context = true;
                    (void)nkx::ui::menu_item(ui, "&Copy");
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(header.x + 300, header.y + 5), body);
        REQUIRE(f.where("inside").has_value());
        const struct nk_vec2 p = nk_vec2(trigger.x + 20, trigger.y + 20);
        f.run(at(p), body);
        f.run(button(NK_BUTTON_RIGHT, p.x, p.y, true), body);
        f.run(button(NK_BUTTON_RIGHT, p.x, p.y, false), body);
        f.run(move(p.x, p.y), body);
        CHECK_FALSE(context);
    }

    TEST_CASE("set_focus under a modal leaves the modal its focus; its window gets it back after (§17.2)") {
        menu_frames f;
        two_windows w;
        bool open = false, inside = false, now = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { w.go = nkx::ui::button(ui, "Go") || w.go; }
                if (now) {
                    nkx::ui::set_focus(ui, "Go");
                    now = false;
                }
            }
            nkx_ui_modal(ui, "Modal", open, {.size = {240, 160}}) {
                nkx_row(ui, 30, 1) { inside = nkx::ui::button(ui, "Inside") || inside; }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        now = true;
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(inside); // the modal kept the focus
        CHECK_FALSE(w.go);
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(w.go); // A got the widget set from code
    }

    TEST_CASE("set_focus in a window under another raises it: Nuklear's typing goes there too (§17.2)") {
        menu_frames f;
        bool now = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "B", nk_rect(100, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "First"); }
                if (now) {
                    nkx::ui::set_focus(ui, "First");
                    now = false;
                }
            }
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {}
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(50, 150), body); // A, on top
        REQUIRE(f.ctx.active != nullptr);
        REQUIRE(std::string(f.ctx.active->name_string) == "A");
        now = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(f.ctx.active != nullptr);
        CHECK(std::string(f.ctx.active->name_string) == "B");
    }

    TEST_CASE("a button with focus_on_click false leaves the focus where it was (§17.3)") {
        menu_frames f;
        int prev = 0, tool = 0;
        struct nk_rect tool_bounds{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { prev += nkx::ui::button(ui, "Prev") ? 1 : 0; }
                nkx_row(ui, 28, 1) {
                    tool_bounds = nkx::next_widget_bounds(ui);
                    tool += nkx::ui::button(ui, "Tool", {.tab_stop = false, .focus_on_click = false}) ? 1 : 0;
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(150, 150), body);
        hit_key(*f.ui, K::tab); // Prev
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(tool_bounds.x + 10, tool_bounds.y + 5), body);
        REQUIRE(tool == 1);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(prev == 1);
        CHECK(tool == 1);
    }

    TEST_CASE("a single-selection list cuts a selection of several rows made elsewhere to one (§17.4)") {
        menu_frames f;
        nkx::ui::list_state rows;
        rows.selection = {0, 2};
        rows.focus_row = 2;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "one", rows, 4, {.height = 150, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK(rows.selection == std::vector<int>{2});
    }

    TEST_CASE("an icon dropped under an on-top bar reports where it was let go (§17.5)") {
        menu_frames f;
        nkx::ui::window_state state; // 40, 40, 320 x 240
        nkx::ui::icon_view_state icons;
        std::vector<nkx::ui::icon_item> items{{.title = "A", .position = nk_vec2(10, 10)}};
        std::optional<std::pair<int, struct nk_vec2>> moved;
        struct nk_rect icon{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", state) {
                const struct nk_rect client = nk_window_get_content_region(ui.native());
                nkx::ui::icon_view(ui, "icons", icons, items, client,
                                                   {.arrangement = nkx::ui::icon_arrangement::positioned,
                                                    .icon_offset = {0, 0}, .movable = true, .scrollbars = false});
                const nkx::ui::icon_view_events ev = icons;
                if (ev.moved) moved = ev.moved;
                icon = icons.icon_rect(0);
            }
            nkx_ui_bar(ui, "Taskbar", nk_rect(0, 200, 400, 100)) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 grab = nk_vec2(icon.x + 4, icon.y + 4);
        REQUIRE(grab.y < 200);
        const struct nk_vec2 drop = nk_vec2(grab.x + 25, 230); // under the bar
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 10, grab.y + 40)), body);
        f.run(at(drop), body);
        f.run(release_at(drop), body);
        f.run(move(0, 0), body);
        REQUIRE(moved.has_value());
        CHECK(moved->second.x == doctest::Approx(25));
        CHECK(moved->second.y == doctest::Approx(drop.y - grab.y));
    }

    TEST_CASE("set_focus again in a window another came up over activates it again (§17.5)") {
        menu_frames f;
        int now = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Go"); }
                if (now == 1) {
                    nkx::ui::set_focus(ui, "Go");
                    now = 0;
                }
            }
            nkx_window(ui, "B", nk_rect(100, 0, 200, 200), nkx::window_flags::no_scrollbar) {}
            if (now == 2) {
                nk_window_set_focus(ui.native(), "B"); // B comes up over A, from code
                now = 0;
            }
        };
        f.run(move(0, 0), body);
        now = 1;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(std::string(f.ctx.active->name_string) == "A");
        now = 2;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(std::string(f.ctx.active->name_string) == "B");
        now = 1;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(std::string(f.ctx.active->name_string) == "A");
    }

    TEST_CASE("a menu_at declared in a core popup opens on a press in it (§17.5)") {
        menu_frames f;
        bool open_menu = false;
        const auto body = [&](nkx::ui::context& ui) {
            open_menu = false;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(20, 40, 200, 150)) != 0) {
                    nkx_ui_menu_at(ui, "Here", nk_rect(60, 90, 80, 30)) {
                        open_menu = true;
                        (void)nkx::ui::menu_item(ui, "&Item");
                    }
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 105), body);
        f.run(move(100, 105), body);
        CHECK(open_menu);
    }

    TEST_CASE("after a drag, a click within one frame on a bar over the window presses nothing under it (§17.5)") {
        menu_frames f;
        nkx::ui::window_state state; // 40, 40, 320 x 240
        bool under = false;
        struct nk_rect button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", state) {
                nk_layout_row_dynamic(ui.native(), 150, 1);
                nk_label(ui.native(), "", NK_TEXT_LEFT);
                nk_layout_row_dynamic(ui.native(), 28, 1);
                button = nkx::next_widget_bounds(ui);
                under = nkx::button(ui, "Under") || under;
            }
            nkx_ui_bar(ui, "Taskbar", nk_rect(0, 200, 400, 100)) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(button.y > 200); // under the bar
        const struct nk_vec2 p = nk_vec2(100, 120); // in F, uncovered
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(at(nk_vec2(110, 130)), body);
        f.run(release_at(nk_vec2(110, 130)), body);
        const struct nk_vec2 tap = nk_vec2(button.x + 10, button.y + 5);
        f.run([&](nk_context* c) { // a tap: press and release in one frame
            nk_input_motion(c, static_cast<int>(tap.x), static_cast<int>(tap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(tap.x), static_cast<int>(tap.y), nk_true);
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(tap.x), static_cast<int>(tap.y), nk_false);
        }, body);
        f.run(move(0, 0), body);
        CHECK_FALSE(under);
    }

    TEST_CASE("a menu_at declared in a core popup doesn't open where it reaches out of the popup (§17.5)") {
        menu_frames f;
        bool open_menu = false;
        const auto body = [&](nkx::ui::context& ui) {
            open_menu = false;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(20, 40, 200, 150)) != 0) {
                    nkx_ui_menu_at(ui, "Here", nk_rect(150, 90, 200, 30)) { // past the popup's right edge
                        open_menu = true;
                        (void)nkx::ui::menu_item(ui, "&Item");
                    }
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(300, 105), body); // on the window, outside the popup
        f.run(move(300, 105), body);
        CHECK_FALSE(open_menu);
    }

    TEST_CASE("set_focus every frame doesn't take Nuklear's active window back from a hovered window beside (§17.5)") {
        menu_frames f;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "C", nk_rect(250, 0, 200, 200), nkx::window_flags::no_scrollbar) {}
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Go"); }
                nkx::ui::set_focus(ui, "Go"); // as the win95 folder window does while active
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(100, 150), body);
        for (int i = 0; i < 4; ++i) {
            f.run(move(300, 100), body); // resting over C, which overlaps nothing: Nuklear makes it active
        }
        REQUIRE(f.ctx.active != nullptr);
        CHECK(std::string(f.ctx.active->name_string) == "C");
    }

    TEST_CASE("a modal opened during an icon drag cancels it: no move is reported (§17.6)") {
        menu_frames f;
        nkx::ui::icon_view_state icons;
        std::vector<nkx::ui::icon_item> items{{.title = "A", .position = nk_vec2(10, 10)}};
        bool moved = false, open = false;
        struct nk_rect icon{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx::ui::icon_view(ui, "icons", icons, items, nk_rect(0, 0, 400, 300),
                                                   {.arrangement = nkx::ui::icon_arrangement::positioned,
                                                    .icon_offset = {0, 0}, .movable = true, .scrollbars = false});
                const nkx::ui::icon_view_events ev = icons;
                moved = moved || ev.moved.has_value();
                icon = icons.icon_rect(0);
            }
            nkx_ui_modal(ui, "Modal", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 grab = nk_vec2(icon.x + 4, icon.y + 4);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 30, grab.y + 30)), body);
        REQUIRE(icons.captured());
        open = true; // a modal comes up (a timer, a key), the button still held outside it
        f.run(at(nk_vec2(grab.x + 40, grab.y + 30)), body);
        f.run(at(nk_vec2(grab.x + 40, grab.y + 30)), body);
        f.run(release_at(nk_vec2(grab.x + 40, grab.y + 30)), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(moved);
        CHECK_FALSE(icons.captured());
    }

    TEST_CASE("an owner button focused under its window's open core popup takes no keys (§17.6)") {
        menu_frames f;
        bool open = false;
        int go = 0, other = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { go += nkx::ui::button(ui, "Go") ? 1 : 0; }
                nkx_row(ui, 28, 1) { other += nkx::ui::button(ui, "Other") ? 1 : 0; }
                if (open && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                           nk_rect(20, 100, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(150, 250), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        hit_key(*f.ui, K::tab); // neither: the window is held
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go == 0);
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go == 1); // the focus came back to it, where it was
        CHECK(other == 0);
    }

    TEST_CASE("set_focus on a text field of a window another came up over takes typing (§17.6)") {
        menu_frames f;
        int now = 0;
        std::string text;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "field", text); }
                if (now == 1) {
                    nkx::ui::set_focus(ui, "field");
                    now = 0;
                }
            }
            nkx_window(ui, "B", nk_rect(100, 0, 200, 200), nkx::window_flags::no_scrollbar) {}
            if (now == 2) {
                nk_window_set_focus(ui.native(), "B");
                now = 0;
            }
        };
        f.run(move(0, 0), body);
        now = 1;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        now = 2;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        now = 1;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "x");
    }

    TEST_CASE("a modal opened during a thumb drag cancels it: the position stays (§17.6)") {
        menu_frames f;
        nkx::ui::scrollbar_state bar;
        bar.set_range(0, 100, 10, 1);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx::ui::scrollbar(ui, bar, nk_rect(300, 20, 16, 200));
            }
            nkx_ui_modal(ui, "Modal", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        const float thumb = bar.view(nk_rect(300, 20, 16, 200), nkx::ui::current_scrollbar_metrics(*f.ui)).thumb.y;
        f.run(at(nk_vec2(308, thumb + 3)), body);
        f.run(press_at(nk_vec2(308, thumb + 3)), body);
        f.run(at(nk_vec2(308, thumb + 80)), body);
        REQUIRE(bar.position() > 0);
        open = true;
        f.run(at(nk_vec2(308, thumb + 90)), body); // (the modal blocks input from its second frame)
        const int reached = bar.position();
        f.run(at(nk_vec2(308, thumb + 120)), body);
        f.run(release_at(nk_vec2(308, thumb + 120)), body);
        CHECK(bar.position() == reached);
        CHECK_FALSE(bar.captured());
    }

    TEST_CASE("a focused list and a dialog's Enter take no keys while the window's core popup is open (§17.6)") {
        menu_frames f;
        bool open = false, popup = false;
        int answer = -1;
        nkx::ui::list_state rows;
        std::string text = "abc";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Dialog", open, {.size = {300, 260}}) {
                nkx_ui_list(ui, "files", rows, 3, {.height = 90, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "field", text); }
                answer = std::max(answer, nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}).value_or(-1));
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(0, 0, 100, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto row0 = f.where("row0");
        REQUIRE(row0.has_value());
        click_at(f, *row0, body); // the list has the focus, row 0 selected
        REQUIRE(rows.selection == std::vector<int>{0});
        popup = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::down);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::enter);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(rows.selection == std::vector<int>{0}); // Down didn't move it
        CHECK(answer < 0);                             // Enter didn't press OK
        popup = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::down);
        f.run(move(0, 0), body);
        CHECK(rows.selection == std::vector<int>{1}); // the focus stayed on the list
    }

    TEST_CASE("an icon drag the mouse takes over a modal opened meanwhile reports no move (§17.6)") {
        menu_frames f;
        nkx::ui::icon_view_state icons;
        std::vector<nkx::ui::icon_item> items{{.title = "A", .position = nk_vec2(10, 10)}};
        bool moved = false, open = false;
        struct nk_rect icon{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx::ui::icon_view(ui, "icons", icons, items, nk_rect(0, 0, 400, 300),
                                                   {.arrangement = nkx::ui::icon_arrangement::positioned,
                                                    .icon_offset = {0, 0}, .movable = true, .scrollbars = false});
                const nkx::ui::icon_view_events ev = icons;
                moved = moved || ev.moved.has_value();
                icon = icons.icon_rect(0);
            }
            nkx_ui_modal(ui, "Modal", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 grab = nk_vec2(icon.x + 4, icon.y + 4);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 30, grab.y + 30)), body);
        open = true;
        f.run(at(nk_vec2(grab.x + 30, grab.y + 30)), body);
        f.run(at(nk_vec2(200, 150)), body); // onto the modal (centred): the mouse isn't hidden there
        f.run(release_at(nk_vec2(200, 150)), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(moved);
    }

    TEST_CASE("the owner's menu takes no keys while its window's core popup is open (§17.7)") {
        menu_frames f;
        bool popup = false, opened = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { opened = nkx::ui::menu_item(ui, "&Open") || opened; }
                }
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(20, 100, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        const auto alt_f_enter = [&] {
            f.ui->key_event(K::character, true, {.shift = false, .ctrl = false, .alt = true}, U'F', 0);
            f.ui->key_event(K::character, false, {.shift = false, .ctrl = false, .alt = true}, U'F', 0);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            hit_key(*f.ui, K::enter);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.ui->key_escape();
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(200, 250), body);
        alt_f_enter();
        REQUIRE(opened); // without the popup, Alt+F and Enter open
        opened = false;
        popup = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        alt_f_enter();
        CHECK_FALSE(opened);
    }

    TEST_CASE("Nuklear's Enter (keys not fed) doesn't press an owner button under the core popup (§17.7)") {
        menu_frames f; // no toolkit key events: Enter falls back to Nuklear's
        bool popup = false;
        int go = 0;
        struct nk_rect button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    button = nkx::next_widget_bounds(ui);
                    go += nkx::ui::button(ui, "Go") ? 1 : 0;
                }
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(20, 100, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        const auto enter = [&] {
            f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_true); }, body);
            f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_false); }, body);
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(button.x + 10, button.y + 5), body); // focuses it
        REQUIRE(go == 1);
        popup = true;
        f.run(move(0, 0), body);
        enter();
        CHECK(go == 1);
        popup = false;
        f.run(move(0, 0), body);
        enter();
        CHECK(go == 2);
    }

    TEST_CASE("over an open core popup: a menu opened by mouse takes keys; Ctrl shortcuts work (§17.7)") {
        menu_frames f;
        bool opened = false, shortcut = false;
        struct nk_rect bar{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { opened = nkx::ui::menu_item(ui, "&Open") || opened; }
                }
                shortcut = nkx::ui::take_key(ui, "Ctrl+O") || shortcut;
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(20, 100, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(320, 250), body); // W has the keyboard (outside the popup, which stays: it is static)
        REQUIRE(f.where("inside").has_value());
        f.ui->key_event(K::character, true, {.shift = false, .ctrl = true, .alt = false}, U'O', 0);
        f.ui->key_event(K::character, false, {.shift = false, .ctrl = true, .alt = false}, U'O', 0);
        f.run(move(0, 0), body);
        CHECK(shortcut);
        const auto title = f.where("File");
        REQUIRE(title.has_value());
        click_at(f, *title, body); // the menu, opened by mouse, is on top of the popup
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::down);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::enter);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(opened);
        (void)bar;
    }

    TEST_CASE("Escape doesn't cancel a dialog behind its open core popup (§17.7)") {
        menu_frames f;
        bool open = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Dialog", open, {.size = {300, 200}}) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "OK"); }
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(0, 40, 100, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit_key(*f.ui, K::escape);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(open);
    }

    TEST_CASE("the first frame after a modal comes up holds the keys by the modal's own core popup (§17.7)") {
        for (const bool popup_in_modal : {true, false}) {
            CAPTURE(popup_in_modal);
            menu_frames f;
            bool open = false, popup_shown = true;
            int ok = 0;
            const auto pop = [&](nkx::ui::context& ui) {
                if (popup_shown && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(0, 60, 100, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            };
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Under"); }
                    if (!popup_in_modal) {
                        pop(ui);
                    }
                }
                nkx_ui_modal(ui, "Modal", open, {.size = {240, 180}}) {
                    nkx_row(ui, 30, 1) { ok += nkx::ui::button(ui, "OK") ? 1 : 0; }
                    if (popup_in_modal) {
                        pop(ui);
                    }
                }
            };
            f.run(move(0, 0), body);
            click_at(f, nk_vec2(300, 250), body); // W has the keyboard
            open = true;
            f.run(move(0, 0), body); // the modal's first frame
            hit_key(*f.ui, K::space); // the first input frame after it came up
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            CHECK(ok == (popup_in_modal ? 0 : 1));
            if (popup_in_modal) {
                popup_shown = false; // without the popup, Space reaches OK: the hold was what kept it
                f.run(move(0, 0), body);
                f.run(move(0, 0), body);
                hit_key(*f.ui, K::space);
                f.run(move(0, 0), body);
                f.run(move(0, 0), body);
                CHECK(ok == 1);
            }
        }
    }

    TEST_CASE("Escape given by key_escape() doesn't cancel a dialog behind its open core popup (§17.7)") {
        menu_frames f;
        bool open = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Dialog", open, {.size = {300, 200}}) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "OK"); }
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(0, 40, 100, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(open);
    }

    TEST_CASE("held under its core popup, a window's button takes no Space even with a menu open on top (§17.8)") {
        menu_frames f;
        bool popup = false;
        int go = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
                nkx_row(ui, 28, 1) { go += nkx::ui::button(ui, "Go") ? 1 : 0; }
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(20, 120, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(320, 270), body);
        hit_key(*f.ui, K::tab); // Go
        f.run(move(0, 0), body);
        popup = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto title = f.where("File");
        REQUIRE(title.has_value());
        click_at(f, *title, body); // File, opened by the mouse over the core popup
        f.run(move(0, 0), body);
        REQUIRE(f.where("Open").has_value());
        hit_key(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go == 0);
    }

    TEST_CASE("held under its core popup, a focused list takes no Ctrl+End; the application's Ctrl keys still work (§17.8)") {
        menu_frames f;
        bool popup = false, shortcut = false;
        nkx::ui::list_state rows;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "files", rows, 3, {.height = 90, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                shortcut = nkx::ui::take_key(ui, "Ctrl+O") || shortcut;
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(20, 150, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto row0 = f.where("row0");
        REQUIRE(row0.has_value());
        click_at(f, *row0, body);
        REQUIRE(rows.selection == std::vector<int>{0});
        popup = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_event(K::end, true, {.shift = false, .ctrl = true, .alt = false});
        f.ui->key_event(K::end, false, {.shift = false, .ctrl = true, .alt = false});
        f.run(move(0, 0), body);
        CHECK(rows.selection == std::vector<int>{0});
        f.ui->key_event(K::character, true, {.shift = false, .ctrl = true, .alt = false}, U'O', 0);
        f.ui->key_event(K::character, false, {.shift = false, .ctrl = true, .alt = false}, U'O', 0);
        f.run(move(0, 0), body);
        CHECK(shortcut);
    }

    TEST_CASE("Enter under the window's open core popup doesn't reach a focused tree or icon view; closed, it does "
              "(§31.3)") {
        for (const bool tree : {true, false}) {
            CAPTURE(tree);
            menu_frames f;
            bool popup = false;
            nkx::ui::tree_state nodes;
            nkx::ui::icon_view_state icons;
            const std::vector<nkx::ui::icon_item> items{{.title = "I0"}, {.title = "I1"}};
            std::optional<int> activated_icon;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    if (tree) {
                        nkx_ui_tree(ui, "nodes", nodes, {.height = 120, .row_height = 20}) {
                            nkx_ui_tree_node(ui, "N0", {.leaf = true}) {}
                        }
                    } else {
                        nkx_row(ui, 120, 1) {
                            nkx::ui::icon_view(ui, "icons", icons, items, nkx::next_widget_bounds(ui),
                                                               {.cell = {80, 70}});
                            const nkx::ui::icon_view_events ev = icons;
                            if (ev.activated) {
                                activated_icon = ev.activated;
                            }
                        }
                    }
                    if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                                nk_rect(20, 150, 200, 100)) != 0) {
                        nk_layout_row_dynamic(ui.native(), 24, 1);
                        nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                        nk_popup_end(ui.native());
                    }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            const auto row = f.where(tree ? "N0" : "I0");
            REQUIRE(row.has_value());
            click_at(f, nk_vec2(row->x + 2, row->y + 2), body); // selects and focuses it
            popup = true;
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            hit_key(*f.ui, K::enter);
            f.run(move(0, 0), body);
            CHECK(nodes.activated.empty());
            CHECK_FALSE(activated_icon.has_value());
            popup = false;
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            hit_key(*f.ui, K::enter);
            f.run(move(0, 0), body);
            CHECK((tree ? !nodes.activated.empty() : activated_icon == 0));
        }
    }

    TEST_CASE("a text field held under its window's core popup keeps its caret: typing after it closes appends (§17.8)") {
        menu_frames f;
        bool popup = false, close = false;
        std::string text;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    field = nkx::next_widget_bounds(ui);
                    nkx::ui::edit(ui, "field", text);
                }
                if (popup && nk_popup_begin(ui.native(), NK_POPUP_STATIC, "pop", NK_WINDOW_NO_SCROLLBAR,
                                            nk_rect(20, 100, 200, 100)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 24, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    if (close) {
                        nk_popup_close(ui.native()); // Nuklear's way: from inside the popup
                        popup = close = false;
                    }
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(field.x + 10, field.y + 5), body);
        f.run([](nk_context* c) {
            nk_input_char(c, 'a');
            nk_input_char(c, 'b');
        }, body);
        f.run(move(0, 0), body);
        REQUIRE(text == "ab");
        popup = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        close = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(f.where("inside").has_value());
        f.run([](nk_context* c) { nk_input_char(c, 'c'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "abc"); // not "c": the text wasn't selected anew
    }

    TEST_CASE("Escape doesn't close an application popup held under its own core popup (§17.8)") {
        menu_frames f;
        two_windows w;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_popup(ui, "p", {200, 160}) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "One"); }
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "core", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(0, 40, 150, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {300, 250, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(f.where("One").has_value());
        hit_key(*f.ui, K::escape);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("One").has_value());
    }

    TEST_CASE("held under its blocking core popup, a click elsewhere in the window opens no combo box (§17.8)") {
        menu_frames f;
        int kind = 0;
        const std::vector<std::string> kinds{"Window", "Dialog"};
        struct nk_rect box{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    box = nkx::next_widget_bounds(ui);
                    nkx::ui::combo_box(ui, "kind", kind, kinds);
                }
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "core", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(20, 150, 150, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_at(f, nk_vec2(box.x + 20, box.y + 5), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.where("Dialog").has_value()); // the list didn't drop
    }

    TEST_CASE("held under its core popup: no Ctrl+Tab on a tab bar, no plain-letter mnemonic in a modal (§17.8)") {
        menu_frames f;
        bool open = true;
        int tab = 0, apply = 0;
        const std::vector<std::string> labels{"General", "Display"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Dialog", open, {.size = {300, 220}}) {
                (void)nkx::ui::tab_bar(ui, "tabs", tab, labels);
                nkx_row(ui, 28, 1) { apply += nkx::ui::button(ui, "&Apply") ? 1 : 0; }
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "core", NK_WINDOW_NO_SCROLLBAR,
                                   nk_rect(0, 100, 150, 60)) != 0) {
                    nk_layout_row_dynamic(ui.native(), 20, 1);
                    nk_label(ui.native(), "inside", NK_TEXT_LEFT);
                    nk_popup_end(ui.native());
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_event(K::tab, true, {.shift = false, .ctrl = true, .alt = false});
        f.ui->key_event(K::tab, false, {.shift = false, .ctrl = true, .alt = false});
        f.ui->key_event(K::character, true, {}, U'A', 0);
        f.ui->key_event(K::character, false, {}, U'A', 0);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(tab == 0);
        CHECK(apply == 0);
    }

    TEST_CASE("a window a modal blocks takes no shortcut; the modal and the frame's top level do (§21.5)") {
        menu_frames f;
        bool open = false, in_window = false, top_level = false, in_modal = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Main", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                in_window = nkx::ui::take_key(ui, "Ctrl+S") || in_window; // built before the modal
            }
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {
                in_modal = nkx::ui::take_key(ui, "Ctrl+M") || in_modal;
            }
            top_level = nkx::ui::take_key(ui, "Ctrl+Q") || top_level;
        };
        const auto press_keys = [&](char32_t c) {
            f.ui->key_event(K::character, true, {.shift = false, .ctrl = true, .alt = false}, c, 0);
            f.ui->key_event(K::character, false, {.shift = false, .ctrl = true, .alt = false}, c, 0);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        press_keys(U'S');
        REQUIRE(in_window); // without a modal, the window's shortcut works
        in_window = false;
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        press_keys(U'S');
        press_keys(U'M');
        press_keys(U'Q');
        CHECK_FALSE(in_window);
        CHECK(in_modal);
        CHECK(top_level);
    }

    TEST_CASE("under a modal, a window's take_key, take_char and next_key take nothing; a popup opened over the modal "
              "gets keys, one opened before it is closed (§21.5, §31.1)") {
        menu_frames f;
        bool open = false;
        bool key_taken = false, char_taken = false, next_taken = false, early = false, late = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Main", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                key_taken = nkx::ui::take_key(ui, K::f5) || key_taken;
                char_taken = nkx::ui::take_char(ui, U'q') || char_taken;
                next_taken = nkx::ui::next_key(ui).has_value() || next_taken;
            }
            nkx_ui_popup(ui, "early", {80, 60}) { early = nkx::ui::take_key(ui, K::f6) || early; }
            nkx_ui_popup(ui, "late", {80, 60}) { late = nkx::ui::take_key(ui, K::f7) || late; }
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "early", {300, 20, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_popup_open(*f.ui, "early"));
        nkx::ui::open_popup(*f.ui, "late", {300, 200, 10, 10}); // over the modal
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto press = [&](K k) {
            hit_key(*f.ui, k);
            f.run(move(0, 0), body);
        };
        press(K::f5);
        press(K::f6);
        press(K::f7);
        f.ui->key_event(K::character, true, {}, U'q', 0);
        f.ui->key_event(K::character, false, {}, U'q', 0);
        f.run(move(0, 0), body);
        CHECK_FALSE(key_taken);
        CHECK_FALSE(char_taken);
        CHECK_FALSE(next_taken);
        CHECK_FALSE(early);
        CHECK(late);
    }

    TEST_CASE("a popup open when a modal comes up closes: Escape and the first click are the modal's; one opened in "
              "the modal closes with it (§31.1)") {
        menu_frames f;
        bool open = false, in_popup = false, in_modal = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "Main", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
            nkx_ui_popup(ui, "p", {80, 60}) {
                nkx_row(ui, 28, 1) { in_popup = nkx::ui::button(ui, "P") || in_popup; }
            }
            nkx_ui_modal(ui, "M", open, {.size = {160, 100}}) {
                nkx_row(ui, 28, 1) { in_modal = nkx::ui::button(ui, "In") || in_modal; }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {300, 20, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_popup_open(*f.ui, "p"));
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_popup_open(*f.ui, "p"));
        const auto in = f.where("In");
        REQUIRE(in.has_value());
        click_at(f, nk_vec2(in->x + 4, in->y + 4), body);
        CHECK(in_modal);
        CHECK_FALSE(in_popup);
        // Opened in the modal: it stays while the modal is shown; Escape closes it first, then the modal
        nkx::ui::open_popup(*f.ui, "p", {20, 20, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_popup_open(*f.ui, "p"));
        hit_key(*f.ui, K::escape);
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_popup_open(*f.ui, "p"));
        CHECK(open);
        hit_key(*f.ui, K::escape);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(open);
        // ... and one opened in the modal closes when the modal does
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {20, 20, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_popup_open(*f.ui, "p"));
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_popup_open(*f.ui, "p"));
        // Opened between frames right after the frame the modal was gone in: it stays
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        open = false;
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "p", {20, 20, 10, 10});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_popup_open(*f.ui, "p"));
    }
}
