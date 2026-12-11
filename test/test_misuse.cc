/**
 * @file test_misuse.cc
 * @brief Misuse in a Release build: every widget built outside a window, or given what it can't use, does nothing
 * and returns its empty result (inside a window its cell is left empty). Built with NDEBUG (no debug traps), the
 * library too.
 */

#include <doctest/doctest.h>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <array>
#include <span>
#include <string>
#include <vector>

#include "ui_frames.hh"

#ifndef NDEBUG
#error "test_misuse.cc is built with NDEBUG: the debug checks trap on what it tests"
#endif

using namespace ui_test;

namespace misuse_test {
    /// Two choices with one value: a list by position can't tell them apart.
    enum class stance { hold, attack };

    constexpr std::array<nkx::combo_choice<stance>, 3> choices(nkx::choices_for<stance>) {
        return {{{stance::hold, "Hold"}, {stance::hold, "Wait"}, {stance::attack, "Attack"}}};
    }
}

namespace {
    /// Runs `body` at the frame's top level (outside every window) with the mouse pressed on (20, 20), twice
    template<typename Body>
    void outside(Body&& body) {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 400, 300));
        f.run(press(20, 20), body);
        f.run(release(20, 20), body);
    }

    [[nodiscard]] bool empty(const nkx::rect& r) { return r.w == 0 && r.h == 0; }
}

