/**
 * @file test_ui_keyboard.cc
 * @brief Unit tests for the toolkit's keyboard: focus, Tab order, Space and Enter, mnemonics, shortcuts
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    /// Nuklear's input of a typed character
    [[nodiscard]] auto typed(char ch) {
        return [=](nk_context* c) { nk_input_char(c, ch); };
    }

    void hit(nkx::ui::context& ui, K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
        ui.key_event(k, true, mods, ch);
        ui.key_event(k, false, mods, ch);
    }

    /// A colour nothing else in a frame has, given to the fields' carets: what Nuklear fills in it is the caret's.
    inline constexpr struct nk_color k_caret_color{1, 2, 3, 255};

    void mark_caret(nk_context& ctx) {
        ctx.style.edit.cursor_normal = k_caret_color;
        ctx.style.edit.cursor_hover = k_caret_color;
    }

    /// The rectangle Nuklear filled in k_caret_color last frame; none when it filled none
    [[nodiscard]] std::optional<struct nk_rect> caret_fill(const menu_frames& f) {
        for (std::size_t i = 0; i < f.fills.size(); ++i) {
            const struct nk_color c = f.fill_colors[i];
            if (c.r == k_caret_color.r && c.g == k_caret_color.g && c.b == k_caret_color.b) {
                return f.fills[i];
            }
        }
        return std::nullopt;
    }

    /// `caret` is where `drawn` is, each edge to the whole pixel Nuklear's draw commands keep
    [[nodiscard]] bool same_place(const nkx::rect& caret, const struct nk_rect& drawn) {
        const auto same_pixel = [](float a, float b) { return std::abs(a - b) <= 1.0f; };
        return same_pixel(caret.x, drawn.x) && same_pixel(caret.y, drawn.y) &&
               same_pixel(caret.x + caret.w, drawn.x + drawn.w) && same_pixel(caret.y + caret.h, drawn.y + drawn.h);
    }

    /// Three buttons, a labelled text field and a check box in a window
    struct form {
        std::string pressed;
        std::string name;
        bool focused_name = false;
        bool check = false;

        void operator()(nkx::ui::context& ui) {
            pressed.clear();
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 3) {
                    if (nkx::ui::button(ui, "&Alpha")) pressed = "alpha";
                    if (nkx::ui::button(ui, "&Beta")) pressed = "beta";
                    if (nkx::ui::button(ui, "&Gamma")) pressed = "gamma";
                }
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:");
                    focused_name = nkx::ui::edit(ui, "name", name).focused;
                }
                nkx_row(ui, 28, 1) {
                    nkx::ui::checkbox(ui, "&Check", check);
                }
            }
        }
    };
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a click on a core text field in a toolkit window: it takes the keys, and its letters (the "
              "application's take_char leaves them); the toolkit's focus leaves the window's controls until Tab "
              "focuses one") {
        for (const bool core_after : {true, false}) {
            CAPTURE(core_after);
            menu_frames f;
            std::string a = "a";
            std::string b = "b";
            nkx::edit_result ra;
            nkx::edit_result rb;
            int shortcuts = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    if (!core_after) {
                        nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                    }
                    nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                    if (core_after) {
                        nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                    }
                    shortcuts += nkx::ui::take_char(ui, U'q') ? 1 : 0; // (the window's: a key of its own)
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
            REQUIRE(ra.focused);
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(typed('1'), body);
            f.run(typed('2'), body);
            hit(*f.ui, K::character, {}, U'q'); // as a backend sends it: to the toolkit and to Nuklear
            f.run(typed('q'), body);
            CHECK(rb.focused);
            CHECK_FALSE(ra.focused);
            CHECK(a == "a");
            CHECK(b == "b12q");
            CHECK(shortcuts == 0);
            hit(*f.ui, K::tab); // the toolkit's only stop: its field takes the keys back
            f.run(move(0, 0), body);
            f.run(typed('3'), body);
            CHECK(ra.focused);
            CHECK_FALSE(rb.focused);
            CHECK(a.find('3') != std::string::npos);
            CHECK(b == "b12q");
        }
    }

    TEST_CASE("a core text field the application gives the keys, in the frame a toolkit field would take them back "
              "after a click elsewhere, keeps them") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool request = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, {.focus = request}, b); }
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
        REQUIRE(ra.focused);
        f.run(press(200, 250), body); // on nothing: the toolkit's focus stays, Nuklear's field lets go
        f.run(release(200, 250), body);
        REQUIRE_FALSE(ra.focused);
        request = true; // (the frame the toolkit field would take the keys back in)
        f.run(move(200, 250), body);
        request = false;
        f.run(typed('1'), body);
        CHECK(rb.focused);
        CHECK_FALSE(ra.focused);
        CHECK(b == "b1");
        CHECK(a == "a");
    }

    TEST_CASE("a core text field with the keys: Tab, a mnemonic or set_focus focuses a control, which keeps the "
              "focus, and the core field lets the keys go") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool go_focused = false;
        bool check_focused = false;
        bool check = false;
        bool request = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                nkx_row(ui, 28, 1) {
                    (void) nkx::ui::button(ui, "Go");
                    go_focused = nkx::ui::has_focus(ui, "Go");
                }
                nkx_row(ui, 28, 1) {
                    nkx::ui::checkbox(ui, "&Check", check);
                    check_focused = nkx::ui::has_focus(ui, "&Check");
                }
                if (request) {
                    nkx::ui::set_focus(ui, "a"); // (after its field was built: it takes the keys next frame)
                }
            }
        };
        const auto click_core = [&] {
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(rb.focused);
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click_core();
        hit(*f.ui, K::tab); // nothing focused: the first stop, the toolkit's field
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(ra.focused);
        CHECK_FALSE(rb.focused);
        hit(*f.ui, K::tab); // on to the button
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go_focused);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(check_focused);

        click_core();
        CHECK_FALSE(check_focused);
        hit(*f.ui, K::character, {.alt = true}, U'c'); // the check box's mnemonic
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(check);
        CHECK(check_focused);
        CHECK_FALSE(rb.focused);

        click_core();
        request = true;
        f.run(move(0, 0), body);
        request = false;
        f.run(move(0, 0), body);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, body);
        CHECK(ra.focused);
        CHECK_FALSE(rb.focused);
        CHECK(a.find('x') != std::string::npos);
        CHECK(b == "b");
    }

    TEST_CASE("a core text field in a modal keeps the keys: the modal's first stop, a field or a button, doesn't take "
              "them back or a Space; a letter typed is no mnemonic") {
        for (const bool field_first : {true, false}) {
            CAPTURE(field_first);
            menu_frames f;
            std::string a = "a";
            std::string b = "b";
            nkx::edit_result rb;
            bool open = true;
            int pressed = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
                nkx_ui_modal(ui, "M", open, {.size = {300, 200}}) {
                    nkx_row(ui, 28, 1) {
                        if (field_first) {
                            (void) nkx::ui::edit(ui, "a", a);
                        } else {
                            pressed += nkx::ui::button(ui, "&Go") ? 1 : 0;
                        }
                    }
                    nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                }
            };
            for (int i = 0; i < 4; ++i) {
                f.run(move(0, 0), body);
            }
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            for (int i = 0; i < 4; ++i) {
                f.run(move(0, 0), body);
            }
            REQUIRE(rb.focused);
            hit(*f.ui, K::space); // as a backend sends it: to the toolkit and to Nuklear
            f.run([](nk_context* c) { nk_input_char(c, ' '); }, body);
            f.run(move(0, 0), body);
            hit(*f.ui, K::character, {}, U'g'); // (a plain letter is a modal's mnemonic, unless typed into a field)
            f.run([](nk_context* c) { nk_input_char(c, 'g'); }, body);
            f.run(move(0, 0), body);
            CHECK(rb.focused);
            CHECK(b == "b g");
            CHECK(a == "a");
            CHECK(pressed == 0);
            CHECK(open);
        }
    }

    TEST_CASE("a toolkit field gone from its place, the keys let go: a core field put there that takes them is a "
              "core one") {
        menu_frames f;
        std::string t = "t";
        std::string c = "c";
        nkx::edit_result rt;
        nkx::edit_result rc;
        int pressed = 0;
        bool go_focused = false;
        int page = 1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (page == 1) {
                        rt = nkx::ui::edit(ui, "t", t);
                    } else {
                        rc = nkx::edit(ui, c); // (Nuklear's identity of the toolkit field gone)
                    }
                }
                nkx_row(ui, 28, 1) {
                    pressed += nkx::ui::button(ui, "Go") ? 1 : 0;
                    go_focused = nkx::ui::has_focus(ui, "Go");
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(rt.bounds.x + 10, rt.bounds.y + 5), body);
        f.run(release(rt.bounds.x + 10, rt.bounds.y + 5), body);
        REQUIRE(rt.focused);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(go_focused);
        page = 2;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(rc.bounds.x + 10, rc.bounds.y + 5), body);
        f.run(release(rc.bounds.x + 10, rc.bounds.y + 5), body);
        f.run(move(0, 0), body);
        REQUIRE(rc.focused);
        hit(*f.ui, K::space);
        f.run([](nk_context* x) { nk_input_char(x, ' '); }, body);
        f.run(move(0, 0), body);
        CHECK_FALSE(go_focused);
        CHECK(pressed == 0);
        CHECK(c == "c ");
    }

    TEST_CASE("a core text field clicked in a window none of whose controls had the focus: its letters are its own "
              "(the application's take_char leaves them)") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result rb;
        int shortcuts = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                shortcuts += nkx::ui::take_char(ui, U'q') ? 1 : 0;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(move(0, 0), body);
        REQUIRE(rb.focused);
        hit(*f.ui, K::character, {}, U'q'); // as a backend sends it: to the toolkit and to Nuklear
        f.run(typed('q'), body);
        f.run(move(0, 0), body);
        CHECK(b == "bq");
        CHECK(a == "a");
        CHECK(shortcuts == 0);
    }

    TEST_CASE("a core text field with the keys in a modal: a nested modal opened and closed gives the modal back no "
              "control, the core field keeps the keys (gone meanwhile: the control the modal had comes back)") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool nested = false;
        bool show_core = true;
        bool a_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
            nkx_ui_modal(ui, "M1", {.size = {300, 200}, .position = nk_vec2(0, 0)}) {
                nkx_row(ui, 28, 1) {
                    ra = nkx::ui::edit(ui, "a", a);
                    a_focused = nkx::ui::has_focus(ui, "a");
                }
                if (show_core) {
                    nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                }
                if (nested) {
                    nkx::ui::open_modal(ui, "M2");
                    nested = false;
                }
            }
            nkx_ui_modal(ui, "M2", {.size = {100, 60}, .position = nk_vec2(280, 220)}) {
                nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "OK"); }
            }
        };
        nkx::ui::open_modal(*f.ui, "M1");
        for (int i = 0; i < 4; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(ra.focused); // (the modal's first stop)
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(rb.focused);
        f.run(typed('1'), body);
        nested = true;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(nkx::ui::is_modal_open(*f.ui, "M2"));
        nkx::ui::close_modal(*f.ui, "M2");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE_FALSE(nkx::ui::is_modal_open(*f.ui, "M2"));
        f.run(typed('2'), body);
        f.run(move(0, 0), body);
        CHECK(rb.focused);
        CHECK_FALSE(ra.focused);
        CHECK(b == "b12");
        CHECK(a == "a");

        // The core field gone while the nested modal is open: the control the modal had before comes back
        nested = true;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(nkx::ui::is_modal_open(*f.ui, "M2"));
        show_core = false;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        nkx::ui::close_modal(*f.ui, "M2");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        f.run(typed('3'), body);
        f.run(move(0, 0), body);
        CHECK(a_focused);
        CHECK(ra.focused);
        CHECK(a == "3"); // (focused anew: its text selected)
    }

    TEST_CASE("a core text field with the keys: an application popup opened and closed over its window or modal "
              "gives it back no control, the core field keeps the keys and its letters") {
        for (const bool in_modal : {false, true}) {
            CAPTURE(in_modal);
            menu_frames f;
            std::string a = "a";
            std::string b = "b";
            nkx::edit_result ra;
            nkx::edit_result rb;
            bool pop = false;
            int shortcuts = 0;
            const auto content = [&](nkx::ui::context& ui) {
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                if (pop) {
                    nkx::ui::open_popup(ui, "P", nkx::rect(250, 10, 20, 20));
                    pop = false;
                }
                shortcuts += nkx::ui::take_char(ui, U'q') ? 1 : 0;
            };
            const auto body = [&](nkx::ui::context& ui) {
                if (in_modal) {
                    nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
                    nkx_ui_modal(ui, "M", {.size = {300, 200}, .position = nk_vec2(0, 0)}) { content(ui); }
                } else {
                    nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) { content(ui); }
                }
                nkx_ui_popup(ui, "P", {100, 60}) {
                    nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "X"); }
                }
            };
            if (in_modal) {
                nkx::ui::open_modal(*f.ui, "M");
            }
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(ra.focused);
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            REQUIRE(rb.focused);
            pop = true;
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            REQUIRE(nkx::ui::is_popup_open(*f.ui, "P"));
            f.ui->key_escape();
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            REQUIRE_FALSE(nkx::ui::is_popup_open(*f.ui, "P"));
            hit(*f.ui, K::character, {}, U'q');
            f.run(typed('q'), body);
            f.run(move(0, 0), body);
            CHECK(rb.focused);
            CHECK_FALSE(ra.focused);
            CHECK(b == "bq");
            CHECK(a == "a");
            CHECK(shortcuts == 0);
        }
    }

    TEST_CASE("a core text field with the keys: its window hidden and shown again gets back no control, the core "
              "field keeps the keys") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        int show = 0; // 1: hide it this frame; 2: show it
        const auto body = [&](nkx::ui::context& ui) {
            if (show != 0) {
                nk_window_show(ui.native(), "W", show == 1 ? NK_HIDDEN : NK_SHOWN);
                show = 0;
            }
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(move(0, 0), body);
        REQUIRE(ra.focused);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(rb.focused);
        show = 1;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        show = 2;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        f.run(typed('z'), body);
        f.run(move(0, 0), body);
        CHECK(rb.focused);
        CHECK_FALSE(ra.focused);
        CHECK(b == "bz");
        CHECK(a == "a");
    }

    TEST_CASE("a click on a core text field activates its window: the control the window remembers doesn't take the "
              "keys from it (placed before the field or after)") {
        for (const bool core_first : {true, false}) {
            CAPTURE(core_first);
            menu_frames f;
            std::string a = "a";
            std::string b = "b";
            std::string c = "c";
            nkx::edit_result ra;
            nkx::edit_result rb;
            nkx::edit_result rc;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W1", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                    if (core_first) {
                        nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                    }
                    nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                    if (!core_first) {
                        nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                    }
                }
                nkx_window(ui, "W2", nk_rect(320, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) { rc = nkx::ui::edit(ui, "c", c); }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(ra.focused);
            f.run(press(rc.bounds.x + 10, rc.bounds.y + 5), body);
            f.run(release(rc.bounds.x + 10, rc.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(rc.focused);
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(move(0, 0), body);
            f.run(typed('1'), body);
            f.run(move(0, 0), body);
            CHECK(rb.focused);
            CHECK_FALSE(ra.focused);
            CHECK(b == "b1");
            CHECK(a == "a");
        }
    }

    TEST_CASE("a toolkit text field whose Nuklear number another field took over (the fields before it changed) "
              "keeps the focus and takes the keys back") {
        for (const bool core_before : {false, true}) {
            CAPTURE(core_before);
            menu_frames f;
            std::string x = "x";
            std::string a = "a";
            std::string b = "b";
            std::string y = "y";
            nkx::edit_result ra;
            bool a_focused = false;
            bool first_page = true;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    if (first_page) {
                        nkx_row(ui, 28, 1) {
                            if (core_before) {
                                (void) nkx::edit(ui, x);
                            } else {
                                (void) nkx::ui::edit(ui, "x", x);
                            }
                        }
                    }
                    nkx_row(ui, 28, 1) {
                        ra = nkx::ui::edit(ui, "a", a);
                        a_focused = nkx::ui::has_focus(ui, "a");
                    }
                    nkx_row(ui, 28, 1) { (void) nkx::edit(ui, b); } // (a core field: it gets a's number)
                    if (!first_page) {
                        nkx_row(ui, 28, 1) { (void) nkx::edit(ui, y); } // (as many fields: Nuklear keeps the state)
                    }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(ra.focused);
            first_page = false;
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            f.run(typed('2'), body);
            f.run(move(0, 0), body);
            CHECK(a_focused);
            CHECK(ra.focused);
            CHECK(a.find('2') != std::string::npos);
            CHECK(b == "b");
        }
    }

    TEST_CASE("a letter typed as a click on a core text field or property in a modal ends is no mnemonic") {
        for (const bool core_property : {false, true}) {
            CAPTURE(core_property);
            menu_frames f;
            std::string b = "b";
            int v = 5;
            struct nk_rect rb{};
            int pressed = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
                nkx_ui_modal(ui, "M", {.size = {300, 200}, .position = nk_vec2(0, 0)}) {
                    nkx_row(ui, 28, 1) { pressed += nkx::ui::button(ui, "&Go") ? 1 : 0; }
                    nkx_row(ui, 28, 1) {
                        if (core_property) {
                            rb = nkx::property(ui, "#v", v, 0, 1000, 1).bounds;
                        } else {
                            rb = nkx::edit(ui, b).bounds;
                        }
                    }
                }
            };
            nkx::ui::open_modal(*f.ui, "M");
            for (int i = 0; i < 4; ++i) {
                f.run(move(0, 0), body);
            }
            // (a property's text: between its arrows)
            const struct nk_vec2 p = core_property ? nk_vec2(rb.x + rb.w - 26, rb.y + rb.h / 2)
                                                   : nk_vec2(rb.x + 10, rb.y + 5);
            f.run(at(p), body);
            f.run(press_at(p), body);
            hit(*f.ui, K::character, {}, U'g'); // (a property takes the keys as the click ends: in this frame)
            f.run([&](nk_context* c) {
                release_at(p)(c);
                nk_input_char(c, core_property ? '7' : 'g');
            }, body);
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            CHECK(pressed == 0);
            CHECK(nkx::ui::is_modal_open(*f.ui, "M"));
        }
    }

    TEST_CASE("set_focus while a modal is open, on a control of a window a core text field has the keys of: the "
              "window back, the control takes them") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool request = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                if (request) {
                    nkx::ui::set_focus(ui, "a"); // (what the window gives the focus to: a modal has the keyboard)
                    request = false;
                }
            }
            nkx_ui_modal(ui, "M", {.size = {100, 60}, .position = nk_vec2(280, 220)}) {
                nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "OK"); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(move(0, 0), body);
        REQUIRE(rb.focused);
        nkx::ui::open_modal(*f.ui, "M");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        request = true;
        for (int i = 0; i < 2; ++i) {
            f.run(move(0, 0), body);
        }
        CHECK(rb.focused); // (the modal still has the keyboard)
        nkx::ui::close_modal(*f.ui, "M");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        f.run(typed('1'), body);
        f.run(move(0, 0), body);
        CHECK(ra.focused);
        CHECK_FALSE(rb.focused);
        CHECK(a.find('1') != std::string::npos);
        CHECK(b == "b");
    }

    TEST_CASE("a toolkit field gone from its place with the keys: a core field Nuklear gives them there (its "
              "number) is a core one, its letters its own") {
        for (const bool click : {false, true}) {
            CAPTURE(click);
            menu_frames f;
            std::string t = "t";
            std::string c = "c";
            nkx::edit_result rt;
            nkx::edit_result rc;
            int shortcuts = 0;
            int page = 1;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (page == 1) {
                            rt = nkx::ui::edit(ui, "t", t);
                        } else {
                            rc = nkx::edit(ui, c);
                        }
                    }
                    nkx_row(ui, 28, 1) { (void) nkx::ui::button(ui, "Go"); }
                    shortcuts += nkx::ui::take_char(ui, U'q') ? 1 : 0;
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.run(press(rt.bounds.x + 10, rt.bounds.y + 5), body);
            f.run(release(rt.bounds.x + 10, rt.bounds.y + 5), body);
            REQUIRE(rt.focused);
            page = 2; // (as many fields: Nuklear keeps its state, the core field has the keys)
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            if (click) {
                f.run(press(rc.bounds.x + 10, rc.bounds.y + 5), body);
                f.run(release(rc.bounds.x + 10, rc.bounds.y + 5), body);
                f.run(move(0, 0), body);
            }
            REQUIRE(rc.focused);
            hit(*f.ui, K::character, {}, U'q');
            f.run(typed('q'), body);
            f.run(move(0, 0), body);
            CHECK(c.find('q') != std::string::npos);
            CHECK(shortcuts == 0);
        }
    }

    TEST_CASE("a click on a button that focuses a text field: the field takes the keys once the click ends, its text "
              "selected") {
        for (const bool core_button : {false, true}) {
            for (const bool field_first : {false, true}) {
                CAPTURE(core_button);
                CAPTURE(field_first);
                menu_frames f;
                std::string a = "hello";
                std::string other = "zz";
                nkx::edit_result ra;
                struct nk_rect at_button{};
                const auto field = [&](nkx::ui::context& ui) {
                    nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                };
                const auto body = [&](nkx::ui::context& ui) {
                    nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                        if (field_first) {
                            field(ui);
                        }
                        nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "o", other); }
                        nkx_row(ui, 28, 1) {
                            at_button = nkx::next_widget_bounds(ui);
                            const bool pressed = core_button ? static_cast<bool>(nkx::button(ui, "Find"))
                                                             : static_cast<bool>(nkx::ui::button(ui, "Find"));
                            if (pressed) {
                                nkx::ui::set_focus(ui, "a");
                            }
                        }
                        if (!field_first) {
                            field(ui);
                        }
                    }
                };
                f.run(move(0, 0), body);
                f.run(move(0, 0), body);
                const float x = at_button.x + 5;
                const float y = at_button.y + 5;
                f.run(move(x, y), body);
                f.run(press(x, y), body);
                f.run(release(x, y), body);
                for (int i = 0; i < 3; ++i) {
                    f.run(move(x, y), body);
                }
                f.run(typed('x'), body);
                f.run(move(x, y), body);
                CHECK(ra.focused);
                CHECK(a == "x");
            }
        }
    }

    TEST_CASE("an edit_combo's drop button pressed while its field isn't focused: the field takes the keys once the "
              "click ends, its text selected") {
        menu_frames f;
        std::string text = "hello";
        std::string other = "o";
        nkx::widget_result rc{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "o", other); }
                nkx_row(ui, 28, 1) { rc = nkx::ui::edit_combo(ui, "c", text, {"alpha", "beta"}); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const float x = rc.bounds.x + rc.bounds.w - 5; // (the drop button)
        const float y = rc.bounds.y + 5;
        f.run(move(x, y), body);
        f.run(press(x, y), body);
        f.run(release(x, y), body);
        f.run(move(x, y), body);
        f.ui->key_escape(); // (its list closed)
        for (int i = 0; i < 3; ++i) {
            f.run(move(x, y), body);
        }
        f.run(typed('x'), body);
        f.run(move(x, y), body);
        CHECK(text == "x");
    }

    TEST_CASE("a window shown by a click, its initial focus a text field: the field takes the keys once the click "
              "ends, its text selected") {
        menu_frames f;
        std::string text = "hello";
        bool show = false;
        struct nk_rect at_button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 100), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    at_button = nkx::next_widget_bounds(ui);
                    if (nkx::ui::button(ui, "Open")) {
                        show = true;
                    }
                }
            }
            nkx_ui_window(ui, "N", show, {.title = "N", .initial_focus = "name"}) {
                nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "name", text); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const float x = at_button.x + 5;
        const float y = at_button.y + 5;
        f.run(move(x, y), body);
        f.run(press(x, y), body);
        f.run(release(x, y), body);
        for (int i = 0; i < 3; ++i) {
            f.run(move(x, y), body);
        }
        REQUIRE(show);
        f.run(typed('x'), body);
        f.run(move(x, y), body);
        CHECK(text == "x");
    }

    TEST_CASE("set_focus in the frame a modal opens, a core text field having the keys: the control takes them once "
              "the modal closes") {
        for (const bool focus_first : {false, true}) {
            CAPTURE(focus_first);
            menu_frames f;
            std::string a = "a";
            std::string b = "b";
            nkx::edit_result ra;
            nkx::edit_result rb;
            bool a_focused = false;
            bool trigger = false;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        ra = nkx::ui::edit(ui, "a", a);
                        a_focused = nkx::ui::has_focus(ui, "a");
                    }
                    nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                    if (trigger) {
                        // (an error box, then the field to correct)
                        if (focus_first) {
                            nkx::ui::set_focus(ui, "a");
                            nkx::ui::open_modal(ui, "M");
                        } else {
                            nkx::ui::open_modal(ui, "M");
                            nkx::ui::set_focus(ui, "a");
                        }
                        trigger = false;
                    }
                }
                nkx_ui_modal(ui, "M", {.size = {100, 60}, .position = nk_vec2(280, 220)}) {
                    nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "OK"); }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
            f.run(move(0, 0), body);
            REQUIRE(rb.focused);
            trigger = true;
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            REQUIRE(nkx::ui::is_modal_open(*f.ui, "M"));
            nkx::ui::close_modal(*f.ui, "M");
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            f.run(typed('1'), body);
            f.run(move(0, 0), body);
            CHECK(a_focused);
            CHECK(ra.focused);
            CHECK(a.find('1') != std::string::npos);
            CHECK(b == "b");
        }
    }

    TEST_CASE("set_focus while a modal is open, then the application gives a core text field the window's keys: "
              "the later one has them once the modal closes") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        int step = 0; // 1: set_focus on the toolkit field; 2: the core field asks for the keys
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, {.focus = step == 2}, b); }
                if (step == 1) {
                    nkx::ui::set_focus(ui, "a");
                }
                step = 0;
            }
            nkx_ui_modal(ui, "M", {.size = {100, 60}, .position = nk_vec2(280, 220)}) {
                nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "OK"); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_modal(*f.ui, "M");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        step = 1;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        step = 2;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(rb.focused);
        nkx::ui::close_modal(*f.ui, "M");
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        f.run(typed('1'), body);
        f.run(move(0, 0), body);
        CHECK(rb.focused);
        CHECK_FALSE(ra.focused);
        CHECK(b.find('1') != std::string::npos);
        CHECK(a == "a");
    }

    TEST_CASE("set_focus in the frame an application popup opens, a core text field having the keys: the control "
              "takes them once the popup closes") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool a_focused = false;
        bool trigger = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    ra = nkx::ui::edit(ui, "a", a);
                    a_focused = nkx::ui::has_focus(ui, "a");
                }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                if (trigger) {
                    nkx::ui::set_focus(ui, "a"); // (the keyboard still the window's: the popup has it next frame)
                    nkx::ui::open_popup(ui, "P", nkx::rect(250, 10, 20, 20));
                    trigger = false;
                }
            }
            nkx_ui_popup(ui, "P", {100, 60}) {
                nkx_row(ui, 20, 1) { (void) nkx::ui::button(ui, "X"); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(move(0, 0), body);
        REQUIRE(rb.focused);
        trigger = true;
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE(nkx::ui::is_popup_open(*f.ui, "P"));
        f.ui->key_escape();
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
        }
        REQUIRE_FALSE(nkx::ui::is_popup_open(*f.ui, "P"));
        f.run(typed('1'), body);
        f.run(move(0, 0), body);
        CHECK(a_focused);
        CHECK(ra.focused);
        CHECK(a.find('1') != std::string::npos);
        CHECK(b == "b");
    }

    TEST_CASE("a core property typed into in a toolkit window keeps the keys: the toolkit field it was clicked from "
              "doesn't take them back") {
        menu_frames f;
        std::string a = "a";
        int value = 5;
        nkx::edit_result ra;
        struct nk_rect at{};
        int lost = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    ra = nkx::ui::edit(ui, "a", a);
                    lost += ra.focus_lost ? 1 : 0;
                }
                nkx_row(ui, 28, 1) { at = nkx::property(ui, "#v", value, 0, 1000, 1).bounds; }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
        REQUIRE(ra.focused);
        const struct nk_vec2 text = nk_vec2(at.x + at.w - 26, at.y + at.h / 2); // (its value: typed into)
        f.run(press_at(text), body);
        f.run(release_at(text), body);
        f.run(typed('9'), body);
        f.run(typed('8'), body);
        CHECK_FALSE(ra.focused);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_true); }, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_false); }, body);
        f.run(move(0, 0), body);
        CHECK(a == "a");
        CHECK(value == 598);
        CHECK_FALSE(ra.focused);
        CHECK(lost == 1);
    }

    TEST_CASE("a core text field typed into in a toolkit window: the focused button it was clicked from takes no "
              "Space") {
        menu_frames f;
        std::string b = "b";
        nkx::edit_result rb;
        int pressed = 0;
        struct nk_rect button{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    button = nkx::next_widget_bounds(ui);
                    pressed += nkx::ui::button(ui, "Go") ? 1 : 0;
                }
                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // the button focused
        f.run(move(0, 0), body);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        REQUIRE(rb.focused);
        hit(*f.ui, K::space); // as a backend sends it: to the toolkit and to Nuklear
        f.run([](nk_context* c) { nk_input_char(c, ' '); }, body);
        f.run(move(0, 0), body);
        CHECK(pressed == 0);
        CHECK(b == "b ");
        CHECK(rb.focused);
        (void) button;
    }

    TEST_CASE("a toolkit field Tabbed away from, forward or back, tells focus_lost once") {
        menu_frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        int lost_a = 0;
        int lost_b = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    ra = nkx::ui::edit(ui, "a", a);
                    lost_a += ra.focus_lost ? 1 : 0;
                }
                nkx_row(ui, 28, 1) {
                    rb = nkx::ui::edit(ui, "b", b);
                    lost_b += rb.focus_lost ? 1 : 0;
                }
            }
        };
        const auto frames = [&](int n) {
            for (int k = 0; k < n; ++k) {
                f.run(move(0, 0), body);
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        hit(*f.ui, K::tab);
        frames(3);
        REQUIRE(ra.focused);
        hit(*f.ui, K::tab);
        frames(3);
        CHECK(rb.focused);
        CHECK_FALSE(ra.focused);
        CHECK(lost_a == 1);
        hit(*f.ui, K::tab, {.shift = true});
        frames(3);
        CHECK(ra.focused);
        CHECK(lost_b == 1);
        CHECK(lost_a == 1);
    }

    TEST_CASE("a click on a part of the window that takes no focus leaves the focused field as it was: typing goes "
              "on at its caret, its text not selected") {
        menu_frames f;
        std::string text = "hello";
        bool focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { focused = nkx::ui::edit(ui, "name", text).focused; }
                nkx_row(ui, 28, 1) { nkx::label(ui, "nothing to focus here"); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        const auto at_text = f.where("hello");
        REQUIRE(at_text.has_value());
        const struct nk_vec2 end{at_text->x + 200, at_text->y}; // (past the text: the caret at its end)
        f.run(at(end), body);
        f.run(press_at(end), body);
        f.run(release_at(end), body);
        f.run(move(0, 0), body);
        REQUIRE(focused);
        const struct nk_vec2 empty{200, 150};
        f.run(at(empty), body);
        f.run(press_at(empty), body);
        f.run(release_at(empty), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "helloX");
    }

    TEST_CASE("a window's default button takes Enter while no push button has the focus; a focused multi-line field "
              "keeps Enter for its new line") {
        menu_frames f;
        std::string name = "n", notes = "a";
        bool saved = false, other = false, multi = false;
        const auto body = [&](nkx::ui::context& ui) {
            saved = other = false;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit(ui, "name", name); }
                nkx_row(ui, 80, 1) {
                    if (multi) {
                        (void)nkx::ui::edit(ui, "notes", notes, {.flags = nkx::edit_box});
                    }
                }
                nkx_row(ui, 28, 2) {
                    other = static_cast<bool>(nkx::ui::button(ui, "Other"));
                    saved = static_cast<bool>(nkx::ui::button(ui, "Save", {.is_default = true}));
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(saved);
        CHECK_FALSE(other);
        // A multi-line field focused: Enter is its own
        multi = true;
        f.run(move(0, 0), body);
        const auto notes_at = f.where("a");
        REQUIRE(notes_at.has_value());
        f.run(press_at(*notes_at), body);
        f.run(release_at(*notes_at), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK_FALSE(saved);
    }

    TEST_CASE("a core field typed into, in a window with a default button: a multi-line one (the wrapper's) keeps "
              "Enter for its new line (a string's or a text_editor's), as the toolkit's own does; a single-line one, "
              "one committing on Enter, or a raw Nuklear one (which can't tell) lets Enter press the default button") {
        enum class kind { box, editor_box, field, committing_box, raw_box };
        for (const kind k : {kind::box, kind::editor_box, kind::field, kind::committing_box, kind::raw_box}) {
            for (const bool core_after : {true, false}) { // (after the button: what the field told last frame)
                CAPTURE(static_cast<int>(k));
                CAPTURE(core_after);
                menu_frames f;
                std::string notes = "a";
                nkx::text_editor editor{"a"};
                std::array<char, 32> raw{'a'};
                int raw_len = 1;
                bool saved = false;
                bool committed = false;
                float fx = 0;
                float fy = 0;
                const auto core_field = [&](nkx::ui::context& ui) {
                    nkx_row(ui, 80, 1) {
                        if (k == kind::raw_box) {
                            const struct nk_rect at = nk_widget_bounds(ui.native());
                            fx = at.x;
                            fy = at.y;
                            (void)nk_edit_string(ui.native(), NK_EDIT_BOX, raw.data(), &raw_len,
                                                 static_cast<int>(raw.size()), nk_filter_default);
                        } else if (k == kind::editor_box) {
                            const nkx::edit_result r = nkx::edit(ui, {.flags = nkx::edit_box}, editor);
                            fx = r.bounds.x;
                            fy = r.bounds.y;
                        } else {
                            const nkx::flags<nkx::edit_flags> flags =
                                k == kind::box     ? nkx::edit_box
                                : k == kind::field ? nkx::edit_field
                                                   : nkx::edit_box | nkx::edit_flags::commit_on_enter;
                            const nkx::edit_result r = nkx::edit(ui, {.flags = flags}, notes);
                            fx = r.bounds.x;
                            fy = r.bounds.y;
                            committed = committed || r.committed;
                        }
                    }
                };
                const auto body = [&](nkx::ui::context& ui) {
                    nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                        if (!core_after) {
                            core_field(ui);
                        }
                        nkx_row(ui, 28, 1) {
                            saved = static_cast<bool>(nkx::ui::button(ui, "Save", {.is_default = true}));
                        }
                        if (core_after) {
                            core_field(ui);
                        }
                    }
                };
                f.run(move(0, 0), body);
                nkx::ui::activate_window(*f.ui, "W");
                f.run(move(0, 0), body);
                f.run(press(fx + 10, fy + 5), body);
                f.run(release(fx + 10, fy + 5), body);
                f.run(typed('x'), body);
                f.run(move(0, 0), body);
                hit(*f.ui, K::enter); // as a backend sends it: to the toolkit and to Nuklear
                f.run(key(NK_KEY_ENTER, true), body);
                const bool pressed = saved;
                f.run(key(NK_KEY_ENTER, false), body);
                const std::string text = k == kind::raw_box      ? std::string(raw.data(), static_cast<std::size_t>(raw_len))
                                         : k == kind::editor_box ? std::string(editor.text())
                                                                 : notes;
                const bool keeps_enter = k == kind::box || k == kind::editor_box;
                CHECK(text.find('x') != std::string::npos); // (typed into: it had the keys)
                CHECK(pressed == !keeps_enter);
                CHECK((text.find('\n') != std::string::npos) == (keeps_enter || k == kind::raw_box));
                CHECK(committed == (k == kind::committing_box));
            }
        }
    }

    TEST_CASE("a raw Nuklear field that takes a core multi-line field's identity, and its keys, doesn't keep Enter "
              "for it once a frame has gone by") {
        menu_frames f;
        std::string notes = "a";
        std::array<char, 32> raw{'r'};
        int raw_len = 1;
        bool saved = false;
        bool wrapper = true;
        nkx::rect at{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    saved = static_cast<bool>(nkx::ui::button(ui, "Save", {.is_default = true}));
                }
                nkx_row(ui, 80, 1) {
                    if (wrapper) {
                        at = nkx::edit(ui, {.flags = nkx::edit_box}, notes).bounds;
                    } else {
                        (void)nk_edit_string(ui.native(), NK_EDIT_FIELD, raw.data(), &raw_len,
                                             static_cast<int>(raw.size()), nk_filter_default);
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        f.run(press(at.x + 10, at.y + 5), body);
        f.run(release(at.x + 10, at.y + 5), body);
        hit(*f.ui, K::enter);
        f.run(key(NK_KEY_ENTER, true), body);
        CHECK_FALSE(saved); // (the wrapper's box keeps it)
        f.run(key(NK_KEY_ENTER, false), body);
        // The raw field is the window's first field now: Nuklear's keys go to it
        wrapper = false;
        f.run(move(0, 0), body);
        f.run(typed('q'), body);
        REQUIRE(std::string(raw.data(), static_cast<std::size_t>(raw_len)).find('q') != std::string::npos);
        hit(*f.ui, K::enter);
        f.run(key(NK_KEY_ENTER, true), body);
        CHECK(saved);
    }

    TEST_CASE("any_modal_open answers as the frame goes: from where a modal opened this frame is built, and between "
              "frames (§32.5)") {
        menu_frames f;
        bool open = false, before = false, after = false;
        const auto body = [&](nkx::ui::context& ui) {
            before = nkx::ui::any_modal_open(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
            after = nkx::ui::any_modal_open(ui);
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(after);
        CHECK_FALSE(nkx::ui::any_modal_open(*f.ui));
        open = true;
        f.run(move(0, 0), body);
        CHECK_FALSE(before);
        CHECK(after); // (the frame it opened)
        CHECK(nkx::ui::any_modal_open(*f.ui));
        f.run(move(0, 0), body);
        CHECK(before);
        open = false;
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::any_modal_open(*f.ui)); // (between frames: the last frame's, none)
    }

    TEST_CASE("two labels with one text and their own identities are two focus targets (one would trap: §32.2); "
              "the first's letter goes to its field") {
        menu_frames f;
        std::string first, second;
        bool first_focused = false, second_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:", {.identity = "name1"});
                    first_focused = nkx::ui::edit(ui, "first", first).focused;
                }
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:", {.identity = "name2"});
                    second_focused = nkx::ui::edit(ui, "second", second).focused;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::character, {.alt = true}, U'N');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(first_focused);
        CHECK_FALSE(second_focused);
    }

    TEST_CASE("Tab and Shift+Tab move the focus in build order; Space and Enter press the focused button") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab); // nothing focused: the first stop
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "alpha");
        hit(*f.ui, K::tab);
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "beta");
        hit(*f.ui, K::tab, {.shift = true});
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "alpha");
        hit(*f.ui, K::tab, {.shift = true}); // wraps to the last stop: the check box
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.check);
    }

    TEST_CASE("mnemonics: Alt+letter presses a control; a label's letter focuses the field after it") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::character, {.alt = true}, 'G');
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "gamma");
        hit(*f.ui, K::character, {.alt = true}, 'N');
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.focused_name);
        // A plain letter outside a modal is no mnemonic
        hit(*f.ui, K::character, {}, 'B');
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed.empty());
    }

    TEST_CASE("a text field focused by the keyboard has its text selected: typing replaces it") {
        menu_frames f;
        form s;
        s.name = "old";
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::character, {.alt = true}, 'N');
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        REQUIRE(s.focused_name);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, std::ref(s));
        CHECK(s.name == "x");
    }

    TEST_CASE("a click focuses what it hits") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        const auto beta = f.where("Beta");
        REQUIRE(beta.has_value());
        f.run(press_at(*beta), std::ref(s));
        f.run(release_at(*beta), std::ref(s));
        CHECK(s.pressed == "beta");
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "beta");
    }

    TEST_CASE("shortcuts: the keys with exactly their modifiers, once") {
        menu_frames f;
        int opened = 0;
        const auto body = [&](nkx::ui::context& ui) {
            if (nkx::ui::take_key(ui, "Ctrl+O")) ++opened;
            if (nkx::ui::take_key(ui, "Ctrl+O")) ++opened; // used up by the first
        };
        hit(*f.ui, K::character, {.ctrl = true}, 'O');
        f.run(move(0, 0), body);
        CHECK(opened == 1);
        hit(*f.ui, K::character, {.shift = true, .ctrl = true}, 'O');
        f.run(move(0, 0), body);
        CHECK(opened == 1);
        f.run(move(0, 0), body);
        CHECK(opened == 1);
    }

    TEST_CASE("a dialog opened again starts at its first stop, not where its focus was when it closed") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 120}}) {
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // to Cancel
        f.run(move(0, 0), body);
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // Nuklear frees the closed dialog's window
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        CHECK(pressed == 0); // OK
    }

    TEST_CASE("a modal takes the focus: its first stop; Enter presses the focused button, not the default") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 120}}) {
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // focused: OK, its first stop
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(pressed == 1);
        pressed = -1;
        hit(*f.ui, K::character, {}, 'O'); // a plain letter is a mnemonic in a modal
        f.run(move(0, 0), body);
        CHECK(pressed == 0);
    }

    TEST_CASE("list keys: Down moves and selects, Shift extends, Enter activates, End scrolls to the end") {
        menu_frames f;
        nkx::ui::list_state files;
        int activated = -1;
        int last_built = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "files", files, 500, {.height = 200, .multi = true}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        last_built = i;
                        if (nkx::ui::list_row(ui, i, {std::to_string(i)}).activated) activated = i;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // the list is the only stop
        f.run(move(0, 0), body);
        hit(*f.ui, K::down);
        f.run(move(0, 0), body);
        hit(*f.ui, K::down);
        f.run(move(0, 0), body);
        CHECK(files.focus_row == 1);
        CHECK(files.selection == std::vector<int>{1});
        hit(*f.ui, K::down, {.shift = true});
        f.run(move(0, 0), body);
        CHECK(files.selection == std::vector<int>{1, 2});
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(activated == 2);
        hit(*f.ui, K::end);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // scrolled from this frame on
        CHECK(files.focus_row == 499);
        CHECK(last_built == 499);
    }

    TEST_CASE("tab bar keys: Ctrl+Tab anywhere in the window; Left and Right when it has the focus") {
        menu_frames f;
        int tab = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                tab = nkx::ui::tab_bar(ui, "tabs", {"One", "Two", "Three"});
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab, {.ctrl = true});
        f.run(move(0, 0), body);
        CHECK(tab == 1);
        hit(*f.ui, K::tab, {.shift = true, .ctrl = true});
        f.run(move(0, 0), body);
        CHECK(tab == 0);
        hit(*f.ui, K::tab); // focus the bar
        f.run(move(0, 0), body);
        hit(*f.ui, K::right);
        f.run(move(0, 0), body);
        hit(*f.ui, K::right);
        f.run(move(0, 0), body);
        CHECK(tab == 2);
        hit(*f.ui, K::right); // no further
        f.run(move(0, 0), body);
        CHECK(tab == 2);
    }

    TEST_CASE("menus by keyboard: Alt lights the bar; arrows, Enter, Escape; Alt+letter; letters; submenus") {
        menu_frames f;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menu_at(ui, "sys", nk_rect(2, 2, 16, 16), {.group = "bar", .system_box = true}) {
                    if (nkx::ui::menu_item(ui, "&Close")) chosen = "close";
                }
                nkx_ui_menu_at(ui, "&File", nk_rect(20, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) chosen = "open";
                    nkx::ui::menu_separator(ui);
                    nkx_ui_submenu(ui, "&Recent") {
                        if (nkx::ui::menu_item(ui, "&1 a.txt")) chosen = "a";
                    }
                    if (nkx::ui::menu_item(ui, "E&xit")) chosen = "exit";
                }
                nkx_ui_menu_at(ui, "&Edit", nk_rect(60, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Undo")) chosen = "undo";
                }
            }
        };
        const auto step = [&](K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
            hit(*f.ui, k, mods, ch);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        f.ui->key_event(K::alt, true);
        f.ui->key_event(K::alt, false); // Alt alone
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar")); // the first title that isn't a system box
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        step(K::right);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&Edit", "bar"));
        step(K::down);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Edit", "bar"));
        f.run(move(0, 0), body); // laid out: its first item highlighted
        step(K::enter);
        CHECK(chosen == "undo");

        // Alt+letter opens a title; a letter chooses its item
        chosen.clear();
        step(K::character, {.alt = true}, 'F');
        CHECK(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        f.run(move(0, 0), body);
        step(K::character, {}, 'X');
        CHECK(chosen == "exit");

        // Down skips the separator; Right opens the submenu, Left closes it; Escape goes back to the bar, then off
        chosen.clear();
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::down); // Open -> Recent
        step(K::right);
        f.run(move(0, 0), body);
        step(K::enter);
        CHECK(chosen == "a");
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::escape);
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));
        step(K::escape);
        CHECK_FALSE(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));

        // Right at the end of a menu moves to the next title; Alt+Space opens the system box; F10 is Alt
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::right);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Edit", "bar"));
        step(K::escape);
        step(K::escape);
        step(K::space, {.alt = true});
        CHECK(nkx::ui::is_menu_open(*f.ui, "sys", "bar"));
        step(K::escape);
        step(K::escape);
        step(K::f10);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));
    }
}

TEST_SUITE("ui::menu") {
    TEST_CASE("F10 is the menu key only: it lights the window's menu bar and the window's take_key doesn't see it; "
              "without a bar it is the application's key (§31.10)") {
        for (const bool bar : {true, false}) {
            CAPTURE(bar);
            menu_frames f;
            int f10 = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    if (bar) {
                        nkx_ui_menubar(ui) {
                            nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "E&xit"); }
                        }
                    }
                    f10 += nkx::ui::take_key(ui, "F10") ? 1 : 0;
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.ui->key_event(nkx::ui::key::f10);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "W") == bar);
            CHECK(f10 == (bar ? 0 : 1));
            // Again: the bar goes out
            f.ui->key_event(nkx::ui::key::f10);
            f.run(move(0, 0), body);
            CHECK_FALSE(nkx::ui::is_menu_lit(*f.ui, "&File", "W"));
            CHECK(f10 == (bar ? 0 : 2));
        }
    }
}

TEST_SUITE("ui::combo_box") {
    namespace {
        struct combo_form {
            std::vector<std::string> items{"Accessories", "Games", "Main", "StartUp"};
            int selected = 0;
            int changes = 0;
            void operator()(nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (nkx::ui::combo_box(ui, "groups", selected, items, {.visible_rows = 3})) {
                            ++changes;
                        }
                    }
                }
            }
        };
    }

    TEST_CASE("a click drops the list down; a click on an item chooses it") {
        menu_frames f;
        combo_form s;
        f.run(move(0, 0), std::ref(s));
        f.run(press(100, 10), std::ref(s));
        f.run(release(100, 10), std::ref(s));
        f.run(move(100, 10), std::ref(s));
        const auto games = f.where("Games");
        REQUIRE(games.has_value());
        CHECK_FALSE(f.where("StartUp").has_value()); // three rows show
        f.run(at(*games), std::ref(s));
        f.run(press_at(*games), std::ref(s));
        f.run(release_at(*games), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1);
        CHECK(s.changes == 1);
        CHECK_FALSE(f.where("Main").has_value()); // the list is up
    }

    TEST_CASE("keys: Down chooses in the box; Alt+Down drops it, Down and Enter choose; Escape takes it up") {
        menu_frames f;
        combo_form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab);
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1);
        hit(*f.ui, K::down, {.alt = true});
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1); // the highlight moved, not the choice
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 2);
        hit(*f.ui, K::f4);
        f.run(move(0, 0), std::ref(s));
        CHECK(f.ui->wants_escape());
        f.ui->key_escape();
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK_FALSE(f.ui->wants_escape());
        CHECK(s.selected == 2);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("under a modal, Alt+letter is the dialog's, not a menu title's declared outside the windows") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        bool field_focused = false;
        std::string text;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "&File", nk_rect(0, 0, 40, 20)) {
                (void)nkx::ui::menu_item(ui, "&New");
            }
            nkx_ui_dialog(ui, "D", open, {.size = {300, 140}}) {
                nkx_row(ui, 20, 1) { nkx::ui::label(ui, "&File Name:"); }
                nkx_row(ui, 28, 1) { field_focused = nkx::ui::edit(ui, "file", text).focused; }
                (void)nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1});
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // off the field
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(field_focused);
        hit(*f.ui, K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(field_focused);
        CHECK_FALSE(nkx::ui::any_menu_open(*f.ui));
    }

    TEST_CASE("Tab into a text field shorter than the one before: its own text is selected") {
        // Nuklear's field takes its selection from its window's edit state and asserts on one past its text
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        std::string command = "NOTEPAD.EXE", directory, key = "ab";
        bool directory_focused = false, command_focused = false, key_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 160}}) {
                nkx_row(ui, 28, 1) { command_focused = nkx::ui::edit(ui, "command", command).focused; }
                nkx_row(ui, 28, 1) { directory_focused = nkx::ui::edit(ui, "directory", directory).focused; }
                nkx_row(ui, 28, 1) { key_focused = nkx::ui::edit(ui, "key", key).focused; }
            }
        };
        const auto frames = [&] {
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
        };
        frames();
        REQUIRE(command_focused); // the dialog's first field, its text selected
        hit(*f.ui, K::tab);
        frames();
        CHECK(directory_focused); // empty: nothing selected past its end
        hit(*f.ui, K::tab, {.shift = true});
        frames();
        REQUIRE(command_focused);
        hit(*f.ui, K::tab);
        hit(*f.ui, K::tab);
        frames();
        REQUIRE(key_focused);
        const struct nk_window* d = nk_window_find(&f.ctx, "D");
        CHECK(d->edit.sel_start == 0); // its own two letters
        CHECK(d->edit.sel_end == 2);
        CHECK(d->edit.cursor == 2);
    }

    TEST_CASE("a text field the application focuses (set_focus) keeps the selection within its own text") {
        menu_frames f;
        std::string long_text = "NOTEPAD.EXE", short_text = "ab";
        bool focus_short = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "long", long_text); }
                if (focus_short) {
                    nkx::ui::set_focus(ui, "short");
                }
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "short", short_text); }
            }
        };
        f.run(move(0, 0), body);
        f.run(at(nk_vec2(50, 20)), body);
        f.run(press(50, 20), body); // the long field, by the mouse
        f.run(release(50, 20), body);
        nk_window_find(&f.ctx, "W")->edit.sel_start = 0; // all of it selected
        nk_window_find(&f.ctx, "W")->edit.sel_end = 11;
        nk_window_find(&f.ctx, "W")->edit.cursor = 11;
        focus_short = true;
        f.run(move(0, 0), body);
        focus_short = false;
        f.run(move(0, 0), body);
        CHECK(nk_window_find(&f.ctx, "W")->edit.sel_end <= 2);
        CHECK(nk_window_find(&f.ctx, "W")->edit.cursor <= 2);
    }
}

TEST_SUITE("ui::edit_combo") {
    TEST_CASE("an edit_combo first on a grid's next line is its cell, as its field's group is placed") {
        // (a window of a fractional width: the line's offset has a fraction, which nk_widget_bounds would take into
        // the box's width)
        ui_test::menu_frames f;
        std::string text;
        bool measure = true;
        struct nk_rect cell{};
        nkx::widget_result combo{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 301.25f, 300), nkx::window_flags::no_scrollbar) {
                nkx_grid(ui, 28, nkx::ratio(0.3f), nkx::fill) {
                    (void) nkx::ui::edit_combo(ui, "first", text, {"a"});
                    (void) nkx::ui::edit_combo(ui, "second", text, {"a"});
                    if (measure) {
                        cell = test_support::placed_group(ui.ref().native());
                    } else {
                        combo = nkx::ui::edit_combo(ui, "third", text, {"a"});
                    }
                }
            }
        };
        f.run(test_support::no_input, body);
        measure = false;
        f.run(test_support::no_input, body);
        // The box is that cell as nk_widget gives a widget it (a combo_box's): cut to whole pixels
        const auto whole = [](float v) { return static_cast<float>(static_cast<int>(v)); };
        CHECK(combo.bounds.x == whole(cell.x));
        CHECK(combo.bounds.y == whole(cell.y));
        CHECK(combo.bounds.w == whole(cell.w));
    }

    namespace {
        /// Where a press lands on an edit_combo: its text field (focused, the list up), its button (the list
        /// down), or neither
        enum class combo_part { none, field, button };

        /// An edit_combo in a window at `window_at` (a fractional place by default), the `target`th of three in a
        /// grid (the third first on its next line, the second in its fill column), pressed at (x, y) in fresh frames;
        /// `painter` draws it if given. The box, and where the press landed.
        std::pair<struct nk_rect, combo_part> press_combo(int x, int y, const nkx::ui::control_painter* painter,
                                                          struct nk_vec2 window_at = {0.3f, 0.6f}, int target = 3) {
            menu_frames f;
            if (painter != nullptr) {
                f.ui->set_control_painter(painter);
            }
            std::string text;
            nkx::widget_result combo{};
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(window_at.x, window_at.y, 301, 300), nkx::window_flags::no_scrollbar) {
                    nkx_grid(ui, 28, nkx::ratio(0.3f), nkx::fill) {
                        int n = 0;
                        for (const char* combo_name : {"first", "second", "third"}) {
                            const bool pressed = ++n == target;
                            const nkx::widget_result r = nkx::ui::edit_combo(ui, combo_name, text,
                                                                             {pressed ? "item" : "x"});
                            if (pressed) {
                                combo = r;
                            }
                        }
                    }
                }
            };
            f.run(move(0, 0), body);
            nkx::ui::activate_window(*f.ui, "W");
            f.run(move(static_cast<float>(x), static_cast<float>(y)), body);
            f.run(press(static_cast<float>(x), static_cast<float>(y)), body);
            f.run(release(static_cast<float>(x), static_cast<float>(y)), body);
            f.run(move(static_cast<float>(x), static_cast<float>(y)), body);
            if (painter != nullptr) {
                f.ui->set_control_painter(nullptr);
            }
            const combo_part part = f.where("item").has_value() ? combo_part::button
                                    : f.ui->text_focus().has_value() ? combo_part::field
                                                                     : combo_part::none;
            return {combo.bounds, part};
        }

        /// The default painter with the text field at the right: the button is the square left of it
        struct field_at_right : nkx::ui::control_painter {
            [[nodiscard]] nkx::rect edit_combo_field(nkx::rect box) const override {
                return nk_rect(box.x + box.h, box.y, std::max(0.0f, box.w - box.h), box.h);
            }
        };
    }

    TEST_CASE("an edit_combo at a fractional place: its field and button share its box, column by column, row by "
              "row; nothing past it answers") {
        const struct nk_rect box = press_combo(0, 0, nullptr).first;
        REQUIRE(box.w > 40);
        const int mid_y = static_cast<int>(box.y + box.h / 2);
        std::vector<combo_part> columns;
        for (int x = static_cast<int>(box.x) - 2; x < static_cast<int>(box.x + box.w) + 2; ++x) {
            CAPTURE(x);
            const combo_part part = press_combo(x, mid_y, nullptr).second;
            const bool in_box = static_cast<float>(x) >= box.x && static_cast<float>(x) < box.x + box.w;
            if (!in_box) {
                CHECK(part == combo_part::none);
            }
            if (in_box) {
                columns.push_back(part);
            }
        }
        // The window's clip starts at its fractional left: the box's first column is outside it, and nothing there
        // answers. Then the field, then the button, to the box's last column.
        REQUIRE(columns.size() > 2);
        CHECK(columns.front() == combo_part::none);
        const auto field_end = std::find_if(columns.begin() + 1, columns.end(),
                                            [](combo_part p) { return p != combo_part::field; });
        CHECK(field_end - columns.begin() > 10);
        CHECK(std::all_of(field_end, columns.end(), [](combo_part p) { return p == combo_part::button; }));
        CHECK(columns.end() - field_end == static_cast<std::ptrdiff_t>(box.h)); // the default's square button
        // Row by row, the field's column is the field and the button's the button, where anything answers: the box
        // inside the window's clip, the field's row cut to the group's whole pixels
        const int field_x = static_cast<int>(box.x) + 10;
        const int button_x = static_cast<int>(box.x + box.w) - 2;
        int field_rows = 0;
        for (int y = static_cast<int>(box.y) - 2; y < static_cast<int>(box.y + box.h) + 2; ++y) {
            CAPTURE(y);
            const combo_part on_field = press_combo(field_x, y, nullptr).second;
            const combo_part on_button = press_combo(button_x, y, nullptr).second;
            CHECK(on_field != combo_part::button);
            CHECK(on_button != combo_part::field);
            field_rows += on_field == combo_part::field ? 1 : 0;
            const bool in_box = static_cast<float>(y) >= box.y && static_cast<float>(y) < box.y + box.h;
            if (!in_box) {
                CHECK(on_field == combo_part::none);
                CHECK(on_button == combo_part::none);
            }
        }
        CHECK(field_rows >= static_cast<int>(box.h) - 2);
    }

    TEST_CASE("an edit_combo scrolled out of view still counts: the fields after it keep their identities and "
              "keys") {
        menu_frames f;
        std::string e = "combo";
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        struct nk_scroll scroll{0, 0};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 80, 1) {
                    if (nk_group_scrolled_begin(ui.native(), &scroll, "g", NK_WINDOW_NO_SCROLLBAR) != 0) {
                        nkx_row(ui, 28, 1) { (void) nkx::ui::edit_combo(ui, "e", e, {"one", "two"}); }
                        nkx_row(ui, 28, 1) { ra = nkx::ui::edit(ui, "a", a); }
                        nkx_row(ui, 28, 1) { rb = nkx::ui::edit(ui, "b", b); }
                        nk_group_scrolled_end(ui.native());
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const float x = ra.bounds.x + 10;
        const float y = ra.bounds.y + ra.bounds.h / 2;
        f.run(press(x, y), body);
        f.run(release(x, y), body);
        REQUIRE(ra.focused);
        f.run(typed('x'), body);
        REQUIRE(a == "ax");
        scroll.y = 34; // the combo out of view, a and b in it
        f.run(typed('y'), body);
        CHECK(ra.focused);
        CHECK_FALSE(ra.focus_lost);
        CHECK_FALSE(rb.focused);
        f.run(typed('z'), body);
        CHECK(a == "axyz");
        CHECK(b == "b");
        CHECK(e == "combo");
    }

    TEST_CASE("a field focused, scrolled out of view and back, takes the keys in its first frame back: an "
              "edit_combo's as an edit's") {
        for (const bool combo : {false, true}) {
            CAPTURE(combo);
            menu_frames f;
            std::string e = "combo";
            std::string a = "a";
            std::string b = "b";
            struct nk_rect at{};
            struct nk_scroll scroll{0, 0};
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 80, 1) {
                        if (nk_group_scrolled_begin(ui.native(), &scroll, "g", NK_WINDOW_NO_SCROLLBAR) != 0) {
                            nkx_row(ui, 28, 1) {
                                at = combo ? nkx::ui::edit_combo(ui, "e", e, {"one", "two"}).bounds
                                           : nkx::ui::edit(ui, "e", e).bounds;
                            }
                            nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "a", a); }
                            nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "b", b); }
                            nk_group_scrolled_end(ui.native());
                        }
                    }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            const float x = at.x + 10; // (after the text's first glyph, in the field)
            const float y = at.y + at.h / 2;
            f.run(press(x, y), body);
            f.run(release(x, y), body);
            f.run(typed('x'), body);
            REQUIRE(e == "cxombo");
            scroll.y = 34; // out of view: the keys go nowhere
            f.run(typed('y'), body);
            f.run(typed('z'), body);
            scroll.y = 0;
            f.run(typed('1'), body);
            f.run(typed('2'), body);
            CHECK(e == "cx12ombo");
            CHECK(a == "a");
            CHECK(b == "b");
        }
    }

    TEST_CASE("an edit_combo in a grid's fill column, from a fractional place: a press on the field's painted edge "
              "the field can't take drops no list") {
        for (const struct nk_vec2 window_at : {nk_vec2(0, 0), nk_vec2(0, 0.6f), nk_vec2(0.3f, 0.6f)}) {
            CAPTURE(window_at.x);
            CAPTURE(window_at.y);
            const struct nk_rect box = press_combo(0, 0, nullptr, window_at, 2).first;
            REQUIRE(box.w > 40);
            const int field_x = static_cast<int>(box.x) + 10;
            const int mid_y = static_cast<int>(box.y + box.h / 2);
            // The field's first column and first row: the field's, or no one's
            CHECK(press_combo(static_cast<int>(box.x), mid_y, nullptr, window_at, 2).second != combo_part::button);
            CHECK(press_combo(field_x, static_cast<int>(box.y), nullptr, window_at, 2).second != combo_part::button);
            CHECK(press_combo(field_x, mid_y, nullptr, window_at, 2).second == combo_part::field);
            CHECK(press_combo(static_cast<int>(box.x + box.w) - 2, mid_y, nullptr, window_at, 2).second ==
                  combo_part::button);
        }
    }

    TEST_CASE("an edit_combo whose painter puts the field at the right: the rest of the box, at the left, is the "
              "button") {
        const field_at_right painter;
        const struct nk_rect box = press_combo(0, 0, &painter).first;
        const int mid_y = static_cast<int>(box.y + box.h / 2);
        CHECK(press_combo(static_cast<int>(box.x + box.h / 2), mid_y, &painter).second == combo_part::button);
        CHECK(press_combo(static_cast<int>(box.x + box.w / 2), mid_y, &painter).second == combo_part::field);
        CHECK(press_combo(static_cast<int>(box.x + box.w) - 2, mid_y, &painter).second == combo_part::field);
    }

    namespace {
        struct history_form {
            std::vector<std::string> items{"calc", "notepad", "write"};
            std::string text;
            int changes = 0;
            void operator()(nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (nkx::ui::edit_combo(ui, "open", text, items, {.visible_rows = 2})) {
                            ++changes;
                        }
                    }
                }
            }
        };
    }

    TEST_CASE("a click on the button drops the history down; a click on an item puts it in the text") {
        menu_frames f;
        history_form s;
        f.run(move(0, 0), std::ref(s));
        const struct nk_vec2 button{390, 10}; // the default painter's square button, at the right
        f.run(at(button), std::ref(s));
        f.run(press_at(button), std::ref(s));
        f.run(release_at(button), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        const auto notepad = f.where("notepad");
        REQUIRE(notepad.has_value());
        CHECK_FALSE(f.where("write").has_value()); // two rows show
        f.run(at(*notepad), std::ref(s));
        f.run(press_at(*notepad), std::ref(s));
        f.run(release_at(*notepad), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad");
        CHECK(s.changes == 1);
        CHECK_FALSE(f.where("calc").has_value()); // the list is up
    }

    TEST_CASE("keys: typing edits; Down steps into the text; Alt+Down drops it, Down and Enter choose") {
        menu_frames f;
        history_form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab); // the field
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "calc"); // nothing matched: the first
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad");
        hit(*f.ui, K::down, {.alt = true});
        f.run(move(0, 0), std::ref(s));
        CHECK(f.ui->wants_escape()); // down, "notepad" highlighted
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad"); // the highlight moved, not the text
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "write");
        CHECK_FALSE(f.ui->wants_escape());
        // The text field takes typing (Nuklear's keys): the chosen text is selected, typing replaces it
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "x");
    }
}

TEST_SUITE("ui::keyboard in any script") {
    TEST_CASE("upper case and mnemonics: Latin, Latin-1, Greek, Cyrillic") {
        using nkx::ui::upper_case;
        CHECK(upper_case(U'q') == U'Q');
        CHECK(upper_case(U'é') == U'É');
        CHECK(upper_case(U'÷') == U'÷');
        CHECK(upper_case(U'ł') == U'Ł');
        CHECK(upper_case(U'ω') == U'Ω');
        CHECK(upper_case(U'ς') == U'Σ');
        CHECK(upper_case(U'п') == U'П');
        CHECK(upper_case(U'ё') == U'Ё');
        CHECK(upper_case(U'7') == U'7');
        CHECK(upper_case(U'ı') == U'I'); // Turkish dotless; the dotted İ stays
        CHECK(upper_case(U'İ') == U'İ');
        CHECK(upper_case(U'ϊ') == U'Ϊ');
        CHECK(upper_case(U'ӏ') == U'Ӏ');
        CHECK(upper_case(U'ĸ') == U'ĸ');
        CHECK(nkx::ui::mnemonic_of("&Программы") == U'П');
        CHECK(nkx::ui::mnemonic_of("Вы&ход") == U'Х');
        CHECK(nkx::ui::mnemonic_of("&File") == U'F');
        CHECK(nkx::ui::mnemonic_of("R&&D") == 0);
        // The scanning rules (§20.2): && is a literal &, the first &X marks X, a trailing & stays
        CHECK(nkx::ui::without_mnemonic("R&&D") == "R&D");
        CHECK(nkx::ui::without_mnemonic("&a&b") == "ab");
        CHECK(nkx::ui::mnemonic_of("&a&b") == U'A');
        CHECK(nkx::ui::without_mnemonic("a&") == "a&");
        CHECK(nkx::ui::mnemonic_of("a&") == 0);
        CHECK(nkx::ui::without_mnemonic("&&&x") == "&x");
        CHECK(nkx::ui::mnemonic_of("&&&x") == U'X');
        CHECK(nkx::ui::mnemonic_of("&\xC3&\xA9") == 0); // a letter broken by a mark: none, wherever it is asked
    }

    TEST_CASE("a Cyrillic mnemonic: Alt+the layout's letter presses the button; the key's Latin letter doesn't") {
        menu_frames f;
        bool exit = false, done = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 2) {
                    done = nkx::ui::button(ui, "&Done") || done;
                    exit = nkx::ui::button(ui, "&Выход") || exit;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::character, {.alt = true}, U'ж'); // a letter no button has
        f.run(move(0, 0), body);
        CHECK_FALSE(exit);
        // A Russian layout's D key: "В", its Latin letter D
        f.ui->key_event(K::character, true, {.alt = true}, U'в', U'D');
        f.ui->key_event(K::character, false, {.alt = true}, U'в', U'D');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(exit);
        CHECK_FALSE(done);
    }

    TEST_CASE("a Cyrillic menu: Alt+letter opens its title, a letter chooses an item") {
        menu_frames f;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menu_at(ui, "&Файл", nk_rect(2, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Открыть")) chosen = "open";
                    if (nkx::ui::menu_item(ui, "В&ыход")) chosen = "exit";
                }
            }
        };
        const auto step = [&](nkx::ui::modifiers mods, char32_t ch) {
            hit(*f.ui, K::character, mods, ch);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        step({.alt = true}, U'ф');
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Файл", "bar"));
        f.run(move(0, 0), body);
        step({}, U'ы');
        f.run(move(0, 0), body);
        CHECK(chosen == "exit");
    }

    TEST_CASE("a shortcut matches the layout's letter or, on another script's layout, the key's Latin letter") {
        menu_frames f;
        int latin = 0, cyrillic = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                if (nkx::ui::take_key(ui, "Ctrl+O")) ++latin;
                if (nkx::ui::take_key(ui, "Ctrl+Ж")) ++cyrillic;
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(K::character, true, {.ctrl = true}, U'щ', U'O'); // Ctrl and the O key, on a Russian layout
        f.ui->key_event(K::character, false, {.ctrl = true}, U'щ', U'O');
        f.run(move(0, 0), body);
        CHECK(latin == 1);
        hit(*f.ui, K::character, {.ctrl = true}, U'ж');
        f.run(move(0, 0), body);
        CHECK(cyrillic == 1);
        CHECK(latin == 1);
    }
}

TEST_SUITE("ui::edit_combo with Nuklear's keys") {
    TEST_CASE("Down steps into the text, all of it selected, though Nuklear's field gets the key too (as from SDL)") {
        menu_frames f;
        std::vector<std::string> items{"calc", "notepad"};
        std::string text;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::edit_combo(ui, "open", text, items); }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // The backend reports the key to the toolkit and to Nuklear alike
        hit(*f.ui, K::down);
        f.run([](nk_context* ctx) {
            nk_input_key(ctx, NK_KEY_DOWN, nk_true);
        }, body);
        f.run([](nk_context* ctx) {
            nk_input_key(ctx, NK_KEY_DOWN, nk_false);
        }, body);
        REQUIRE(text == "calc");
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "x"); // the selection replaced, not appended to
    }

    TEST_CASE("key_event of a combination; has_keyboard is the active window's (§26.4)") {
        // Alt alone isn't a shortcut (the keyboard makes it the menu bar's key): not keys
        CHECK_FALSE(nkx::ui::keys::parse("Alt").has_value());
        CHECK_FALSE(nkx::ui::keys::parse("Ctrl+Alt").has_value());
        menu_frames f;
        bool saved = false, a_keys = false, b_keys = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                a_keys = nkx::ui::has_keyboard(ui);
                saved = nkx::ui::take_key(ui, "Ctrl+S") || saved;
            }
            nkx_window(ui, "B", nk_rect(220, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                b_keys = nkx::ui::has_keyboard(ui);
            }
        };
        f.run(move(0, 0), body);
        f.run(press(50, 50), body); // A active
        f.run(release(50, 50), body);
        f.run(move(50, 50), body);
        CHECK(a_keys);
        CHECK_FALSE(b_keys);
        f.ui->key_event("Ctrl+S");
        f.run(move(50, 50), body);
        CHECK(saved);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a focused text field keeps the keys it edits from the application's shortcuts (§28.10)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus = true, del = false, ctrl_s = false, plus = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus) {
                        nkx::ui::set_focus(ui, "t");
                    }
                    (void)nkx::ui::edit(ui, "t", text);
                }
                nkx_row(ui, 28, 1) {
                    (void)nkx::ui::button(ui, "Go");
                }
                del = nkx::ui::take_key(ui, "Del") || del;
                ctrl_s = nkx::ui::take_key(ui, "Ctrl+S") || ctrl_s;
                plus = nkx::ui::take_char(ui, '+') || plus;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.ui->key_event("Ctrl+S");
        f.ui->key_event(nkx::ui::key::character, true, {}, U'+');
        f.ui->key_event(nkx::ui::key::character, false, {}, U'+');
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(del);  // the field's
        CHECK_FALSE(plus); // the field's
        CHECK(ctrl_s);     // not a key a field edits
        focus = false;
        f.ui->key_event("Tab"); // to the button: no text field has the focus
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.run(ui_test::move(0, 0), body);
        CHECK(del);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a tab's & letter selects it and focuses the bar (§28.11)") {
        ui_test::menu_frames f;
        int current = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::tab_bar(ui, "tabs", current, {"&One", "&Two", "Th&ree"});
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Alt+R");
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(current == 2);
        f.ui->key_event("Left"); // the bar has the focus: Left goes to the tab before
        f.run(ui_test::move(0, 0), body);
        CHECK(current == 1);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("the text field's keys: Ctrl+C is the field's, Alt+Left the application's; a control taking text reads its own (§28.10 review)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus_t = true, copy = false, line_start = false, select_start = false, space = false, alt_left = false, own_back = false, app_back = false;
        bool focus_custom = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus_t) {
                        nkx::ui::set_focus(ui, "t");
                        focus_t = false;
                    }
                    (void)nkx::ui::edit(ui, "t", text);
                }
                nkx_row(ui, 28, 1) {
                    const struct nk_rect b = nkx::cell(ui).bounds;
                    if (focus_custom) {
                        nkx::ui::set_focus(ui, "hotkey");
                        focus_custom = false;
                    }
                    if (nkx::ui::focusable(ui, "hotkey", b, {.takes_text = true}).focused) {
                        own_back = nkx::ui::take_own_key(ui, nkx::ui::key::backspace) || own_back;
                    }
                }
                copy = nkx::ui::take_key(ui, "Ctrl+C") || copy;
                line_start = nkx::ui::take_key(ui, "Ctrl+B") || line_start;
                select_start = nkx::ui::take_key(ui, "Ctrl+Shift+B") || select_start;
                space = nkx::ui::take_key(ui, "Space") || space;
                alt_left = nkx::ui::take_key(ui, "Alt+Left") || alt_left;
                app_back = nkx::ui::take_key(ui, "Backspace") || app_back;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Ctrl+C");
        f.ui->key_event("Ctrl+B");
        f.ui->key_event("Ctrl+Shift+B");
        f.ui->key_event("Space");
        f.ui->key_event("Alt+Left");
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(copy);  // the field's: its copy
        CHECK_FALSE(line_start); // the backend's line start, the field's too
        CHECK_FALSE(select_start); // selecting to it: the field's
        CHECK_FALSE(space);      // typed: a space
        CHECK(alt_left);    // a field doesn't edit with it
        focus_custom = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Backspace");
        f.run(ui_test::move(0, 0), body);
        CHECK(own_back);    // the control's own
        CHECK_FALSE(app_back);
    }

    TEST_CASE("a focused text field that becomes disabled doesn't hold the application's keys back (§28.10 review)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus = true, off = false, del = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus) {
                        nkx::ui::set_focus(ui, "t");
                        focus = false;
                    }
                    nkx_disabled(ui.ref(), off) {
                        (void)nkx::ui::edit(ui, "t", text);
                    }
                }
                del = nkx::ui::take_key(ui, "Del") || del;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        off = true;
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.run(ui_test::move(0, 0), body);
        CHECK(del);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("one key API: take_key takes a shortcut, a key, or a key and its modifiers; a press matches keys (§29.3)") {
        using nkx::ui::key;
        static_assert(nkx::ui::keys(key::enter).k == key::enter);
        constexpr nkx::ui::keys ctrl_tab{key::tab, {.ctrl = true}};
        static_assert(ctrl_tab.mods.ctrl && !ctrl_tab.mods.shift);
        const nkx::ui::key_press ctrl_s{key::character, {.ctrl = true}, U'S', 0};
        CHECK(ctrl_s.matches("Ctrl+S"));
        CHECK(ctrl_s.matches({key::character, {.ctrl = true}, U's'})); // either case
        CHECK_FALSE(ctrl_s.matches("Ctrl+Shift+S"));                 // exactly its modifiers
        CHECK_FALSE(ctrl_s.matches(key::enter));
        const nkx::ui::key_press zhe{key::character, {.ctrl = true}, U'Ж', U'C'};
        CHECK(zhe.matches(u8"Ctrl+Ж"));
        CHECK(zhe.matches("Ctrl+C")); // the key's Latin letter

        ui_test::menu_frames f;
        int tabbed = 0, entered = 0, saved = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                tabbed += nkx::ui::take_key(ui, {key::tab, {.ctrl = true}}) ? 1 : 0;
                entered += nkx::ui::take_key(ui, key::enter) ? 1 : 0;
                saved += nkx::ui::take_key(ui, "Ctrl+S") ? 1 : 0;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Ctrl+Tab");
        f.ui->key_event("Enter");
        f.ui->key_event("Ctrl+S");
        f.ui->key_event("Tab"); // not Ctrl+Tab
        f.run(ui_test::move(0, 0), body);
        CHECK(tabbed == 1);
        CHECK(entered == 1);
        CHECK(saved == 1);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("has_keyboard(ui, name) at the frame's top level: the window's, not under a modal or a menu (§30.7)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        b.bounds = nk_rect(300, 0, 200, 150);
        bool modal_open = false, a_has = false, b_has = false, modal = false, open_menu = false;
        const auto body = [&](nkx::ui::context& ui) {
            a_has = nkx::ui::has_keyboard(ui, "A"); // before the windows, at the top level
            b_has = nkx::ui::has_keyboard(ui, "B");
            modal = nkx::ui::any_modal_open(ui);
            nkx_ui_window(ui, "A", a) {
                if (open_menu) {
                    nkx::ui::open_menu(ui, "m");
                    open_menu = false;
                }
                nkx_ui_menu_at(ui, "m", nk_rect(10, 40, 20, 20)) { (void)nkx::ui::menu_item(ui, "Item"); }
            }
            nkx_ui_window(ui, "B", b) {}
            nkx_ui_modal(ui, "M", modal_open, {.size = {100, 60}}) {}
        };
        f.run(ui_test::move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "A");
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(a_has);
        CHECK_FALSE(b_has);
        CHECK_FALSE(modal);
        open_menu = true; // a menu open: the window's keys wait
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(a_has);
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(a_has);
        modal_open = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(a_has); // the modal's
        CHECK(modal);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("step_selection horizontal: Left and Right step too; vertical, they don't (§30.7)") {
        ui_test::menu_frames f;
        int horizontal = 2, vertical = 2;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::step_selection(ui, horizontal, 10, 4, {.horizontal = true});
                (void)nkx::ui::step_selection(ui, vertical, 10, 4);
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Right");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 3);
        CHECK(vertical == 2); // (the first took it)
        f.ui->key_event("Left");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 2);
        f.ui->key_event("Down");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 3); // Down steps too
        const auto only_vertical = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::step_selection(ui, vertical, 10, 4);
            }
        };
        f.ui->key_event("Right");
        f.run(ui_test::move(0, 0), only_vertical);
        CHECK(vertical == 2); // a vertical list leaves Left and Right
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("next_key with a predicate takes what it accepts; the others stay (§30.7)") {
        ui_test::menu_frames f;
        std::optional<nkx::ui::key_press> ctrl_alt, rest;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                ctrl_alt = nkx::ui::next_key(ui, [](const nkx::ui::key_press& p) { return p.mods.ctrl && p.mods.alt; });
                rest = nkx::ui::next_key(ui);
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("F5");
        f.ui->key_event("Ctrl+Alt+K");
        f.run(ui_test::move(0, 0), body);
        REQUIRE(ctrl_alt.has_value());
        CHECK(ctrl_alt->matches("Ctrl+Alt+K"));
        REQUIRE(rest.has_value());
        CHECK(rest->k == nkx::ui::key::f5); // first pressed, but left for the second
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("text_focus: the toolkit field with the keyboard, its caret and flags; none while no field has it") {
        menu_frames f;
        std::string text = "hello";
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "&Go"); }
                nkx_row(ui, 28, 1) { field = nkx::ui::edit(ui, "name", text); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());

        // Tab to the field: it has the keyboard, and it is the toolkit's text focus
        for (int i = 0; i < 4 && !field.focused; ++i) {
            f.ui->key_event(K::tab, true);
            f.ui->key_event(K::tab, false);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        REQUIRE(field.caret.has_value());
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(field.caret->x));
        CHECK(focus->caret->y == doctest::Approx(field.caret->y));
        CHECK(focus->flags == nkx::edit_field);

        // Tab on to the button: no field has the keyboard
        f.ui->key_event(K::tab, true);
        f.ui->key_event(K::tab, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(field.focused);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }

    TEST_CASE("text_focus: the field in the window typing reaches; the other window's field let the keyboard go") {
        menu_frames f;
        std::string a = "aaa";
        std::string b = "bbb";
        nkx::edit_result fa{};
        nkx::edit_result fb{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 150), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { fa = nkx::ui::edit(ui, "a", a); }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 150), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { fb = nkx::ui::edit(ui, "b", b); }
            }
        };
        const auto click = [&](const nkx::edit_result& r) {
            const struct nk_vec2 mid = nk_vec2(r.bounds.x + r.bounds.w / 2, r.bounds.y + r.bounds.h / 2);
            f.run(press_at(mid), body);
            f.run(release_at(mid), body);
            f.run(at(mid), body);
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click(fb);
        click(fa); // A on top: B's field lets go, Nuklear keeping a field active in each window otherwise
        f.run([](nk_context* c) { nk_input_unicode(c, 'x'); }, body);
        f.run(move(0, 0), body);
        REQUIRE(a.find('x') != std::string::npos); // typing reaches A's field
        CHECK(b == "bbb");
        REQUIRE(fa.focused);
        CHECK_FALSE(fb.focused);
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        REQUIRE(fa.caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(fa.caret->x));
        CHECK(focus->caret->y == doctest::Approx(fa.caret->y));
    }

    TEST_CASE("text_focus: an edit_combo's field with the keyboard is the focus, its caret where Nuklear draws it") {
        menu_frames f;
        mark_caret(f.ctx);
        std::string text = "abc";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit_combo(ui, "combo", text, {"one", "two"}); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // Tabbed to, its text is all selected: Nuklear draws no caret, the insertion point is reported all the same
        REQUIRE(f.ui->text_focus().has_value());
        CHECK(f.ui->text_focus()->caret.has_value());
        CHECK_FALSE(caret_fill(f).has_value());
        f.run(key(NK_KEY_TEXT_END, true), body);
        f.run(key(NK_KEY_TEXT_END, false), body);
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        const std::optional<struct nk_rect> drawn = caret_fill(f);
        REQUIRE(drawn.has_value());
        CHECK(same_place(*focus->caret, *drawn));
    }

    TEST_CASE("text_focus: none for a number row being typed in, though Nuklear's property edit has the keyboard") {
        menu_frames f;
        int count = 5;
        nkx::widget_result row{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 200, .name_ratio = 0.4f, .row_height = 24}) {
                    row = nkx::ui::property_row(ui, "Count", count, {0, 100, 1});
                }
            }
        };
        f.run(move(0, 0), body);
        // The number's text, at the right before the arrow (the middle drags)
        const struct nk_vec2 mid = nk_vec2(row.bounds.x + row.bounds.w - 22, row.bounds.y + row.bounds.h / 2);
        f.run(press_at(mid), body);
        f.run(release_at(mid), body);
        f.run([&](nk_context* c) { nk_input_unicode(c, '7'); }, body);
        f.run(move(0, 0), body);
        bool editing = false;
        for (const struct nk_window* w = f.ctx.begin; w != nullptr; w = w->next) {
            editing = editing || w->property.active != 0;
        }
        REQUIRE(editing);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }

    TEST_CASE("text_focus: none for a read-only toolkit field with the keyboard, which still reports its caret") {
        menu_frames f;
        std::string text = "fixed";
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    field = nkx::ui::edit(ui, "name", text, {.flags = nkx::edit_field | nkx::edit_flags::read_only});
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        for (int i = 0; i < 4 && !field.focused; ++i) {
            hit(*f.ui, K::tab);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        CHECK(field.caret.has_value()); // core reports the caret of a field with the keyboard, read-only or not
        CHECK_FALSE(f.ui->text_focus().has_value());

        // It takes no text, so it keeps no editing keys from the application's shortcuts either
        int homes = 0;
        const auto with_home = [&](nkx::ui::context& ui) {
            body(ui);
            homes += nkx::ui::take_key(ui, "Home") ? 1 : 0;
        };
        hit(*f.ui, K::home);
        f.run(move(0, 0), with_home);
        CHECK(homes == 1);
    }

    TEST_CASE("text_focus: none for a toolkit field disabled while it has the keyboard") {
        menu_frames f;
        std::string text = "name";
        bool off = false;
        nkx::edit_result field{};
        int homes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    nkx_disabled(ui, off) {
                        field = nkx::ui::edit(ui, "name", text, {.flags = nkx::edit_field});
                    }
                }
            }
            homes += nkx::ui::take_key(ui, "Home") ? 1 : 0;
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        for (int i = 0; i < 4 && !field.focused; ++i) {
            hit(*f.ui, K::tab);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        REQUIRE(f.ui->text_focus().has_value());
        hit(*f.ui, K::home);
        f.run(move(0, 0), body);
        CHECK(homes == 0);                     // the field's
        off = true;
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
        hit(*f.ui, K::home);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(homes == 1);                     // the application's
    }

    TEST_CASE("text_focus: a toolkit field with the keyboard in a core popup of its window; none once it closes") {
        menu_frames f;
        mark_caret(f.ctx);
        std::string text = "abc";
        bool open = true;
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Go"); }
                nkx_popup(ui, open, "P", nkx::rect{10, 40, 300, 150}) {
                    nkx_row(ui, 28, 1) { field = nkx::ui::edit(ui, "in popup", text); }
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 mid = nk_vec2(field.bounds.x + field.bounds.w / 2, field.bounds.y + field.bounds.h / 2);
        f.run(press_at(mid), body);
        f.run(release_at(mid), body);
        f.run([&](nk_context* c) { nk_input_unicode(c, 'x'); }, body);
        f.run(move(0, 0), body);
        REQUIRE(text == "abcx"); // it has the keyboard
        REQUIRE(field.caret.has_value());
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(field.caret->x));
        CHECK(focus->caret->y == doctest::Approx(field.caret->y));
        const std::optional<struct nk_rect> drawn = caret_fill(f);
        REQUIRE(drawn.has_value());
        CHECK(same_place(*focus->caret, *drawn));

        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }
}
