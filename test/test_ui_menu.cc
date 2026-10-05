/**
 * @file test_ui_menu.cc
 * @brief Unit tests for the toolkit's menus and popups: tracking, the closing pass, consumed input
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "widget_frames.hh"

namespace {
    using input_fn = void (*)(nk_context*, float, float);

    /// Whole frames with input, a toolkit frame, and the text every window drew
    struct menu_frames {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        std::unique_ptr<nkx::ui::context> ui;
        struct text {
            std::string s;
            float x, y;
        };
        std::vector<text> texts;

        menu_frames() {
            nk_init_default(&ctx, &font);
            ui = std::make_unique<nkx::ui::context>(nkx::context_ref(&ctx));
        }
        ~menu_frames() {
            ui.reset();
            nk_free(&ctx);
        }
        menu_frames(const menu_frames&) = delete;
        menu_frames& operator=(const menu_frames&) = delete;

        template<typename Input, typename Body>
        void run(Input&& input, Body&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            nkx_ui_frame(*ui) {
                body(*ui);
            }
            texts.clear();
            const struct nk_command* cmd = nullptr;
            nk_foreach(cmd, &ctx) {
                if (cmd->type == NK_COMMAND_TEXT) {
                    const auto* t = reinterpret_cast<const struct nk_command_text*>(cmd);
                    texts.push_back({std::string(t->string, static_cast<std::size_t>(t->length)),
                                     static_cast<float>(t->x), static_cast<float>(t->y)});
                }
            }
            nk_clear(&ctx);
        }

        /// A point on the text `s` drawn last frame
        [[nodiscard]] std::optional<struct nk_vec2> where(const std::string& s) const {
            for (const text& t : texts) {
                if (t.s == s) {
                    return nk_vec2(t.x + 3, t.y + 3);
                }
            }
            return std::nullopt;
        }
    };

    auto move(float x, float y) {
        return [=](nk_context* c) { nk_input_motion(c, static_cast<int>(x), static_cast<int>(y)); };
    }
    auto button(nk_buttons b, float x, float y, bool down) {
        return [=](nk_context* c) {
            nk_input_motion(c, static_cast<int>(x), static_cast<int>(y));
            nk_input_button(c, b, static_cast<int>(x), static_cast<int>(y), down ? nk_true : nk_false);
        };
    }
    auto press(float x, float y) { return button(NK_BUTTON_LEFT, x, y, true); }
    auto release(float x, float y) { return button(NK_BUTTON_LEFT, x, y, false); }
    auto at(struct nk_vec2 p) { return move(p.x, p.y); }
    auto press_at(struct nk_vec2 p) { return press(p.x, p.y); }
    auto release_at(struct nk_vec2 p) { return release(p.x, p.y); }

    /// A window with a button under where menus open, and two titles of one group with their menus
    struct scene {
        std::string chosen;
        bool behind = false;     ///< the button behind the menus fired
        bool double_clicked = false;

        void operator()(nkx::ui::context& ui) {
            nkx_window(ui, "bg", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 300, 1) {
                    if (nkx::button(ui, "behind")) behind = true;
                }
            }
            nkx_ui_menu_at(ui, "File", nk_rect(10, 10, 40, 20), {.group = "bar"}) {
                if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) chosen = "open";
                if (nkx::ui::menu_item(ui, "&Save", {.grayed = true})) chosen = "save";
                nkx::ui::menu_separator(ui);
                nkx_ui_submenu(ui, "&Recent") {
                    if (nkx::ui::menu_item(ui, "a.txt")) chosen = "a";
                }
                if (nkx::ui::menu_item(ui, "E&xit")) chosen = "exit";
            }
            nkx_ui_menu_at(ui, "Edit", nk_rect(50, 10, 40, 20), {.group = "bar"}) {
                if (nkx::ui::menu_item(ui, "&Undo")) chosen = "undo";
            }
            double_clicked = double_clicked || nkx::ui::menu_double_clicked(ui, "File", "bar");
        }
    };
}

TEST_SUITE("ui::menu") {
    TEST_CASE("press on a title, drag to an item, release: chosen in that frame; nothing behind sees it") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));                   // the titles are recorded
        f.run(press(20, 20), std::ref(s));                  // opens File, held
        CHECK(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
        const auto open = f.where("Open");
        REQUIRE(open.has_value());
        f.run(at(*open), std::ref(s));                      // dragged onto Open
        CHECK(s.chosen.empty());
        f.run(release_at(*open), std::ref(s));              // released on it
        CHECK(s.chosen == "open");
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
        CHECK_FALSE(s.behind); // the button under the popup saw no click

        // The same button gets ordinary clicks when no menu is open
        f.run(press(300, 200), std::ref(s));
        f.run(release(300, 200), std::ref(s));
        CHECK(s.behind);
    }

    TEST_CASE("click mode: released on the title it stays open; a click on an item chooses; outside closes") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));
        f.run(press(20, 20), std::ref(s));
        f.run(release(20, 20), std::ref(s));
        CHECK(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
        const auto exit = f.where("Exit");
        REQUIRE(exit.has_value());
        f.run(press_at(*exit), std::ref(s));
        f.run(release_at(*exit), std::ref(s));
        CHECK(s.chosen == "exit");

        // Open again, then click elsewhere: closed, and the click went nowhere
        s.chosen.clear();
        f.run(press(20, 20), std::ref(s));
        f.run(release(20, 20), std::ref(s));
        f.run(press(300, 200), std::ref(s));
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
        f.run(release(300, 200), std::ref(s));
        CHECK_FALSE(s.behind);
        CHECK(s.chosen.empty());
    }

    TEST_CASE("a tap within one frame opens the menu like a click") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));
        f.run([](nk_context* c) {
            nk_input_motion(c, 20, 20);
            nk_input_button(c, NK_BUTTON_LEFT, 20, 20, nk_true);
            nk_input_button(c, NK_BUTTON_LEFT, 20, 20, nk_false);
        }, std::ref(s));
        f.run(move(20, 20), std::ref(s));
        CHECK(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
    }

    TEST_CASE("titles of a group switch under the mouse; a click on the open title closes it") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));
        f.run(press(20, 20), std::ref(s));
        f.run(move(60, 20), std::ref(s)); // held, onto Edit
        CHECK(nkx::ui::is_menu_open(*f.ui, "Edit", "bar"));
        f.run(release(60, 20), std::ref(s));
        f.run(move(20, 20), std::ref(s)); // click mode follows the mouse along the titles too
        CHECK(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
        f.run(press(20, 20), std::ref(s));
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
    }

    TEST_CASE("submenus open under the mouse; grayed items aren't chosen") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));
        f.run(press(20, 20), std::ref(s));
        const auto recent = f.where("Recent");
        REQUIRE(recent.has_value());
        f.run(at(*recent), std::ref(s)); // the submenu opens
        f.run(at(*recent), std::ref(s)); // and is laid out
        const auto a = f.where("a.txt");
        REQUIRE(a.has_value());
        f.run(at(*a), std::ref(s));
        f.run(release_at(*a), std::ref(s));
        CHECK(s.chosen == "a");

        s.chosen.clear();
        f.run(press(20, 20), std::ref(s));
        const auto save = f.where("Save");
        REQUIRE(save.has_value());
        f.run(at(*save), std::ref(s));
        f.run(release_at(*save), std::ref(s));
        CHECK(s.chosen.empty());
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
    }

    TEST_CASE("a double click on an open menu's title closes it and is reported") {
        menu_frames f;
        scene s;
        f.run(move(20, 20), std::ref(s));
        f.run(press(20, 20), std::ref(s));
        f.run(release(20, 20), std::ref(s));
        f.run([](nk_context* c) {
            nk_input_motion(c, 20, 20);
            nk_input_button(c, NK_BUTTON_LEFT, 20, 20, nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, 20, 20, nk_true);
        }, std::ref(s));
        CHECK(s.double_clicked);
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "File", "bar"));
    }

    TEST_CASE("a chosen item that is gone in the next frame doesn't fire") {
        menu_frames f;
        std::string chosen;
        bool renamed = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "File", nk_rect(10, 10, 40, 20)) {
                if (nkx::ui::menu_item(ui, renamed ? "Other" : "Open")) chosen = "open";
            }
        };
        f.run(move(20, 20), body);
        f.run(press(20, 20), body);
        const auto open = f.where("Open");
        REQUIRE(open.has_value());
        f.run(at(*open), body);
        renamed = true; // the item changes between the frame it was chosen in and the next
        f.run(release_at(*open), body);
        CHECK(chosen.empty());
    }

    TEST_CASE("context menus open at the mouse on a right click in their trigger") {
        menu_frames f;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_context_menu(ui, "row", nk_rect(100, 100, 200, 40)) {
                if (nkx::ui::menu_item(ui, "&Rename")) chosen = "rename";
            }
        };
        f.run(move(150, 120), body);
        f.run(button(NK_BUTTON_RIGHT, 150, 120, true), body);
        f.run(button(NK_BUTTON_RIGHT, 150, 120, false), body);
        f.run(move(150, 120), body);
        const auto rename = f.where("Rename");
        REQUIRE(rename.has_value());
        CHECK(rename->x >= 150);
        CHECK(rename->y >= 120);
        f.run(press_at(*rename), body);
        f.run(release_at(*rename), body);
        CHECK(chosen == "rename");
    }

    TEST_CASE("open_menu opens a title's menu as a click would") {
        menu_frames f;
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "icon", nk_rect(10, 446, 32, 32), {.above_y = 444}) {
                open = true;
                (void)nkx::ui::menu_item(ui, "&Restore");
            }
        };
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        f.run(move(0, 0), body);
        f.run(move(0, 0), [&](nkx::ui::context& ui) {
            nkx::ui::open_menu(ui, "icon");
            body(ui);
        });
        CHECK(open);
        f.run(move(0, 0), body);
        const auto restore = f.where("Restore");
        REQUIRE(restore.has_value());
        CHECK(restore->y < 444); // above the icon: it doesn't fit below
    }

    TEST_CASE("application popups: content while open; a press outside closes them and goes nowhere else") {
        menu_frames f;
        bool content = false;
        bool behind = false;
        const auto body = [&](nkx::ui::context& ui) {
            content = false;
            nkx_window(ui, "bg", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 300, 1) {
                    if (nkx::button(ui, "behind")) behind = true;
                }
            }
            nkx_ui_popup(ui, "colors", nk_vec2(100, 80)) {
                content = true;
            }
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(content);
        nkx::ui::open_popup(*f.ui, "colors", nk_rect(20, 20, 50, 20));
        f.run(move(0, 0), body);
        CHECK(content);
        CHECK(nkx::ui::is_popup_open(*f.ui, "colors"));
        f.run(press(60, 60), body); // inside (20, 40, 100, 80)
        f.run(release(60, 60), body);
        CHECK(nkx::ui::is_popup_open(*f.ui, "colors"));
        f.run(press(300, 300), body); // outside
        f.run(release(300, 300), body);
        CHECK_FALSE(nkx::ui::is_popup_open(*f.ui, "colors"));
        CHECK_FALSE(behind);
    }
}