TEST_SUITE("misuse") {
    TEST_CASE("the toolkit's controls outside a window: nothing done, the empty result") {
        outside([](nkx::ui::context& ui) {
            bool b = false;
            int i = 0;
            std::string s = "x";
            const auto clicked = nkx::ui::button(ui, "OK");
            CHECK_FALSE(clicked);
            CHECK(empty(clicked.bounds));
            CHECK_FALSE(nkx::ui::checkbox(ui, "C", b));
            CHECK_FALSE(b);
            CHECK_FALSE(nkx::ui::radio(ui, "R", i, 1));
            CHECK(i == 0);
            CHECK_FALSE(nkx::ui::edit(ui, "e", s).changed);
            CHECK(s == "x");
            CHECK_FALSE(nkx::ui::edit_combo(ui, "ec", s, {"a", "b"}));
            CHECK_FALSE(nkx::ui::combo_box(ui, "cb", i, {"a", "b"}));
            CHECK(empty(nkx::ui::label(ui, "L").bounds));
            CHECK_FALSE(nkx::ui::tool_button(ui, "T"));
            nkx::ui::tool_separator(ui);
            nkx::ui::status_section(ui, "S");
            CHECK_FALSE(nkx::ui::tab_bar(ui, "tabs", i, {"a", "b"}));
            nkx::ui::press_state press;
            CHECK_FALSE(nkx::ui::press_area(ui, press, {0, 0, 100, 100}));
            CHECK_FALSE(nkx::ui::press_in(ui, {0, 0, 100, 100}));
            nkx::ui::scrollbar_state bar;
            CHECK_FALSE(nkx::ui::scrollbar(ui, bar, {0, 0, 16, 100}));
            CHECK_FALSE(nkx::ui::focusable(ui, "f", {0, 0, 10, 10}).focused);
            CHECK_FALSE(nkx::ui::dialog_buttons(ui, {"OK"}).has_value());
            CHECK_FALSE(nkx::ui::dialog_enter(ui));
            CHECK_FALSE(nkx::ui::menu_item(ui, "I"));
            CHECK_FALSE(nkx::ui::menu_check(ui, "C", b));
            CHECK_FALSE(nkx::ui::menu_radio(ui, "R", i, 1));
            nkx::ui::menu_separator(ui);
            nkx::ui::icon_view_state icons;
            const std::vector<nkx::ui::icon_item> items{{.title = "a"}};
            nkx::ui::icon_view(ui, "iv", icons, items, {0, 0, 100, 100});
            CHECK_FALSE(icons.activated);
            CHECK(nkx::ui::list_row(ui, 0, {"a"}).bounds.w == 0);
            CHECK_FALSE(nkx::ui::property_row(ui, "p", s));
            CHECK_FALSE(nkx::ui::property_row(ui, "p", b));
            CHECK_FALSE(nkx::ui::property_row(ui, "p", i, nkx::ui::number_range<int>{0, 10, 1}));
            CHECK_FALSE(nkx::ui::property_row(ui, "p", i, {"a"}));
            CHECK(empty(nkx::ui::property_text(ui, "p", "t").bounds));
            nkx::ui::set_focus(ui, "f");
        });
    }

    TEST_CASE("the toolkit's scopes outside a window (or outside their container) don't open") {
        outside([](nkx::ui::context& ui) {
            std::vector<std::string> opened;
            nkx::ui::list_state list;
            nkx::ui::tree_state tree;
            nkx::ui::splitter_state split;
            nkx::ui::mdi_state mdi;
            nkx_ui_menu(ui, "&File") { opened.emplace_back("nkx_ui_menu"); }
            nkx_ui_submenu(ui, "&Sub") { opened.emplace_back("nkx_ui_submenu"); }
            nkx_ui_menu_at(ui, "m", {0, 0, 10, 10}) { opened.emplace_back("nkx_ui_menu_at"); }
            nkx_ui_context_menu(ui, "c", {0, 0, 100, 100}) { opened.emplace_back("nkx_ui_context_menu"); }
            nkx_ui_property_grid(ui, "g") { opened.emplace_back("nkx_ui_property_grid"); }
            nkx_ui_property_section(ui, "s") { opened.emplace_back("nkx_ui_property_section"); }
            nkx_ui_tree(ui, "t", tree) { opened.emplace_back("nkx_ui_tree"); }
            nkx_ui_tree_node(ui, "n") { opened.emplace_back("nkx_ui_tree_node"); }
            nkx_ui_pane(ui) { opened.emplace_back("nkx_ui_pane"); }
            nkx_ui_tab_page(ui, "tp") { opened.emplace_back("nkx_ui_tab_page"); }
            nkx_ui_list(ui, "l", list, 3) { opened.emplace_back("nkx_ui_list"); }
            nkx_ui_mdi(ui, "a", mdi) { opened.emplace_back("nkx_ui_mdi"); }
            nkx_ui_child(ui, "ch") { opened.emplace_back("nkx_ui_child"); }
            CHECK(opened.empty());
            for (const std::string& o : opened) {
                MESSAGE(o);
            }
            // The scopes whose body always runs: what they hold does nothing
            int bodies = 0;
            nkx_ui_menubar(ui) {
                ++bodies;
                nkx_ui_menu(ui, "&File") { opened.emplace_back("menu in a bar"); }
            }
            nkx_ui_splitter(ui, "sp", split) {
                ++bodies;
                nkx_ui_pane(ui) { opened.emplace_back("pane"); }
            }
            nkx_ui_status_bar(ui) {
                ++bodies;
                nkx::ui::status_section(ui, "S");
            }
            nkx_ui_toolbar(ui) {
                ++bodies;
                CHECK_FALSE(nkx::ui::tool_button(ui, "T"));
            }
            CHECK(bodies == 4);
            CHECK(opened.empty());
        });
    }

    TEST_CASE("core widgets outside a window: nothing done, the empty result") {
        outside([](nkx::ui::context& ui) {
            const nkx::context_ref ctx = ui.ref();
            bool b = false;
            int i = 0;
            float v = 0.5f;
            std::string s = "x";
            char buffer[8] = "abc";
            struct nk_colorf color{};
            const std::vector<float> values{1, 2};
            CHECK_FALSE(nkx::button(ctx, "B"));
            CHECK_FALSE(nkx::color_button(ctx, nk_rgb(1, 2, 3)));
            CHECK_FALSE(nkx::checkbox(ctx, b, "C"));
            CHECK_FALSE(nkx::radio(ctx, i, 1, "R"));
            CHECK_FALSE(nkx::selectable(ctx, b, "S"));
            CHECK_FALSE(nkx::slider(ctx, v, 0.0f, 1.0f, 0.1f));
            CHECK_FALSE(nkx::knob(ctx, v, 0.0f, 1.0f, 0.1f));
            CHECK_FALSE(nkx::property(ctx, "p", v, 0.0f, 1.0f, 0.1f));
            CHECK_FALSE(nkx::progress(ctx, i, 10));
            CHECK_FALSE(nkx::combo(ctx, i, {"a", "b"}));
            CHECK_FALSE(nkx::color_picker(ctx, color));
            CHECK_FALSE(nkx::chart(ctx, nkx::lines(values)).hovered);
            CHECK(nkx::label(ctx, "L").bounds.w == 0);
            CHECK(nkx::label_wrap(ctx, "W").bounds.w == 0);
            CHECK(nkx::image(ctx, nk_image_id(1)).bounds.w == 0);
            CHECK(nkx::rule(ctx).bounds.w == 0);
            CHECK_FALSE(nkx::edit(ctx, s).changed);
            CHECK_FALSE(nkx::edit(ctx, buffer).changed);
            CHECK_FALSE(nkx::menu_item(ctx, "M"));
            CHECK(nkx::next_widget_bounds(ctx).w == 0);
            CHECK(nkx::content_region(ctx).w == 0);
            CHECK(nkx::remaining_height(ctx) == 0);
            CHECK_FALSE(nkx::cell(ctx).visible);
            CHECK_FALSE(nkx::custom_widget(ctx).visible);
            nkx::spacing(ctx);
            nkx::tooltip(ctx, "T");
            CHECK_FALSE(nkx::clicked(ctx, {0, 0, 100, 100}));
            int disabled_bodies = 0;
            nkx_disabled(ctx, true) { ++disabled_bodies; }
            CHECK(disabled_bodies == 1);
            CHECK(v == 0.5f);
            CHECK(i == 0);
            CHECK_FALSE(b);
        });
    }

    TEST_CASE("core scopes outside a window don't open") {
        outside([](nkx::ui::context& ui) {
            const nkx::context_ref ctx = ui.ref();
            std::vector<std::string> opened;
            nkx_group(ctx, "g") { opened.emplace_back("group"); }
            nkx_menu(ctx, {100, 100}, "M") { opened.emplace_back("menu"); }
            bool shown = true;
            nkx_popup(ctx, shown, "p", {0, 0, 100, 100}) { opened.emplace_back("popup"); }
            nkx_context_menu(ctx, {100, 100}, {0, 0, 100, 100}) { opened.emplace_back("context menu"); }
            nkx_tooltip_panel(ctx, 100) { opened.emplace_back("tooltip"); }
            nkx_tree(ctx, nkx::tree_kind::node, "T") { opened.emplace_back("tree"); }
            nkx_dropdown(ctx, {100, 100}, "D") { opened.emplace_back("dropdown"); }
            CHECK(opened.empty());
            for (const std::string& o : opened) {
                MESSAGE(o);
            }
            // The scopes whose body always runs: what they hold does nothing
            int bodies = 0;
            nkx_row(ctx, 20, 1) {
                ++bodies;
                CHECK_FALSE(nkx::button(ctx, "in a row"));
            }
            nkx_grid(ctx, 20, 2) { ++bodies; }
            nkx_space(ctx, 100) {
                ++bodies;
                nkx_at(ctx, {0, 0, 10, 10}) { CHECK_FALSE(nkx::button(ctx, "at")); }
            }
            nkx_menubar(ctx) { ++bodies; }
            nkx_width(ctx, nkx::px(20)) { ++bodies; }
            nkx_min_row_height(ctx, 30) { ++bodies; }
            CHECK(bodies == 6);
        });
    }

    TEST_CASE("in a window, rows whose arguments can't be used lay out empty cells: their widgets draw and take "
              "nothing") {
        menu_frames f;
        int clicks = 0;
        std::vector<nkx::rect> cells;
        const auto body = [&](nkx::ui::context& ui) {
            cells.clear();
            nkx_window(ui.ref(), "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                const nkx::context_ref ctx = ui.ref();
                nkx_row(ctx, 30, 0) {
                    cells.push_back(nkx::next_widget_bounds(ctx));
                    clicks += nkx::button(ctx, "zero columns") ? 1 : 0;
                }
                nkx_row(ctx, -5.0f, 1) { clicks += nkx::button(ctx, "negative height") ? 1 : 0; }
                nkx_grid(ctx, 30, -1) { clicks += nkx::button(ctx, "negative columns") ? 1 : 0; }
                nkx_row(ctx, 30, nkx::px(-4)) { clicks += nkx::button(ctx, "negative px") ? 1 : 0; }
                nkx_row(ctx, 30, nkx::ratio(0.8f), nkx::ratio(0.8f)) { clicks += nkx::button(ctx, "ratios") ? 1 : 0; }
                nkx_space(ctx, 0) {
                    nkx_at(ctx, {0, 0, 100, 30}) { clicks += nkx::button(ctx, "no space") ? 1 : 0; }
                }
            }
        };
        for (const float y : {15.0f, 45.0f, 75.0f, 105.0f, 135.0f, 165.0f}) {
            f.run(press(20, y), body);
            f.run(release(20, y), body);
        }
        REQUIRE(cells.size() == 1);
        CHECK(cells[0].w == 0);
        CHECK(clicks == 0);
        for (const auto& t : f.texts) {
            CHECK(t.s.find(' ') == std::string::npos); // (no button's label drawn)
        }
    }

    TEST_CASE("toolkit misuse in a window: mdi insert while the area is built does nothing; a dialog index past its "
              "buttons is none") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state parent{.bounds = nk_rect(0, 0, 600, 400)};
        nkx::ui::mdi_state mdi;
        bool open = true;
        std::optional<int> answer;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    mdi.insert("A", {.bounds = nk_rect(0, 0, 100, 100)});
                }
            }
            nkx_ui_dialog(ui, "D", open, {.size = {300, 140}}) {
                if (const auto b = nkx::ui::dialog_buttons(ui, {"OK"}, {.default_index = 5, .cancel_index = 7})) {
                    answer = b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(mdi.order().empty());
        f.ui->key_escape(); // (no cancel button: the dialog's close takes it)
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(answer.has_value());
        CHECK_FALSE(open);
    }

    TEST_CASE("in a window, a widget given what it can't use takes its cell and leaves it empty") {
        menu_frames f;
        int selected = 5;
        int level = -3;
        char tiny[1] = {0};
        std::size_t length = 0;
        std::vector<float> after;
        nkx::widget_result combo{}, bar{};
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            after.clear();
            nkx_window(ui.ref(), "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                const nkx::context_ref ctx = ui.ref();
                nkx_row(ctx, 30, 2) {
                    combo = nkx::combo(ctx, selected, {"a", "b"});
                    after.push_back(nkx::next_widget_bounds(ctx).x);
                    (void)nkx::button(ctx, "next");
                }
                nkx_row(ctx, 30, 2) {
                    bar = nkx::progress(ctx, {.editable = true}, level, 10);
                    after.push_back(nkx::next_widget_bounds(ctx).x);
                    (void)nkx::button(ctx, "next");
                }
                nkx_row(ctx, 30, 2) {
                    field = nkx::edit(ctx, std::span<char>(tiny), length);
                    after.push_back(nkx::next_widget_bounds(ctx).x);
                    (void)nkx::button(ctx, "next");
                }
            }
        };
        for (const float y : {15.0f, 50.0f, 85.0f}) {
            f.run(press(20, y), body);
            f.run(release(20, y), body);
        }
        CHECK(selected == 5);
        CHECK(level == -3);
        CHECK_FALSE(combo.changed);
        CHECK_FALSE(bar.changed);
        CHECK_FALSE(field.changed);
        CHECK(combo.bounds.w == 0); // (the empty result: nothing built)
        CHECK(bar.bounds.w == 0);
        CHECK(field.bounds.w == 0);
        REQUIRE(after.size() == 3);
        for (const float x : after) {
            CHECK(x > 100); // (the second column: the first cell was taken)
        }
    }

    TEST_CASE("in a window, a row that can't be used keeps its line: its widgets on one line as tall as asked; a "
              "password field with lines and an empty chart take their cells") {
        menu_frames f;
        float before = 0, after = 0, spacing = 0;
        std::vector<float> second;
        const std::vector<float> none;
        std::string secret = "s";
        const auto body = [&](nkx::ui::context& ui) {
            second.clear();
            nkx_window(ui.ref(), "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                const nkx::context_ref ctx = ui.ref();
                spacing = ctx.native()->style.window.spacing.y;
                nkx_row(ctx, 30, 1) { before = nkx::next_widget_bounds(ctx).y; nkx::spacing(ctx); }
                nkx_row(ctx, 40, nkx::ratio(0.8f), nkx::ratio(0.8f), nkx::ratio(0.8f)) {
                    for (int i = 0; i < 3; ++i) {
                        (void)nkx::button(ctx, "b");
                    }
                }
                nkx_row(ctx, 30, 2) {
                    (void)nkx::edit(ctx, {.flags = nkx::edit_box, .password = true}, secret);
                    second.push_back(nkx::next_widget_bounds(ctx).x);
                    nkx::spacing(ctx);
                }
                nkx_row(ctx, 30, 2) {
                    (void)nkx::chart(ctx, nkx::lines(none));
                    second.push_back(nkx::next_widget_bounds(ctx).x);
                    nkx::spacing(ctx);
                }
                nkx_row(ctx, 30, 1) { after = nkx::next_widget_bounds(ctx).y; }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(after == doctest::Approx(before + 30 + spacing + 40 + spacing + 2 * (30 + spacing)));
        REQUIRE(second.size() == 2);
        for (const float x : second) {
            CHECK(x > 100);
        }
    }

    TEST_CASE("in a window, value widgets, charts and text editors given what they can't use leave their cells empty; "
              "popups don't open; close_menu outside a popup leaves the window") {
        menu_frames f;
        float v = 0.5f;
        int n = 3;
        nkx::text_editor editor("text");
        const std::vector<float> values{1, 2, 3};
        std::vector<float> second;
        std::vector<nkx::widget_result> results;
        std::vector<float> chart_widths;
        bool chart_hovered = true, editor_changed = true, popup_open = true, popup_shown = true, menu_shown = true;
        bool tip_shown = true, window_hidden = true;
        const auto body = [&](nkx::ui::context& ui) {
            second.clear();
            results.clear();
            nkx_window(ui.ref(), "W", nk_rect(0, 0, 300, 400), nkx::window_flags::no_scrollbar) {
                const nkx::context_ref ctx = ui.ref();
                const auto pair = [&](auto&& build) {
                    nkx_row(ctx, 24, 2) {
                        build();
                        second.push_back(nkx::next_widget_bounds(ctx).x);
                        nkx::spacing(ctx);
                    }
                };
                pair([&] { results.push_back(nkx::slider(ctx, v, 1.0f, 0.0f, 0.1f)); });      // min > max
                pair([&] { results.push_back(nkx::slider(ctx, n, 0, 10, 0)); });              // no step
                pair([&] { results.push_back(nkx::knob(ctx, {.dead_zone = 400}, v, 0.0f, 1.0f, 0.1f)); });
                pair([&] { results.push_back(nkx::property(ctx, "", v, 0.0f, 1.0f, 0.1f)); }); // no name
                chart_widths.clear();
                pair([&] {
                    const auto r = nkx::chart(ctx, nkx::lines(values, {.min = 5, .max = 1}));
                    chart_hovered = r.hovered;
                    chart_widths.push_back(r.bounds.w);
                });
                pair([&] {
                    const auto r = nkx::chart(ctx, nkx::columns(values, {.min = 1}));
                    chart_hovered = chart_hovered || r.hovered;
                    chart_widths.push_back(r.bounds.w);
                });
                pair([&] {
                    const auto r = nkx::edit(ctx, {.password = true}, editor);
                    editor_changed = r.changed || r.bounds.w > 0; // (built: not the empty result)
                });
                nkx_row(ctx, 24, 1) {
                    bool open = true;
                    {
                        nkx::popup p(ctx, open, "", nkx::rect(0, 0, 100, 100));
                        popup_shown = static_cast<bool>(p);
                    }
                    popup_open = open;
                    nkx::context_menu menu(ctx, nkx::size(0, 0), nkx::rect(0, 0, 300, 400));
                    menu_shown = static_cast<bool>(menu);
                }
                nkx_row(ctx, 24, 1) {
                    nkx::tooltip_panel tip(ctx, 0.0f);
                    tip_shown = static_cast<bool>(tip);
                }
                nkx::close_menu(ctx); // (not in a popup: nothing)
            }
            const auto w = nkx::find_window(ui.ref(), "W");
            window_hidden = !w || w->hidden;
        };
        for (const float y : {12.0f, 40.0f, 68.0f, 96.0f}) {
            f.run(press(20, y), body);
            f.run(release(20, y), body);
        }
        f.run(button(NK_BUTTON_RIGHT, 150, 350, true), body); // (in the context menu's trigger)
        f.run(button(NK_BUTTON_RIGHT, 150, 350, false), body);
        f.run(move(150, 150), body);
        CHECK(v == 0.5f);
        CHECK(n == 3);
        for (const nkx::widget_result& r : results) {
            CHECK_FALSE(r.changed);
            CHECK(r.bounds.w == 0); // (the empty result: nothing built)
        }
        REQUIRE(second.size() == 7);
        for (const float x : second) {
            CHECK(x > 100); // (the second column: the first cell was taken, left empty)
        }
        CHECK_FALSE(chart_hovered);
        REQUIRE(chart_widths.size() == 2);
        CHECK(chart_widths[0] == 0); // (the empty result: nothing drawn)
        CHECK(chart_widths[1] == 0);
        CHECK_FALSE(editor_changed);
        CHECK(editor.text() == "text");
        CHECK_FALSE(popup_shown);
        CHECK(popup_open); // (left as it was)
        CHECK_FALSE(menu_shown);
        CHECK_FALSE(tip_shown);
        CHECK_FALSE(window_hidden);
    }

    TEST_CASE("a canvas made outside a window draws nothing: clipping and text do nothing; no font: font_height is 0, "
              "set_font and font_scope ignore a font without a width") {
        outside([](nkx::ui::context& ui) {
            const nkx::canvas c(ui.ref());
            CHECK(c.native() == nullptr);
            {
                const auto clip = c.clip({0, 0, 10, 10});
            }
            c.text({0, 0, 100, 20}, nk_rgb(0, 0, 0), "nothing");
            c.fill_rect({0, 0, 10, 10}, nk_rgb(0, 0, 0));
        });
        menu_frames f;
        const struct nk_user_font* before = f.ctx.style.font;
        nk_user_font widthless{};
        widthless.height = 99;
        nkx::set_font(f.ui->ref(), widthless);
        CHECK(f.ctx.style.font == before);
        {
            nkx::font_scope scope(f.ui->ref(), widthless);
            CHECK(f.ctx.style.font == before);
        }
        f.ctx.style.font = nullptr;
        CHECK(nkx::font_height(f.ui->ref()) == 0);
        f.ctx.style.font = before;
    }

    TEST_CASE("a toolkit combo box over choices sharing a value: no change is reported where the value stays") {
        menu_frames f;
        misuse_test::stance s = misuse_test::stance::hold;
        int changes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    changes += nkx::ui::combo_box(ui, "stance", s) ? 1 : 0;
                }
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(move(0, 0), body);
        for (int i = 0; i < 4; ++i) {
            f.ui->key_event(nkx::ui::key::down, true);
            f.ui->key_event(nkx::ui::key::down, false);
            f.run(move(0, 0), body);
        }
        CHECK(s == misuse_test::stance::hold); // Down lands on the twin of the value each time
        CHECK(changes == 0);
    }

    TEST_CASE("a tree node built outside a tree has the empty identity") {
        outside([](nkx::ui::context& ui) {
            nkx::ui::tree_node node(ui, "Lost");
            CHECK_FALSE(static_cast<bool>(node));
            CHECK(node.node_id().empty());
        });
    }
}
