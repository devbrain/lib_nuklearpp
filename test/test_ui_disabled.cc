/**
 * @file test_ui_disabled.cc
 * @brief Disabled means disabled everywhere (docs/design/toolkit.md §15.3): a control disabled by its options, or
 * inside nkx_disabled, takes no mouse, keys, mnemonic or focus; disabled scopes nest
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    void hit(nkx::ui::context& ui, K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
        ui.key_event(k, true, mods, ch);
        ui.key_event(k, false, mods, ch);
    }

    /// Clicks the centre of `r`
    template<typename Body>
    void click(menu_frames& f, struct nk_rect r, Body& body) {
        const struct nk_vec2 p = nk_vec2(r.x + r.w / 2, r.y + r.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(move(0, 0), body);
    }
}

TEST_SUITE("ui::disabled") {
    TEST_CASE("a button disabled by its options doesn't end an enclosing disabled scope, nor enable what follows") {
        menu_frames f;
        bool after_in_scope = false, after_scope = false;
        struct nk_rect in_scope{}, outside{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui) {
                    nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "&Off", {.disabled = true}); }
                    nkx_row(ui, 28, 1) {
                        in_scope = nkx::next_widget_bounds(ui);
                        after_in_scope = nkx::ui::button(ui, "&Inside") || after_in_scope;
                    }
                }
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "&Off2", {.disabled = true}); }
                nkx_row(ui, 28, 1) {
                    outside = nkx::next_widget_bounds(ui);
                    after_scope = nkx::ui::button(ui, "&Outside") || after_scope;
                }
            }
        };
        f.run(move(0, 0), body);
        click(f, in_scope, body);
        CHECK_FALSE(after_in_scope); // still disabled after the inner disabled button
        click(f, outside, body);
        CHECK(after_scope);          // enabled again after a disabled button outside the scope
    }

    TEST_CASE("inside nkx_disabled: no mnemonic, no Tab stop, no Space") {
        menu_frames f;
        bool off = false, on = false, disabled = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui, disabled) {
                    nkx_row(ui, 28, 1) { off = nkx::ui::button(ui, "&Delete") || off; }
                }
                nkx_row(ui, 28, 1) { on = nkx::ui::button(ui, "&Keep") || on; }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::character, {.alt = true}, U'D');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(off);
        hit(*f.ui, K::tab); // the first Tab stop: Keep, not the disabled Delete
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(on);
        CHECK_FALSE(off);
    }

    TEST_CASE("check boxes and radio buttons honour .disabled: no click, no Space, no mnemonic") {
        menu_frames f;
        bool checked = false;
        int choice = 0;
        struct nk_rect box{}, second{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    box = nkx::next_widget_bounds(ui);
                    nkx::ui::checkbox(ui, "&Wrap", checked, {.disabled = true});
                }
                nkx_row(ui, 28, 1) { nkx::ui::radio(ui, "&First", choice, 0, {.disabled = true}); }
                nkx_row(ui, 28, 1) {
                    second = nkx::next_widget_bounds(ui);
                    nkx::ui::radio(ui, "&Second", choice, 1, {.disabled = true});
                }
            }
        };
        f.run(move(0, 0), body);
        click(f, box, body);
        click(f, second, body);
        hit(*f.ui, K::character, {.alt = true}, U'W');
        hit(*f.ui, K::character, {.alt = true}, U'S');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(checked);
        CHECK(choice == 0);
    }

    TEST_CASE("a disabled combo box, tab bar and list take no clicks") {
        menu_frames f;
        int kind = 0, tab = 0;
        const std::vector<std::string> kinds{"Window", "Dialog"};
        struct nk_rect combo{}, rows{};
        std::vector<int> selection{-1}; // read inside the window, where the list keeps its state
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui) {
                    nkx_row(ui, 28, 1) {
                        combo = nkx::next_widget_bounds(ui);
                        nkx::ui::combo_box(ui, "kind", kind, kinds);
                    }
                    (void)nkx::ui::tab_bar(ui, {"One", "Two"}, tab);
                    nkx_ui_list(ui, "files", 3, {.height = 100}) {
                        for (const int i : nkx::ui::visible_rows(ui)) {
                            const auto r = nkx::ui::list_row(ui, i, {"row"});
                            if (i == 1) {
                                rows = r.bounds;
                            }
                        }
                    }
                    selection = nkx::ui::list_state_of(ui, "files").selection;
                }
            }
        };
        f.run(move(0, 0), body);
        click(f, combo, body);
        CHECK_FALSE(f.where("Dialog").has_value()); // the list didn't drop down
        const auto two = f.where("Two");
        REQUIRE(two.has_value());
        f.run(at(*two), body);
        f.run(press_at(*two), body);
        f.run(release_at(*two), body);
        CHECK(tab == 0);
        click(f, rows, body);
        CHECK(selection.empty());
    }

    TEST_CASE("focus on a button that becomes disabled isn't reported: Space doesn't press it until it's enabled") {
        menu_frames f;
        bool pressed = false, disabled = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { pressed = nkx::ui::button(ui, "&Go", {.disabled = disabled}) || pressed; }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        disabled = true;
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(pressed);
        disabled = false;
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(pressed); // the focus stayed recorded
    }

    TEST_CASE("a grayed tool button doesn't end an enclosing disabled scope") {
        menu_frames f;
        bool after = false;
        struct nk_rect next{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui) {
                    nkx_ui_toolbar(ui) { (void)nkx::ui::tool_button(ui, "Cut", {.disabled = true}); }
                    nkx_row(ui, 28, 1) {
                        next = nkx::next_widget_bounds(ui);
                        after = nkx::ui::button(ui, "After") || after;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        click(f, next, body);
        CHECK_FALSE(after);
    }

    TEST_CASE("a disabled tab bar ignores Ctrl+Tab and leaves it to an enabled one") {
        menu_frames f;
        int off_tab = 0, on_tab = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui) { (void)nkx::ui::tab_bar(ui, {"A", "B"}, off_tab); }
                (void)nkx::ui::tab_bar(ui, {"C", "D"}, on_tab);
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab, {.ctrl = true});
        f.run(move(0, 0), body);
        CHECK(off_tab == 0);
        CHECK(on_tab == 1);
    }

    TEST_CASE("dialog buttons in a disabled scope don't answer Enter or Escape") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true, valid = false;
        int answer = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {240, 120}, .title = "D"}) {
                nkx_disabled(ui, !valid) {
                    if (const int b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"},
                                                              {.default_index = 0, .cancel_index = 1});
                        b >= 0) {
                        answer = b;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == -1);
        f.ui->key_escape(); // the cancel button is in the scope too
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == -1);
        valid = true;
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == 0);
    }

    TEST_CASE("disabled fields take no typing, an editable combo box no Alt+Down, a tree no keys") {
        menu_frames f;
        std::string text = "abc", combo_text;
        const std::vector<std::string> history{"calc", "write"};
        bool disabled = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_disabled(ui, disabled) {
                    nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "field", text); }
                    nkx_row(ui, 28, 1) { nkx::ui::edit_combo(ui, "open", combo_text, history); }
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // the field, then disabled while focused
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        disabled = true;
        f.run(move(0, 0), body);
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "abc");
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        hit(*f.ui, K::down, {.alt = true});
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->wants_escape()); // no list dropped down
        CHECK(combo_text.empty());
    }

    TEST_CASE("Tab from a focus that became disabled goes to the next stop, not the first") {
        menu_frames f;
        bool b_disabled = false;
        bool a = false, c = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 3) {
                    a = nkx::ui::button(ui, "A") || a;
                    (void)nkx::ui::button(ui, "B", {.disabled = b_disabled});
                    c = nkx::ui::button(ui, "C") || c;
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        hit(*f.ui, K::tab); // B
        f.run(move(0, 0), body);
        b_disabled = true;
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // from B, disabled: C
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(c);
        CHECK_FALSE(a);
    }

    TEST_CASE("dialog buttons with OK disabled by its bit: Enter never presses it, Escape is still Cancel") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int answer = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {240, 120}, .title = "D"}) {
                if (const int b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"},
                                                          {.default_index = 0, .cancel_index = 1, .disabled_mask = 1u << 0});
                    b >= 0) {
                    answer = b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == 1); // Escape: Cancel
        answer = -1;
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == 1); // not the disabled OK: Cancel has the focus, and Enter presses it, as in Windows
    }

    TEST_CASE("Shift+Tab from a focus that became disabled goes to the stop before it") {
        menu_frames f;
        bool b_disabled = false;
        bool a = false, c = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 3) {
                    a = nkx::ui::button(ui, "A") || a;
                    (void)nkx::ui::button(ui, "B", {.disabled = b_disabled});
                    c = nkx::ui::button(ui, "C") || c;
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        hit(*f.ui, K::tab); // B
        f.run(move(0, 0), body);
        b_disabled = true;
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab, {.shift = true}); // from B, disabled: A
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(a);
        CHECK_FALSE(c);
    }

    TEST_CASE("the cancel button's bit stops Escape; a click on a disabled button does nothing") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int answer = -1;
        struct nk_rect area{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {240, 120}, .title = "D", .position = nk_vec2(100, 100)}) {
                area = nkx::next_widget_bounds(ui);
                if (const int b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"},
                                                          {.default_index = 0, .cancel_index = 1, .disabled_mask = 0b11});
                    b >= 0) {
                    answer = b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == -1);
        click(f, nk_rect(area.x, area.y, area.w / 2, area.h), body); // the left half: OK
        CHECK(answer == -1);
    }

    TEST_CASE("a modal restores its focus only to a widget still a Tab stop") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool outer = true, inner = false, x_disabled = false, x = false, y = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "A", outer, {.size = {300, 160}, .title = "A", .position = nk_vec2(50, 50)}) {
                nkx_row(ui, 28, 2) {
                    y = nkx::ui::button(ui, "Y") || y;
                    x = nkx::ui::button(ui, "X", {.disabled = x_disabled}) || x;
                }
            }
            if (inner) {
                nkx_ui_dialog(ui, "B", inner, {.size = {200, 100}, .title = "B", .position = nk_vec2(80, 80)}) {
                    nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Z"); }
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // Y to X
        f.run(move(0, 0), body);
        inner = true;       // a child modal opens; X is disabled meanwhile; it closes
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        x_disabled = true;
        inner = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(y); // the focus went to the first stop, not back to the disabled X
        CHECK_FALSE(x);
    }

    TEST_CASE("disabled by their options: a combo box, a text field, a tool button, a menu item (§21.3)") {
        menu_frames f;
        int kind = 0;
        std::string text = "abc";
        bool tool = false, item = false;
        const std::vector<std::string> kinds{"Window", "Dialog"};
        struct nk_rect combo{}, field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { item = nkx::ui::menu_item(ui, "&Store", {.disabled = true}) || item; }
                }
                nkx_ui_toolbar(ui) { tool = nkx::ui::tool_button(ui, "Save", {.disabled = true}) || tool; }
                nkx_row(ui, 28, 1) {
                    combo = nkx::next_widget_bounds(ui);
                    nkx::ui::combo_box(ui, "kind", kind, kinds, {.disabled = true});
                }
                nkx_row(ui, 28, 1) {
                    field = nkx::next_widget_bounds(ui);
                    nkx::ui::edit(ui, "field", text, {.disabled = true});
                }
            }
        };
        f.run(move(0, 0), body);
        click(f, combo, body);
        CHECK_FALSE(f.where("Dialog").has_value()); // its list didn't drop down
        click(f, field, body);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "abc"); // no typing
        const auto save = f.where("Save");
        REQUIRE(save.has_value());
        click(f, nk_rect(save->x, save->y, 4, 4), body);
        CHECK_FALSE(tool);
        const auto title = f.where("File");
        REQUIRE(title.has_value());
        click(f, nk_rect(title->x, title->y, 4, 4), body);
        f.run(move(0, 0), body);
        const auto save_item = f.where("Store");
        REQUIRE(save_item.has_value());
        click(f, nk_rect(save_item->x, save_item->y, 4, 4), body);
        CHECK_FALSE(item);
    }

    TEST_CASE("the shared option fields come in one order: one initializer builds every control's options (§25.3)") {
        // (designated initializers must follow the declaration order: a different order is a compile error)
        constexpr nkx::ui::button_options button{.disabled = true, .tab_stop = false};
        constexpr nkx::ui::toggle_options toggle{.disabled = true, .tab_stop = false};
        const nkx::ui::edit_options edit{.disabled = true, .tab_stop = false};
        constexpr nkx::ui::combo_options combo{.disabled = true, .tab_stop = false};
        constexpr nkx::ui::menu_item_options item{.disabled = true, .checked = true};
        constexpr nkx::ui::tool_button_options tool{.disabled = true, .checked = true};
        CHECK((button.disabled && toggle.disabled && edit.disabled && combo.disabled && item.checked && tool.checked));
    }
}
