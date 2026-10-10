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
#include <type_traits>
#include <optional>
#include <string>
#include <vector>

#include "nuklearpp/ui/internals.hh"
#include "ui_frames.hh"

using namespace ui_test;

namespace {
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
                if (nkx::ui::menu_item(ui, "&Save", {.disabled = true})) chosen = "save";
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

namespace {
    /// The default painter, recording what it is asked to draw
    class recording_painter final : public nkx::ui::menu_painter {
        public:
            struct popup_rec {
                struct nk_rect bounds;
                nkx::ui::menu_metrics metrics;
                std::vector<nkx::ui::menu_item_view> items;
            };
            mutable std::vector<popup_rec> popups;

            [[nodiscard]] nkx::ui::menu_metrics metrics(const nkx::ui::resolved_theme& t,
                                                        const struct nk_user_font* font) const override {
                return nkx::ui::default_menu_painter().metrics(t, font);
            }
            void popup(const nkx::canvas& c, const nkx::ui::menu_popup_view& v, const nkx::ui::menu_metrics& m,
                       const nkx::ui::resolved_theme& t) const override {
                popups.push_back({v.bounds, m, {v.items.begin(), v.items.end()}});
                nkx::ui::default_menu_painter().popup(c, v, m, t);
            }
            void bar_title(const nkx::canvas& c, const nkx::ui::menu_title_view& v, const nkx::ui::menu_metrics& m,
                           const nkx::ui::resolved_theme& t) const override {
                nkx::ui::default_menu_painter().bar_title(c, v, m, t);
            }
    };
}

TEST_SUITE("ui::menu") {
    TEST_CASE("a menu bar laid out by its painter: title widths, the bar, where menus drop") {
        // Titles 10 pixels wide a character (the test font: 8 a byte), a 20-pixel bar with a 2-pixel line, menus
        // overlapping the line by 1
        class bar_painter final : public nkx::ui::menu_painter {
            public:
                mutable std::vector<struct nk_rect> bars;
                mutable std::vector<nkx::ui::menu_title_view> titles;
                mutable std::vector<struct nk_rect> popups;
                [[nodiscard]] nkx::ui::menu_metrics metrics(const nkx::ui::resolved_theme& t,
                                                            const struct nk_user_font* font) const override {
                    nkx::ui::menu_metrics m = nkx::ui::default_menu_painter().metrics(t, font);
                    m.bar_height = 20;
                    m.bar_line = 2;
                    m.bar_inset = 3;
                    m.bar_overlap = 1;
                    return m;
                }
                void popup(const nkx::canvas&, const nkx::ui::menu_popup_view& v, const nkx::ui::menu_metrics&,
                           const nkx::ui::resolved_theme&) const override {
                    popups.push_back(v.bounds);
                }
                void bar_title(const nkx::canvas&, const nkx::ui::menu_title_view& v, const nkx::ui::menu_metrics&,
                               const nkx::ui::resolved_theme&) const override {
                    titles.push_back(v);
                }
                [[nodiscard]] float title_width(const nkx::ui::menu_metrics&, std::string_view text) const override {
                    return 10.0f * static_cast<float>(nkx::ui::without_mnemonic(text).size());
                }
                void bar(const nkx::canvas&, struct nk_rect bounds, const nkx::ui::menu_metrics&,
                         const nkx::ui::resolved_theme&) const override {
                    bars.push_back(bounds);
                }
        };
        menu_frames f;
        bar_painter painter;
        f.ui->set_menu_painter(&painter);
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                // A system box in the bar's group, then a bar placed at (50, 40), indented past the box
                nkx_ui_menu_at(ui, "box", nk_rect(50, 40, 20, 20), {.group = "main", .system_box = true}) {
                    if (nkx::ui::menu_item(ui, "Close")) chosen = "close";
                }
                nkx_ui_menubar(ui, {.bounds = nk_rect(50, 40, 300, 22), .group = "main", .indent = 20}) {
                    nkx_ui_menu(ui, "&File") {
                        if (nkx::ui::menu_item(ui, "Open")) chosen = "open";
                    }
                    nkx_ui_menu(ui, "&Edit") {
                        if (nkx::ui::menu_item(ui, "Undo")) chosen = "undo";
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(painter.bars.size() == 1);
        CHECK(painter.bars[0].x == doctest::Approx(50));
        CHECK(painter.bars[0].h == doctest::Approx(22));
        REQUIRE(painter.titles.size() == 2);
        CHECK(painter.titles[0].bounds.x == doctest::Approx(50 + 20)); // the indent (more than the inset)
        CHECK(painter.titles[0].bounds.w == doctest::Approx(40));      // "File": the painter's width
        CHECK(painter.titles[0].bounds.h == doctest::Approx(20));
        CHECK(painter.titles[1].bounds.x == doctest::Approx(50 + 20 + 40));

        // Edit's menu drops below the bar and its line, less the overlap
        f.run(press(115, 50), body);
        f.run(release(115, 50), body);
        REQUIRE(nkx::ui::is_menu_open(*f.ui, "&Edit", "main"));
        REQUIRE_FALSE(painter.popups.empty());
        CHECK(painter.popups.back().x == doctest::Approx(110));
        CHECK(painter.popups.back().y == doctest::Approx(40 + 20 + 2 - 1));
        // The titles of the group switch along: the box's too
        f.run(move(60, 50), body);
        f.run(move(61, 50), body);
        CHECK(nkx::ui::is_menu_open(*f.ui, "box", "main"));
        f.ui->set_menu_painter(nullptr);
        (void)chosen;
    }

    TEST_CASE("the default menu bar: titles as wide as their text and padding, no line") {
        menu_frames f;
        nkx::ui::menu_metrics m = nkx::ui::default_menu_painter().metrics(f.ui->current_theme(), &f.font);
        CHECK(nkx::ui::default_menu_painter().title_width(m, "&File") ==
              doctest::Approx(32 + 2 * m.title_padding)); // 4 bytes of 8 pixels
        CHECK(m.bar_line == doctest::Approx(0));
        CHECK(m.bar_overlap == doctest::Approx(0));
    }

    TEST_CASE("a marked letter of several UTF-8 bytes is underlined whole") {
        nk_user_font font = test_support::make_font(); // 8 pixels a byte
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        float underline_w = -1;
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        if (nk_begin(&ctx, "w", nk_rect(0, 0, 200, 100), NK_WINDOW_NO_SCROLLBAR) != 0) {
            nkx::ui::draw_mnemonic_text(nkx::canvas(nkx::context_ref(&ctx)), &font, "\xD0\x9F&\xD1\x83" "ck", nk_vec2(10, 10),
                                        nk_rgb(0, 0, 0)); // "П&уck"
        }
        nk_end(&ctx);
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &ctx) {
            if (cmd->type == NK_COMMAND_RECT_FILLED) {
                const auto* r = reinterpret_cast<const struct nk_command_rect_filled*>(cmd);
                if (r->h == 1) {
                    underline_w = static_cast<float>(r->w);
                    CHECK(r->x == 10 + 16); // after "П", two bytes
                }
            }
        }
        CHECK(underline_w == doctest::Approx(16)); // "у": two bytes
        CHECK(nkx::ui::mnemonic_text_width(&font, "\xD0\x9F&\xD1\x83" "ck") == doctest::Approx(48));
        nk_free(&ctx);
    }

    TEST_CASE("a popup's band comes before its items and labels") {
        nkx::ui::menu_metrics m{.font = nullptr, .border = 3, .item_height = 32, .separator_height = 9,
                                .label_left = 45, .shortcut_gap = 0, .right_margin = 20, .title_padding = 0,
                                .submenu_overlap = 6, .band = 21, .icon_size = 32};
        const std::vector<nkx::ui::popup_item_desc> items{{.label = "", .shortcut = "", .kind = nkx::ui::menu_item_kind::command},
                                                          {.label = "", .shortcut = "", .kind = nkx::ui::menu_item_kind::separator},
                                                          {.label = "", .shortcut = "", .kind = nkx::ui::menu_item_kind::command}};
        const auto g = nkx::ui::lay_out_popup(items, m, nk_vec2(2, 217));
        CHECK(g.bounds.w == doctest::Approx(3 + 21 + 45 + 20 + 3));
        CHECK(g.bounds.h == doctest::Approx(3 + 32 + 9 + 32 + 3));
        REQUIRE(g.items.size() == 3);
        CHECK(g.items[0].x == doctest::Approx(2 + 3 + 21)); // after the border and the band
        CHECK(g.items[0].w == doctest::Approx(45 + 20));
        CHECK(g.items[2].y == doctest::Approx(217 + 3 + 32 + 9));
        CHECK(g.label_x == doctest::Approx(2 + 3 + 21 + 45));
    }

    TEST_CASE("the default popup metrics make room for a style's icons") {
        const nkx::ui::menu_metrics base{.font = nullptr, .border = 1, .item_height = 20, .separator_height = 7,
                                         .label_left = 20};
        const auto& painter = nkx::ui::default_menu_painter();
        const auto plain = painter.popup_metrics(base, {});
        CHECK(plain.item_height == doctest::Approx(20));
        CHECK(plain.label_left == doctest::Approx(20));
        const auto icons = painter.popup_metrics(base, {.item_height = 0, .icon_size = 32, .band = 21});
        CHECK(icons.item_height == doctest::Approx(36));    // the icons' height and a little
        CHECK(icons.label_left == doctest::Approx(20 + 32 + 4));
        CHECK(icons.band == doctest::Approx(21));
        CHECK(icons.icon_size == doctest::Approx(32));
        const auto set = painter.popup_metrics(base, {.item_height = 22, .icon_size = 16, .band = 0});
        CHECK(set.item_height == doctest::Approx(22));
    }

    TEST_CASE("a menu's and a submenu's styles and their items' icons reach the painter") {
        menu_frames f;
        recording_painter painter;
        f.ui->set_menu_painter(&painter);
        struct nk_image big = nk_image_id(7), small = nk_image_id(8);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "Start", nk_rect(2, 370, 54, 22),
                           {.popup = {.item_height = 32, .icon_size = 32, .band = 21}}) {
                nkx_ui_submenu(ui, "Programs", {.icon = big, .popup = {.item_height = 22, .icon_size = 16}}) {
                    (void)nkx::ui::menu_item(ui, "Notepad", {.icon = small});
                }
                (void)nkx::ui::menu_item(ui, "Run...", {.icon = big});
                (void)nkx::ui::menu_item(ui, "Plain");
            }
        };
        f.run(move(20, 380), body);
        f.run(press(20, 380), body);
        f.run(release(20, 380), body);
        REQUIRE(nkx::ui::is_menu_open(*f.ui, "Start"));
        REQUIRE_FALSE(painter.popups.empty());
        const auto top = painter.popups.back();
        CHECK(top.metrics.item_height == doctest::Approx(32));
        CHECK(top.metrics.band == doctest::Approx(21));
        REQUIRE(top.items.size() == 3);
        CHECK(top.items[0].bounds.h == doctest::Approx(32));
        REQUIRE(top.items[1].icon != nullptr);
        CHECK(top.items[1].icon->handle.id == 7);
        CHECK(top.items[2].icon == nullptr);
        CHECK(top.bounds.x == doctest::Approx(2)); // at the title's left

        // The submenu, opened under the mouse, has its own style
        painter.popups.clear();
        const auto programs = f.where("Programs");
        REQUIRE(programs.has_value());
        for (int i = 0; i < 40 && painter.popups.size() < 2; ++i) {
            painter.popups.clear();
            f.run(at(*programs), body);
        }
        REQUIRE(painter.popups.size() == 2);
        const auto sub = painter.popups[1];
        CHECK(sub.metrics.item_height == doctest::Approx(22));
        CHECK(sub.metrics.icon_size == doctest::Approx(16));
        CHECK(sub.metrics.band == doctest::Approx(0));
        REQUIRE(sub.items.size() == 1);
        CHECK(sub.items[0].bounds.h == doctest::Approx(22));
        REQUIRE(sub.items[0].icon != nullptr);
        CHECK(sub.items[0].icon->handle.id == 8);
        CHECK(sub.bounds.y == doctest::Approx(top.items[0].bounds.y - sub.metrics.border)); // beside its item
        f.ui->set_menu_painter(nullptr);
    }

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

