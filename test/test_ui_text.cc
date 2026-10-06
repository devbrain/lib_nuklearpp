/**
 * @file test_ui_text.cc
 * @brief Formatted labels and buttons, as core's (docs/design/toolkit.md §14.5): their arguments joined; the
 * one-text forms with options still chosen when options are given
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <optional>
#include <string>

#include "ui_frames.hh"

namespace {
    template<typename T>
    concept label_part = requires(nkx::ui::context& ui, const T& v) { nkx::ui::label(ui, "a", v); };
    template<typename T>
    concept button_part = requires(nkx::ui::context& ui, const T& v) { (void)nkx::ui::button(ui, "a", v); };

    static_assert(label_part<int>);
    static_assert(label_part<double>);
    static_assert(label_part<std::string>);
    static_assert(!label_part<bool>);              // a bool would print as 1 or 0
    static_assert(label_part<nkx::ui::label_options>); // the one-text form with options
    static_assert(button_part<unsigned>);
    static_assert(button_part<nkx::ui::button_options>);
    static_assert(!button_part<bool>);

    // The parts themselves
    using nkx::ui::detail::text_part;
    static_assert(text_part<char>);                    // '/' prints as itself
    static_assert(text_part<nkx::fixed_value>);        // nkx::fixed(v, 1)
    static_assert(!text_part<char32_t>);               // wide characters: core can't print them
    static_assert(!text_part<wchar_t>);
    static_assert(!text_part<std::optional<int>>);
    static_assert(!text_part<struct nk_color>);
    static_assert(!text_part<nkx::ui::button_options>);
}

TEST_SUITE("ui::text") {
    TEST_CASE("a formatted label and button; options, braced or named, still pick the one-text forms") {
        ui_test::menu_frames f;
        const int score = 42, id = 7;
        bool pressed = false;
        const nkx::ui::label_options centered{.wrap = false, .align = NK_TEXT_CENTERED};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "Score: ", score, " / ", 100); }
                nkx_row(ui, 28, 1) { pressed = nkx::ui::button(ui, "Entity #", id) || pressed; }
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "Named options", centered); }
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Braced options", {.is_default = true}); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Score: 42 / 100").has_value());
        CHECK(f.where("Named options").has_value());
        CHECK(f.where("Braced options").has_value());
        const auto entity = f.where("Entity #7");
        REQUIRE(entity.has_value());
        f.run(ui_test::at(*entity), body);
        f.run(ui_test::press_at(*entity), body);
        f.run(ui_test::release_at(*entity), body);
        CHECK(pressed);
    }

    TEST_CASE("a literal's & marks the mnemonic; a value's & shows as itself; nkx::fixed; a separator char") {
        ui_test::menu_frames f;
        const std::string owner = "AT&T", file = "R&D.txt";
        bool opened = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "Owner: ", owner); }
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "Volume: ", nkx::fixed(1.5, 1), " dB", '/', 2); }
                nkx_row(ui, 28, 1) { opened = nkx::ui::button(ui, "&Open ", file) || opened; }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Owner: AT&T").has_value());
        CHECK(f.where("Volume: 1.5 dB/2").has_value());
        CHECK(f.where("Open R&D.txt").has_value());
        // The file name's D isn't a mnemonic; the literal's O is
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'D');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'D');
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(opened);
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'O');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'O');
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(opened);
    }

    TEST_CASE("options first: a counter button keeps its focus by its identity while its label changes") {
        ui_test::menu_frames f;
        int clicks = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (nkx::ui::button(ui, {.is_default = false, .disabled = false, .tab_stop = true,
                                             .identity = "counter"},
                                        "Clicked ", clicks, " times")) {
                        ++clicks;
                    }
                }
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, {.wrap = false, .align = NK_TEXT_RIGHT}, "Total ", clicks); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(ui_test::move(0, 0), body);
        for (int i = 0; i < 2; ++i) {
            f.ui->key_event(nkx::ui::key::space, true);
            f.ui->key_event(nkx::ui::key::space, false);
            f.run(ui_test::move(0, 0), body);
            f.run(ui_test::move(0, 0), body);
        }
        CHECK(clicks == 2); // the second Space still reached it, its label changed in between
        CHECK(f.where("Clicked 2 times").has_value());
        CHECK(f.where("Total 2").has_value());
    }

    TEST_CASE("one part: the options' place doesn't change the text or its mnemonic") {
        ui_test::menu_frames f;
        const std::string name = "&Name:", city = "&City:";
        std::string name_field, city_field;
        bool city_focused = false, run = false;
        const nkx::ui::label_options plain{};
        const nkx::ui::button_options none{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, name, plain);
                    (void)nkx::ui::edit(ui, "name", name_field);
                }
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, plain, city); // options first
                    city_focused = nkx::ui::edit(ui, "city", city_field).focused;
                }
                nkx_row(ui, 28, 1) { run = nkx::ui::button(ui, none, std::string("&Run")) || run; }
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, plain, 42); } // one number
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("City:").has_value());
        CHECK_FALSE(f.where("&City:").has_value()); // the mark isn't shown, options first or not
        CHECK(f.where("42").has_value());
        // Its & is a mnemonic: Alt+C focuses the field after it
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'C');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'C');
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(city_focused);
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'R');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'R');
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(run);
    }
}
