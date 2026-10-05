/**
 * @file test_ui_property_grid.cc
 * @brief Unit tests for the toolkit's property grid: sections, the typed rows
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    struct props {
        std::string title{"Main"};
        bool visible{true};
        int width{100};
        int kind{0};
        std::vector<std::string> kinds{"Window", "Dialog", "Tool"};
        int changes{0};
        void operator()(nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 350, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx_ui_property_section(ui, "Window") {
                        changes += nkx::ui::property_row(ui, "Title", title) ? 1 : 0;
                        changes += nkx::ui::property_row(ui, "Visible", visible) ? 1 : 0;
                        changes += nkx::ui::property_row(ui, "Width", width, {0, 4096, 1}) ? 1 : 0;
                        changes += nkx::ui::property_row(ui, "Kind", kind, kinds) ? 1 : 0;
                    }
                    nkx_ui_property_section(ui, "About") {
                        nkx::ui::property_row(ui, "Version", std::string_view("1.0"));
                    }
                }
            }
        }
    };
}

TEST_SUITE("ui::property_grid") {
    TEST_CASE("rows show their names and values; a section's header closes and opens it") {
        menu_frames f;
        props p;
        f.run(move(0, 0), std::ref(p));
        CHECK(f.where("Title").has_value());
        CHECK(f.where("Version").has_value());
        CHECK(f.where("1.0").has_value());
        CHECK(f.where("100").has_value());
        const auto header = f.where("Window");
        REQUIRE(header.has_value());
        f.run(press_at(*header), std::ref(p));
        f.run(release_at(*header), std::ref(p));
        f.run(move(0, 0), std::ref(p));
        CHECK_FALSE(f.where("Title").has_value());
        f.run(press_at(*header), std::ref(p));
        f.run(release_at(*header), std::ref(p));
        f.run(move(0, 0), std::ref(p));
        CHECK(f.where("Title").has_value());
    }

    TEST_CASE("the editors: text by typing, a check box by a click, a choice by keys") {
        menu_frames f;
        props p;
        f.run(move(0, 0), std::ref(p));
        const auto title = f.where("Main");
        REQUIRE(title.has_value());
        f.run(press_at(*title), std::ref(p));
        f.run(release_at(*title), std::ref(p));
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, std::ref(p));
        CHECK(p.title.find('X') != std::string::npos);
        CHECK(p.changes >= 1);

        const auto name = f.where("Visible");
        REQUIRE(name.has_value());
        const struct nk_vec2 box{name->x + 170, name->y}; // the value's cell
        const bool before = p.visible;
        f.run(at(box), std::ref(p));
        f.run(press_at(box), std::ref(p));
        f.run(release_at(box), std::ref(p));
        CHECK(p.visible != before);

        // The choice: focused by a click on its box, Down chooses the next
        const auto kind_name = f.where("Kind");
        REQUIRE(kind_name.has_value());
        const struct nk_vec2 combo{kind_name->x + 170, kind_name->y};
        f.run(at(combo), std::ref(p));
        f.run(press_at(combo), std::ref(p));
        f.run(release_at(combo), std::ref(p));
        f.ui->key_escape(); // the list went down: up again
        f.run(move(combo.x, combo.y), std::ref(p));
        f.ui->key_event(K::down, true);
        f.ui->key_event(K::down, false);
        f.run(move(combo.x, combo.y), std::ref(p));
        CHECK(p.kind == 1);
    }
}