    TEST_CASE("context menus of one name in two windows, or two identity scopes, are two menus (§24.1)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_ui_context_menu(ui, "row", nkx::rect(0, 0, 200, 200)) { (void)nkx::ui::menu_item(ui, "A-item"); }
            }
            nkx_window(ui, "B", nk_rect(300, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, "first") {
                    nkx_ui_context_menu(ui, "row", nkx::rect(300, 0, 200, 100)) {
                        (void)nkx::ui::menu_item(ui, "B1-item");
                    }
                }
                nkx_ui_id_scope(ui, "second") {
                    nkx_ui_context_menu(ui, "row", nkx::rect(300, 100, 200, 100)) {
                        (void)nkx::ui::menu_item(ui, "B2-item");
                    }
                }
            }
        };
        const auto right_click = [&](float x, float y) {
            f.run(ui_test::move(x, y), body);
            f.run(ui_test::button(NK_BUTTON_RIGHT, x, y, true), body);
            f.run(ui_test::button(NK_BUTTON_RIGHT, x, y, false), body);
            f.run(ui_test::move(x, y), body);
        };
        f.run(ui_test::move(0, 0), body);
        right_click(50, 50);
        CHECK(f.where("A-item").has_value());
        CHECK_FALSE(f.where("B1-item").has_value());
        CHECK_FALSE(f.where("B2-item").has_value());
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        right_click(350, 150); // the second scope's
        CHECK(f.where("B2-item").has_value());
        CHECK_FALSE(f.where("B1-item").has_value());
        CHECK_FALSE(f.where("A-item").has_value());
    }

    TEST_CASE("open_context_menu opens a context menu from the keyboard, at a point (§25.10)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        bool open_it = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                if (open_it) {
                    nkx::ui::open_context_menu(ui, "row", {40, 60}); // Shift+F10, say
                    open_it = false;
                }
                nkx_ui_context_menu(ui, "row", nkx::rect(0, 0, 300, 300)) { (void)nkx::ui::menu_item(ui, "Rename"); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(f.where("Rename").has_value());
        open_it = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const auto item = f.where("Rename");
        REQUIRE(item.has_value());
        CHECK(item->x >= 40); // at the point
        CHECK(item->y >= 60);
    }

    TEST_CASE("a context menu opened by the keyboard lights its first item: Enter chooses it (§25 review)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        bool open_it = false, renamed = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                if (open_it) {
                    nkx::ui::open_context_menu(ui, "row", {40, 60});
                    open_it = false;
                }
                nkx_ui_context_menu(ui, "row", nkx::rect(0, 0, 300, 300)) {
                    if (nkx::ui::menu_item(ui, "Rename", {})) renamed = true;
                    (void)nkx::ui::menu_item(ui, "Delete", {.identity = 2});
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        open_it = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(renamed);
    }

    TEST_CASE("the logical window: two child windows' context menus of one name, in one window, are two (§27.4)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                // (as an MDI area builds its children: each a logical window of its own, §27.4)
                nkx::ui::internal::building(ui).child_window = 101;
                nkx_ui_context_menu(ui, "row", nkx::rect(0, 0, 200, 300)) { (void)nkx::ui::menu_item(ui, "Left-item"); }
                nkx::ui::internal::building(ui).child_window = 202;
                nkx_ui_context_menu(ui, "row", nkx::rect(200, 0, 200, 300)) { (void)nkx::ui::menu_item(ui, "Right-item"); }
                nkx::ui::internal::building(ui).child_window = 0;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(250, 50), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 250, 50, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 250, 50, false), body);
        f.run(ui_test::move(250, 50), body);
        CHECK(f.where("Right-item").has_value());
        CHECK_FALSE(f.where("Left-item").has_value());
    }
}

