/**
 * @file test_ui_adapters.cc
 * @brief Conventions and typed adapters (docs/design/toolkit.md §15.7): the name before the state, items before the
 * value; label alignment as nkx::align; radio buttons over enums; property rows over any number type (a double row:
 * §16.6). Splitters and
 * property grids take the name first too (§16.5)
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "ui_frames.hh"

namespace {
    enum class difficulty { easy, hard };

    class align_recorder final : public nkx::ui::control_painter {
        public:
            mutable nk_flags align = 0;
            [[nodiscard]] bool draws_controls() const override { return true; }
            void label(const nkx::canvas&, const nkx::ui::control_view&,
                       const nkx::ui::label_options& options) const override {
                align = options.align;
            }
    };
}

TEST_SUITE("ui::adapters") {
    TEST_CASE("a label's alignment as nkx::align reaches the painter as Nuklear's flags, middle by default") {
        ui_test::menu_frames f;
        align_recorder painter;
        nkx::ui::set_control_painter(*f.ui, &painter);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::label(ui, "Right", {.wrap = false, .align = nkx::align::right}); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK((painter.align & NK_TEXT_ALIGN_RIGHT) != 0);
        CHECK((painter.align & NK_TEXT_ALIGN_MIDDLE) != 0);
        nkx::ui::label_options legacy{.wrap = false, .align = NK_TEXT_CENTERED};
        CHECK(static_cast<nk_flags>(legacy.align) == static_cast<nk_flags>(NK_TEXT_CENTERED));
        nkx::ui::set_control_painter(*f.ui, nullptr);
    }

    TEST_CASE("the default painter aligns a label, and its mnemonic's underline with it (§16.3)") {
        ui_test::menu_frames f;
        f.ctx.style.text.padding = nk_vec2(3, 0); // Nuklear's padding arithmetic, mirrored
        nkx::ui::text_align align = nkx::align::right;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::label(ui, "&Name", {.wrap = false, .align = align}); }
            }
        };
        const auto check = [&](const char* what) {
            CAPTURE(what);
            f.run(ui_test::move(0, 0), body);
            REQUIRE(f.texts.size() == 1);
            const float text_x = f.texts[0].x;
            CHECK(text_x > 100); // not at the left
            bool under = false;
            for (const struct nk_rect& r : f.fills) {
                under = under || (r.h == 1 && r.x == text_x && r.w == 8); // the N, 8 pixels wide
            }
            CHECK(under);
        };
        check("right");
        align = nkx::align::center;
        check("centred");
        align = NK_TEXT_RIGHT;
        check("Nuklear's right");
    }

    TEST_CASE("a wrapped label's mnemonic is underlined on the line it wraps to") {
        ui_test::menu_frames f; // 8 pixels a byte
        f.ctx.style.text.padding = nk_vec2(2, 1);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 80, 1, 100.0f) { (void)nkx::ui::label(ui, "Find what &now", {.wrap = true}); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const ui_test::menu_frames::text* second = nullptr;
        for (const auto& t : f.texts) {
            if (t.s == "now") second = &t;
        }
        REQUIRE(second != nullptr); // "Find what " fits 96 pixels, "now" wraps
        bool under = false;
        for (const struct nk_rect& r : f.fills) {
            under = under || (r.h == 1 && r.x == second->x && r.w == 8 && r.y > second->y);
        }
        CHECK(under);
    }

    TEST_CASE("radio buttons over an enum and a short; property rows over a double and a size_t") {
        ui_test::menu_frames f;
        difficulty level = difficulty::easy;
        short count = 0;
        double ratio = 0.5;
        std::size_t width = 100;
        struct nk_rect hard{}, three{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::radio(ui, "&Easy", level, difficulty::easy); }
                nkx_row(ui, 28, 1) {
                    hard = nkx::next_widget_bounds(ui);
                    (void)nkx::ui::radio(ui, "&Hard", level, difficulty::hard);
                }
                nkx_row(ui, 28, 1) {
                    three = nkx::next_widget_bounds(ui);
                    (void)nkx::ui::radio(ui, "&Three", count, 3);
                }
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    (void)nkx::ui::property_row(ui, "Ratio", ratio, {0.0, 1.0, 0.1});
                    (void)nkx::ui::property_row(ui, "Width", width, {0, 4096});
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        const auto click = [&](struct nk_rect r) {
            const struct nk_vec2 p = nk_vec2(r.x + 6, r.y + r.h / 2);
            f.run(ui_test::at(p), body);
            f.run(ui_test::press_at(p), body);
            f.run(ui_test::release_at(p), body);
            f.run(ui_test::move(0, 0), body);
        };
        click(hard);
        CHECK(level == difficulty::hard);
        click(three);
        CHECK(count == 3);
        CHECK(width == 100); // unchanged through the int row
        CHECK(ratio == doctest::Approx(0.5));
    }

    TEST_CASE("a double property row keeps a double's precision; a long double goes through it") {
        ui_test::menu_frames f;
        double fine = 0.5;
        long double wide = 0.25L;
        bool changed = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    changed = nkx::ui::property_row(ui, "Fine", fine, {0.0, 1.0, 1e-9}) || changed;
                    (void)nkx::ui::property_row(ui, "Wide", wide, {0.0L, 1.0L, 0.125L});
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        const auto at = f.where("0.5");
        REQUIRE(at.has_value());
        const struct nk_vec2 arrow = nk_vec2(at->x + 24 + 12, at->y + 4); // the right arrow, past the value: a step up
        f.run(ui_test::at(arrow), body);
        f.run(ui_test::press_at(arrow), body);
        f.run(ui_test::release_at(arrow), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(changed);
        CHECK(fine == doctest::Approx(0.5 + 1e-9).epsilon(1e-12)); // a float would have stayed at 0.5
        CHECK(fine != 0.5);
        CHECK(wide == 0.25L);
    }

    TEST_CASE("a NaN in a number row isn't reported changed on every frame") {
        ui_test::menu_frames f;
        double d = std::numeric_limits<double>::quiet_NaN();
        float x = std::numeric_limits<float>::quiet_NaN();
        int changes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    changes += nkx::ui::property_row(ui, "D", d, {0.0, 1.0, 0.1}) ? 1 : 0;
                    changes += nkx::ui::property_row(ui, "X", x, {0.0f, 1.0f, 0.1f}) ? 1 : 0;
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(changes == 0);
    }

    TEST_CASE("a splitter and a property grid take the name, then the caller's state") {
        ui_test::menu_frames f;
        nkx::ui::splitter_state split{.ratio = 0.25f, .dragging = false};
        nkx::ui::property_grid_state props;
        bool same_state = false;
        float first_width = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_splitter(ui, "split", split, {.height = 100, .gap = 0}) {
                    nkx_ui_pane(ui) { first_width = nk_window_get_content_region(ui.native()).w; }
                    nkx_ui_pane(ui) {}
                }
                nkx::ui::property_grid grid(ui, "props", props, {.height = 100});
                same_state = &grid.state() == &props;
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(same_state);
        CHECK(first_width < 150); // a quarter of the width, not the default half
    }

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    TEST_CASE("the former orders still work (deprecated)") {
        ui_test::menu_frames f;
        std::string text = "x";
        const std::vector<std::string> items{"a", "b"};
        nkx::ui::list_state rows;
        nkx::ui::tree_state nodes;
        nkx::ui::splitter_state split;
        nkx::ui::property_grid_state props;
        bool built = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit_combo(ui, "open", text, items); }
                nkx_ui_list(ui, rows, "files", 2, {.height = 80}) { built = true; }
                nkx_ui_tree(ui, nodes, "tree", {.height = 80}) {}
                nkx_ui_splitter(ui, split, "split", {.height = 60}) {
                    nkx_ui_pane(ui) {}
                    nkx_ui_pane(ui) {}
                }
                nkx_ui_property_grid(ui, props, "props", {.height = 60}) {}
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(built);
    }
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
}
