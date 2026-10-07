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
                if (const int b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1});
                    b >= 0) {
                    pressed = b;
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

    TEST_CASE("a message box: empty while open, the answer once; Escape's rule; centered") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        std::optional<nkx::ui::answer> got;
        bool asking = true;
        const auto body = [&](nkx::ui::context& ui) {
            if (asking) {
                if (auto a = nkx::ui::message_box(ui, "q", "Delete the group \"Main\"?",
                                                  {.title = "Delete", .symbol = nkx::ui::icon::warning,
                                                   .choice = nkx::ui::buttons::yes_no})) {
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
        CHECK(*got == nkx::ui::answer::no);

        got.reset();
        asking = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto yes = f.where("Yes");
        REQUIRE(yes.has_value());
        f.run(press_at(*yes), body);
        f.run(release_at(*yes), body);
        REQUIRE(got.has_value());
        CHECK(*got == nkx::ui::answer::yes);
    }

    TEST_CASE("wrap_text breaks at spaces within the width, and at newlines") {
        const nk_user_font font = test_support::make_font(); // 8 pixels a character
        const auto lines = nkx::ui::wrap_text(&font, "aaa bbb ccc\nd", 60);
        REQUIRE(lines.size() == 3);
        CHECK(lines[0] == "aaa bbb");
        CHECK(lines[1] == "ccc");
        CHECK(lines[2] == "d");
        CHECK(nkx::ui::wrap_text(&font, "averyveryverylongword", 40).size() == 1);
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
}