TEST_SUITE("ui::menu") {
    TEST_CASE("a submenu given an identity stays open while its label changes (§29.2)") {
        for (const bool identified : {true, false}) {
            CAPTURE(identified);
            menu_frames f;
            int count = 3;
            bool inner = false;
            const auto body = [&](nkx::ui::context& ui) {
                inner = false;
                nkx_ui_menu_at(ui, "m", nk_rect(10, 10, 32, 32)) {
                    (void)nkx::ui::menu_item(ui, "&Open");
                    nkx_ui_submenu(ui, "Recent (" + std::to_string(count) + ")",
                                   {.identity = identified ? nkx::id{"recent"} : nkx::id{}}) {
                        inner = true;
                        (void)nkx::ui::menu_item(ui, "a.txt");
                    }
                }
            };
            f.ui->set_viewport(nk_rect(0, 0, 640, 480));
            f.run(move(0, 0), body);
            f.run(move(0, 0), [&](nkx::ui::context& ui) {
                nkx::ui::open_menu(ui, "m");
                body(ui);
            });
            f.run(move(0, 0), body);
            const auto recent = f.where("Recent (3)");
            REQUIRE(recent.has_value());
            f.run(press_at(*recent), body);
            f.run(release_at(*recent), body);
            f.run(at(*recent), body);
            REQUIRE(inner);
            count = 4; // the label changes
            f.run(at(*recent), body);
            f.run(at(*recent), body);
            CHECK(inner == identified); // given an identity: the same submenu, still open
        }
    }

    TEST_CASE("a menu item's identity is its option: items of one label are two (§29.2)") {
        menu_frames f;
        int chosen = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "m", nk_rect(10, 10, 32, 32)) {
                for (int i = 0; i < 2; ++i) {
                    if (nkx::ui::menu_item(ui, "Same", {.identity = i})) chosen = i;
                }
            }
        };
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        f.run(move(0, 0), body);
        f.run(move(0, 0), [&](nkx::ui::context& ui) {
            nkx::ui::open_menu(ui, "m");
            body(ui);
        });
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::down, true);
        f.ui->key_event(nkx::ui::key::down, false);
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::down, true);
        f.ui->key_event(nkx::ui::key::down, false);
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), body);
        CHECK(chosen == 1); // the second "Same": its own item
    }
}

