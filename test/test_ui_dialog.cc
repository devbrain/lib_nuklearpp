/**
 * @file test_ui_dialog.cc
 * @brief Unit tests for the toolkit's modal windows, dialogs and message boxes
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>

#include <optional>
#include <string>
#include <type_traits>

#include "ui_frames.hh"

using namespace ui_test;

namespace {
    /// A window with a button and a menu title under a modal that has its own button and menu title
    struct scene {
        bool open = true;
        bool behind = false;
        bool inside = false;
        struct nk_vec2 seen{};   ///< the mouse as the window under the modal saw it
        bool behind_menu = false;
        bool modal_menu = false;

        void operator()(nkx::ui::context& ui) {
            nkx_window(ui, "bg", nk_rect(0, 0, 600, 400), nkx::window_flags::no_scrollbar) {
                seen = nkx::input(ui).mouse_position();
                nkx_row(ui, 300, 1) {
                    if (nkx::button(ui, "behind")) behind = true;
                }
            }
            nkx_ui_menu_at(ui, "outside", nk_rect(500, 350, 40, 20)) {
                behind_menu = true;
                (void)nkx::ui::menu_item(ui, "x");
            }
            nkx_ui_modal(ui, "Modal", open, {.size = {240, 160}}) {
                nkx_row(ui, 30, 1) {
                    if (nkx::button(ui, "Inside")) inside = true;
                }
            }
            if (open) {
                nkx_ui_menu_at(ui, "in modal", nk_rect(190, 230, 40, 20)) { // inside the centered modal
                    modal_menu = true;
                    (void)nkx::ui::menu_item(ui, "y");
                }
            }
        }
    };
}

TEST_SUITE("ui::dialog") {
    TEST_CASE("a modal: windows under it see no clicks and no mouse; the modal itself works") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        scene s;
        f.run(move(0, 0), std::ref(s)); // shown: centered at (180, 120, 240, 160)
        f.run(move(50, 50), std::ref(s));
        CHECK(s.seen.x < -1000); // hidden from the window under the modal
        f.run(press(50, 50), std::ref(s));
        f.run(release(50, 50), std::ref(s));
        CHECK_FALSE(s.behind);
        const auto inside = f.where("Inside");
        REQUIRE(inside.has_value());
        f.run(press_at(*inside), std::ref(s));
        f.run(release_at(*inside), std::ref(s));
        CHECK(s.inside);

        // Menus: a title in the modal opens, one outside doesn't
        f.run(press(510, 360), std::ref(s));
        f.run(release(510, 360), std::ref(s));
        f.run(move(510, 360), std::ref(s));
        CHECK_FALSE(s.behind_menu);
        f.run(press(200, 240), std::ref(s));
        f.run(release(200, 240), std::ref(s));
        f.run(move(200, 240), std::ref(s));
        CHECK(s.modal_menu);
    }

    TEST_CASE("Escape: the open menu first, then the modal; wants_escape says when it would act") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        scene s;
        f.run(move(0, 0), std::ref(s));
        f.run(press(200, 240), std::ref(s));
        f.run(release(200, 240), std::ref(s));
        CHECK(nkx::ui::is_menu_open(*f.ui, "in modal"));
        CHECK(f.ui->wants_escape());
        f.ui->key_escape();
        f.run(move(200, 240), std::ref(s));
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "in modal"));
        CHECK(s.open);
        f.ui->key_escape();
        f.run(move(200, 240), std::ref(s));
        CHECK_FALSE(s.open);
        f.run(move(200, 240), std::ref(s));
        CHECK_FALSE(f.ui->wants_escape());
    }

    TEST_CASE("a dialog's buttons: a click, Enter for the default one, Escape for the cancel one") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "Properties", open, {.size = {300, 140}}) {
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, "Name");
                }
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(key(NK_KEY_ENTER, true), body);
        CHECK(pressed == 0);
        f.run(key(NK_KEY_ENTER, false), body);
        pressed = -1;
        f.ui->key_escape();
        f.run(move(0, 0), body);
        CHECK(pressed == 1);
        CHECK(open); // a dialog stays open: the application closes it
        pressed = -1;
        const auto cancel = f.where("Cancel");
        REQUIRE(cancel.has_value());
        f.run(press_at(*cancel), body);
        f.run(release_at(*cancel), body);
        CHECK(pressed == 1);
    }

    TEST_CASE("a dialog with a core multi-line field typed into: Enter is the field's new line, not the dialog's "
              "answer") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        std::string notes = "a";
        nkx::rect at{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "Notes", open, {.size = {300, 200}}) {
                nkx_row(ui, 80, 1) {
                    at = nkx::edit(ui, {.flags = nkx::edit_box}, notes).bounds;
                }
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(press(at.x + 10, at.y + 5), body);
        f.run(release(at.x + 10, at.y + 5), body);
        f.run(key(NK_KEY_ENTER, true), body);
        f.run(key(NK_KEY_ENTER, false), body);
        CHECK(pressed == -1);
        CHECK(notes.find('\n') != std::string::npos);
    }

    TEST_CASE("a message box: empty while open, the answer once; Escape's rule; centered") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        std::optional<nkx::ui::message_answer> got;
        bool asking = true;
        const auto body = [&](nkx::ui::context& ui) {
            if (asking) {
                if (auto a = nkx::ui::message_box(ui, "q", "Delete the group \"Main\"?",
                                                  {.title = "Delete", .icon = nkx::ui::message_icon::warning,
                                                   .buttons = nkx::ui::message_buttons::yes_no})) {
                    got = a;
                    asking = false;
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(got.has_value());
        CHECK(f.where("Delete the group \"Main\"?").has_value());
        const struct nk_window* w = nk_window_find(&f.ctx, "##nkx.msgbox.q");
        REQUIRE(w != nullptr);
        CHECK(std::abs(w->bounds.x + w->bounds.w / 2 - 320) < 1);
        CHECK(std::abs(w->bounds.y + w->bounds.h / 2 - 240) < 1);

        f.ui->key_escape(); // Yes/No: Escape is No
        f.run(move(0, 0), body);
        REQUIRE(got.has_value());
        CHECK(*got == nkx::ui::message_answer::no);

        got.reset();
        asking = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto yes = f.where("Yes");
        REQUIRE(yes.has_value());
        f.run(press_at(*yes), body);
        f.run(release_at(*yes), body);
        REQUIRE(got.has_value());
        CHECK(*got == nkx::ui::message_answer::yes);
    }

    TEST_CASE("wrap_text breaks at spaces within the width, and at newlines") {
        const nk_user_font font = test_support::make_font(); // 8 pixels a character
        const auto lines = nkx::wrap_text(&font, "aaa bbb ccc\nd", 60);
        REQUIRE(lines.size() == 3);
        CHECK(lines[0] == "aaa bbb");
        CHECK(lines[1] == "ccc");
        CHECK(lines[2] == "d");
        CHECK(nkx::wrap_text(&font, "averyveryverylongword", 40).size() == 1);
    }
}

TEST_SUITE("ui::dialog") {
    TEST_CASE("a dialog opened by a click gets no click in its first frame (a button under the mouse stays up)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool parent = true;
        bool child = false;
        int child_pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "P", parent, {.size = {300, 200}, .position = nk_vec2(100, 100)}) {
                nkx_row(ui, 40, 1) {
                    if (nkx::ui::button(ui, "Open")) {
                        child = true;
                    }
                }
            }
            // The child, built after its parent: the same frame's release must not reach it
            nkx_ui_dialog(ui, "C", child, {.size = {300, 200}, .position = nk_vec2(100, 100)}) {
                nkx_row(ui, 40, 1) {
                    if (nkx::ui::button(ui, "Help")) {
                        child_pressed = 1;
                    }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const auto open = f.where("Open");
        REQUIRE(open.has_value());
        f.run(ui_test::at(*open), body);
        f.run(ui_test::press_at(*open), body);
        f.run(ui_test::release_at(*open), body);
        CHECK(child);
        f.run(ui_test::at(*open), body);
        CHECK(child_pressed == -1);
    }
}

TEST_SUITE("ui::dialog") {
    TEST_CASE("dragging a child dialog's caption moves it, not its parent under it") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool parent = true;
        bool child = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "P", parent, {.size = {300, 200}, .position = nk_vec2(100, 100)}) {}
            nkx_ui_dialog(ui, "C", child, {.size = {200, 120}, .position = nk_vec2(120, 110)}) {}
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const struct nk_vec2 grab{220, 118}; // the child's caption, over the parent
        f.run(ui_test::at(grab), body);
        f.run(ui_test::press_at(grab), body);
        f.run(ui_test::at(nk_vec2(grab.x + 30, grab.y + 40)), body);
        f.run(ui_test::release_at(nk_vec2(grab.x + 30, grab.y + 40)), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(nk_window_find(&f.ctx, "P")->bounds.x == doctest::Approx(100));
        CHECK(nk_window_find(&f.ctx, "C")->bounds.x == doctest::Approx(150));
    }

    TEST_CASE("a message box painter overrides one method; the others are the default look (§21.6)") {
        static_assert(!std::is_abstract_v<nkx::ui::message_box_painter>);
        static_assert(!std::is_abstract_v<nkx::ui::menu_painter>);
        struct icons_only final : nkx::ui::message_box_painter {
            mutable int icons = 0;
            void icon(const nkx::canvas& c, nkx::rect b, nkx::ui::message_icon symbol,
                      const nkx::ui::resolved_theme& t) const override {
                ++icons;
                message_box_painter::icon(c, b, symbol, t);
            }
        };
        const auto width = [](const nkx::ui::message_box_painter* painter, int* icons) {
            menu_frames f;
            f.ui->set_message_box_painter(painter);
            const auto body = [&](nkx::ui::context& ui) {
                (void)nkx::ui::message_box(ui, "q", "Text", {.title = "T", .icon = nkx::ui::message_icon::info});
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            const struct nk_window* w = nk_window_find(&f.ctx, "##nkx.msgbox.q");
            REQUIRE(w != nullptr);
            if (icons != nullptr) {
                *icons = static_cast<const icons_only*>(painter)->icons;
            }
            return w->bounds.w;
        };
        const icons_only painter;
        int icons = 0;
        CHECK(width(&painter, &icons) == doctest::Approx(width(nullptr, nullptr))); // the default metrics
        CHECK(icons > 0);
    }

    TEST_CASE("modals by name: open_modal shows it, Escape and close_modal close it; a dialog's answer closes it (§21.7)") {
        menu_frames f;
        bool inside = false, answered = false;
        const auto body = [&](nkx::ui::context& ui) {
            inside = false;
            nkx_window(ui, "Main", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {}
            nkx_ui_modal(ui, "About") { inside = true; }
            nkx_ui_dialog(ui, "Ask", {.size = {240, 120}}) {
                if (nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    answered = true;
                    nkx::ui::close_modal(ui, "Ask");
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(inside);
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "About"));

        nkx::ui::open_modal(*f.ui, "About");
        CHECK(nkx::ui::is_modal_open(*f.ui, "About"));
        f.run(move(0, 0), body);
        CHECK(inside);
        CHECK(nk_window_find(&f.ctx, "About") != nullptr);
        f.run(move(0, 0), body);
        f.ui->key_escape(); // a modal's Escape closes it
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "About"));
        f.run(move(0, 0), body);
        CHECK_FALSE(inside);

        nkx::ui::open_modal(*f.ui, "About");
        f.run(move(0, 0), body);
        CHECK(inside);
        nkx::ui::close_modal(*f.ui, "About");
        f.run(move(0, 0), body);
        CHECK_FALSE(inside);

        // A dialog: Escape is its cancel button; the application closes it
        nkx::ui::open_modal(*f.ui, "Ask");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_modal_open(*f.ui, "Ask"));
        f.ui->key_escape();
        f.run(move(0, 0), body);
        CHECK(answered);
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "Ask"));
    }

    TEST_CASE("a named modal's close button closes it (§21.7)") {
        menu_frames f;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "M", {.size = {200, 100}, .position = nk_vec2(50, 50)}) {}
        };
        nkx::ui::open_modal(*f.ui, "M");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::frame_view v{};
        v.bounds = nkx::ui::modal_state_of(*f.ui, "M").bounds;
        v.kind = nkx::ui::frame_kind::dialog;
        v.buttons = nkx::ui::caption_buttons::close;
        v.font = f.ctx.style.font;
        const nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
        const struct nk_vec2 close = nk_vec2(l.close.x + l.close.w / 2, l.close.y + l.close.h / 2);
        f.run(press_at(close), body);
        f.run(release_at(close), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "M"));
    }

    TEST_CASE("a named modal opened by a window's button: the same frame, without that click; a child opened from "
              "it stacks on top (§21.7)") {
        menu_frames f;
        bool parent_clicked = false, child_shown = false;
        struct nk_rect open_button{};
        const auto body = [&](nkx::ui::context& ui) {
            child_shown = false;
            nkx_window(ui, "Main", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    open_button = nk_widget_bounds(ui.native());
                    if (nk_button_label(ui.native(), "Open") != 0) {
                        nkx::ui::open_modal(ui, "Parent");
                    }
                }
            }
            // Over the Open button: the click that opened it must not press this one
            nkx_ui_modal(ui, "Parent", {.size = {300, 200}, .position = nk_vec2(0, 0)}) {
                nkx_row(ui, 300, 1) {
                    if (nk_button_label(ui.native(), "Child") != 0) {
                        parent_clicked = true;
                        nkx::ui::open_modal(ui, "Child");
                    }
                }
            }
            nkx_ui_modal(ui, "Child", {.size = {120, 80}, .position = nk_vec2(250, 150)}) { child_shown = true; }
        };
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "Never"));
        nkx::ui::close_modal(*f.ui, "Never"); // before it was ever built: nothing
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "Never"));

        f.run(move(0, 0), body);
        const struct nk_vec2 p = nk_vec2(open_button.x + 4, open_button.y + 4);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        CHECK(nkx::ui::is_modal_open(*f.ui, "Parent"));
        CHECK(nk_window_find(&f.ctx, "Parent") != nullptr); // shown the frame it was opened
        CHECK_FALSE(parent_clicked);                         // without the click that opened it
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(parent_clicked);

        // The parent's button opens the child, built after it: on top, the same frame
        f.run(press_at(nk_vec2(100, 100)), body);
        f.run(release_at(nk_vec2(100, 100)), body);
        REQUIRE(parent_clicked);
        CHECK(child_shown);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_escape(); // the top modal's: the child closes, the parent stays
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::is_modal_open(*f.ui, "Child"));
        CHECK(nkx::ui::is_modal_open(*f.ui, "Parent"));
    }

    TEST_CASE("a modal that isn't closable swallows Escape, which closes nothing; a closable one closes (§24.2)") {
        menu_frames f;
        bool stuck = true, plain = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Working", stuck, {.size = {200, 80}, .closable = false}) {}
            nkx_ui_modal(ui, "Plain", plain, {.size = {200, 80}}) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.ui->wants_escape()); // it swallows Escape: an application quitting on it doesn't quit under it
        f.ui->key_escape();
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(stuck);
        stuck = false;
        plain = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.ui->wants_escape());
        f.ui->key_escape();
        f.run(move(0, 0), body);
        CHECK_FALSE(plain);
    }
}

TEST_SUITE("ui::dialog") {
    TEST_CASE("a dialog's default button is drawn as the default (§28.12)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        struct recorder final : nkx::ui::control_painter {
            mutable std::vector<bool> defaults;
            [[nodiscard]] bool draws_controls() const override { return true; }
            void button(const nkx::canvas&, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override {
                defaults.push_back(v.is_default);
            }
        } painter;
        f.ui->set_control_painter(&painter);
        bool open = true;
        std::string name;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 140}}) {
                nkx_row(ui, 24, 1) {
                    (void)nkx::ui::edit(ui, "name", name); // (the first Tab stop: no button has the focus)
                }
                (void)nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 1, .cancel_index = 0});
            }
        };
        f.run(move(0, 0), body);
        painter.defaults.clear();
        f.run(move(0, 0), body);
        REQUIRE(painter.defaults.size() >= 2);
        CHECK_FALSE(painter.defaults[0]);
        CHECK(painter.defaults[1]);
        f.ui->set_control_painter(nullptr);
    }
}

TEST_SUITE("ui::dialog") {
    TEST_CASE("a message box's Yes, No and Retry have mnemonics: N answers No (§32.6)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        std::optional<nkx::ui::message_answer> answer;
        const auto body = [&](nkx::ui::context& ui) {
            if (const auto a = nkx::ui::message_box(ui, "q", "Save?", {.buttons = nkx::ui::message_buttons::yes_no})) {
                answer = a;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("Yes").has_value()); // (the mark is an underline, not drawn as '&')
        f.ui->key_event(nkx::ui::key::character, true, {}, U'n', 0);
        f.ui->key_event(nkx::ui::key::character, false, {}, U'n', 0);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(answer == nkx::ui::message_answer::no);
    }

    TEST_CASE("a message box draws its first button as the default (§31.8)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        struct recorder final : nkx::ui::control_painter {
            mutable std::vector<bool> defaults;
            [[nodiscard]] bool draws_controls() const override { return true; }
            void button(const nkx::canvas&, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override {
                defaults.push_back(v.is_default);
            }
        } painter;
        f.ui->set_control_painter(&painter);
        const auto body = [&](nkx::ui::context& ui) {
            (void)nkx::ui::message_box(ui, "q", "Save?", {.buttons = nkx::ui::message_buttons::yes_no_cancel});
        };
        f.run(move(0, 0), body);
        painter.defaults.clear();
        f.run(move(0, 0), body);
        REQUIRE(painter.defaults.size() == 3);
        CHECK(painter.defaults[0]);
        CHECK_FALSE(painter.defaults[1]);
        CHECK_FALSE(painter.defaults[2]);
        f.ui->set_control_painter(nullptr);
    }

    TEST_CASE("Escape in a dialog: its last button by default; with no cancel button, it closes a closable dialog and "
              "does nothing in another (§31.8)") {
        for (int variant = 0; variant < 3; ++variant) {
            CAPTURE(variant);
            menu_frames f;
            f.ui->set_viewport(nk_rect(0, 0, 600, 400));
            bool open = true;
            std::optional<int> answer;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_ui_dialog(ui, "D", open, {.size = {300, 140}, .closable = variant != 2}) {
                    const std::optional<int> b =
                        variant == 0 ? nkx::ui::dialog_buttons(ui, {"Yes", "No", "Cancel"})
                                     : nkx::ui::dialog_buttons(ui, {"OK"}, {.cancel_index = nkx::ui::no_button});
                    if (b) {
                        answer = b;
                    }
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.ui->key_escape();
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            if (variant == 0) {
                CHECK(answer == 2);
                CHECK(open);
            } else {
                CHECK_FALSE(answer.has_value());
                CHECK(open == (variant == 2));
            }
        }
    }

    TEST_CASE("a modal sized by its client: the painter's frame around it (§29.5)") {
        menu_frames f;
        bool open = true;
        nkx::rect client{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "Sized", open, {.client_size = nkx::size(200, 100)}) {
                client = nkx::rect(nk_window_get_content_region(ui.native()));
            }
        };
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const nkx::size outer = nkx::ui::outer_size(*f.ui, {200, 100}, {.title = "Sized", .kind = nkx::ui::frame_kind::dialog});
        const nkx::ui::window_state& s = nkx::ui::modal_state_of(*f.ui, "Sized");
        CHECK(s.bounds.w == doctest::Approx(outer.w));
        CHECK(s.bounds.h == doctest::Approx(outer.h));
        CHECK(s.bounds.w > 200); // a frame around the client
    }
}