TEST_SUITE("ui::menu") {
    TEST_CASE("Shift+F10 opens the context menu whose trigger holds the focused control; has_focus says which (§30.7)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        bool focus_now = true, go_focused = false, built = false;
        const auto body = [&](nkx::ui::context& ui) {
            built = false;
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                if (focus_now) {
                    nkx::ui::set_focus(ui, "Go");
                    focus_now = false;
                }
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Go"); }
                go_focused = nkx::ui::has_focus(ui, "Go");
                nkx_ui_context_menu(ui, "m", nkx::rect(0, 0, 300, 300)) {
                    built = true;
                    (void)nkx::ui::menu_item(ui, "Rename");
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go_focused);
        CHECK_FALSE(built);
        f.ui->key_event("Shift+F10");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(built);
        CHECK(f.where("Rename").has_value());
    }
}

TEST_SUITE("ui::menu") {
    TEST_CASE("check and radio items keep their values; a shortcut declared once shows in its column (§30.2)") {
        static_assert(std::is_same_v<decltype(nkx::ui::keys("Ctrl+Shift+N").text()), std::string>);
        CHECK(nkx::ui::keys("ctrl+shift+n").text() == "Ctrl+Shift+N");
        CHECK(nkx::ui::keys("Del").text() == "Del");
        CHECK(nkx::ui::keys("Alt+F4").text() == "Alt+F4");
        CHECK(nkx::ui::keys(u8"Ctrl+Ж").text() == "Ctrl+Ж");
        menu_frames f;
        bool wrap = false;
        int zoom = 100;
        constexpr nkx::ui::keys save_keys = "Ctrl+S";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "m", nk_rect(10, 10, 32, 32)) {
                nkx::ui::menu_check(ui, "Wrap", wrap);
                nkx::ui::menu_radio(ui, "50 %", zoom, 50);
                nkx::ui::menu_radio(ui, "100 %", zoom, 100);
                (void)nkx::ui::menu_item(ui, "Save", {.shortcut = save_keys});
            }
        };
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        const auto open_and_choose = [&](const char* label) {
            f.run(move(0, 0), [&](nkx::ui::context& ui) {
                nkx::ui::open_menu(ui, "m");
                body(ui);
            });
            f.run(move(0, 0), body);
            const auto at = f.where(label);
            REQUIRE(at.has_value());
            f.run(press_at(*at), body);
            f.run(release_at(*at), body);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        open_and_choose("Wrap");
        CHECK(wrap);
        open_and_choose("50 %");
        CHECK(zoom == 50);
        f.run(move(0, 0), [&](nkx::ui::context& ui) {
            nkx::ui::open_menu(ui, "m");
            body(ui);
        });
        f.run(move(0, 0), body);
        CHECK(f.where("Ctrl+S").has_value()); // its column
    }
}
