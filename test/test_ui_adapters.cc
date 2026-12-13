/**
 * @file test_ui_adapters.cc
 * @brief Conventions and typed adapters (docs/design/toolkit.md §15.7): the name before the state, items before the
 * value; label alignment as nkx::align; radio buttons over enums; property rows over any number type (a double row:
 * §16.6). Splitters and
 * property grids take the name first too (§16.5)
 */

#include <doctest/doctest.h>

#include <type_traits>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "nuklearpp/ui/internals.hh"
#include "ui_frames.hh"

namespace toolkit_engine {
    /// A picture of an engine's: Nuklear sees it as the sub-image `id` of a w x h texture.
    struct picture {
        int id;
        nk_ushort w, h;
    };

    inline struct nk_image to_nk_image(const picture& p) {
        return nk_subimage_id(p.id, p.w, p.h, nk_rect(0, 0, p.w, p.h));
    }

    enum class stance { hold, attack, retreat };

    constexpr std::array<nkx::combo_choice<stance>, 3> choices(nkx::choices_for<stance>) {
        return {{{stance::hold, "Hold"}, {stance::attack, "Attack"}, {stance::retreat, "Retreat"}}};
    }

    /// An enumeration whose choices are generated: a view of choices made on the fly, returned by value.
    enum class level { low, mid, high };

    inline constexpr std::array<std::string_view, 3> level_names{"Low", "Mid", "High"};

    constexpr auto choices(nkx::choices_for<level>) {
        return std::views::iota(0, 3) | std::views::transform([](int i) {
            return nkx::combo_choice<level>{static_cast<level>(i), level_names[static_cast<std::size_t>(i)]};
        });
    }
}

namespace {
    enum class difficulty { easy, hard };

    class align_recorder final : public nkx::ui::control_painter {
        public:
            mutable nkx::flags<nkx::align> align{};
            [[nodiscard]] bool draws_controls() const override { return true; }
            void label(const nkx::canvas&, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override {
                align = v.align;
            }
    };
}

TEST_SUITE("ui::adapters") {
    TEST_CASE("a label's alignment as nkx::align reaches the painter as Nuklear's flags, middle by default") {
        ui_test::menu_frames f;
        align_recorder painter;
        f.ui->set_control_painter(&painter);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "Right", {.wrap = false, .align = nkx::align::right}); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(painter.align.has(nkx::align::right));
        CHECK(painter.align.has(nkx::align::middle)); // both axes said
        static_assert(!std::is_convertible_v<nk_flags, nkx::flags<nkx::align>>); // one alignment type (§29.1)
        f.ui->set_control_painter(nullptr);
    }

    TEST_CASE("the default painter aligns a label, and its mnemonic's underline with it (§16.3)") {
        ui_test::menu_frames f;
        f.ctx.style.text.padding = nk_vec2(3, 0); // Nuklear's padding arithmetic, mirrored
        nkx::flags<nkx::align> align = nkx::align::right;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::label(ui, "&Name", {.wrap = false, .align = align}); }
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
    }

    TEST_CASE("a wrapped label's mnemonic is underlined on the line it wraps to") {
        ui_test::menu_frames f; // 8 pixels a byte
        f.ctx.style.text.padding = nk_vec2(2, 1);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 80, 1, 100.0f) { nkx::ui::label(ui, "Find what &now", {.wrap = true}); }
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

    TEST_CASE("a label's mnemonic is underlined under its letter wherever the cell falls, though Nuklear draws the "
              "text in its unrounded cell") {
        ui_test::menu_frames f; // 8 pixels a byte, 12 high
        f.ctx.style.text.padding = nk_vec2(3, 0);
        float width = 300;
        nkx::flags<nkx::align> align = nkx::align::right;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, width, 100), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 3) {
                    nkx::ui::label(ui, "a");
                    nkx::ui::label(ui, "b");
                    nkx::ui::label(ui, "&File", {.wrap = false, .align = align});
                }
            }
        };
        int off = 0;
        for (const nkx::flags<nkx::align> a : {nkx::flags<nkx::align>(nkx::align::right),
                                                nkx::flags<nkx::align>(nkx::align::center)}) {
            align = a;
            for (width = 280; width < 340; width += 0.125f) {
                f.run(ui_test::move(0, 0), body);
                const auto file = std::ranges::find_if(f.texts, [](const auto& t) { return t.s == "File"; });
                REQUIRE(file != f.texts.end());
                const bool under = std::ranges::any_of(f.fills, [&](const struct nk_rect& r) {
                    return r.h == 1 && r.x == file->x && r.w == 8;
                });
                off += under ? 0 : 1;
            }
        }
        CHECK(off == 0);
    }

    TEST_CASE("a wrapped label's mnemonic is underlined on the line Nuklear breaks it to, wherever the cell falls") {
        ui_test::menu_frames f; // 8 pixels a byte, 12 high
        f.ctx.style.text.padding = nk_vec2(2, 1);
        float width = 200;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, width, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 120, 3) {
                    nkx::ui::label(ui, "a");
                    nkx::ui::label(ui, "b");
                    nkx::ui::label(ui, "aaaa bbbb cc dd eee &Zed fff", {.wrap = true});
                }
            }
        };
        int off = 0;
        for (width = 200; width < 260; width += 0.125f) {
            f.run(ui_test::move(0, 0), body);
            const auto line = std::ranges::find_if(f.texts, [](const auto& t) {
                return t.s.find("Zed") != std::string::npos;
            });
            REQUIRE(line != f.texts.end());
            const float z_x = line->x + 8.0f * static_cast<float>(line->s.find("Zed"));
            const bool under = std::ranges::any_of(f.fills, [&](const struct nk_rect& r) {
                return r.h == 1 && r.x == z_x && r.w == 8 && r.y == line->y + 12 - 1;
            });
            off += under ? 0 : 1;
        }
        CHECK(off == 0);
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
                nkx_row(ui, 28, 1) { nkx::ui::radio(ui, "&Easy", level, difficulty::easy); }
                nkx_row(ui, 28, 1) {
                    hard = nkx::next_widget_bounds(ui);
                    nkx::ui::radio(ui, "&Hard", level, difficulty::hard);
                }
                nkx_row(ui, 28, 1) {
                    three = nkx::next_widget_bounds(ui);
                    nkx::ui::radio(ui, "&Three", count, 3);
                }
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx::ui::property_row(ui, "Ratio", ratio, {0.0, 1.0, 0.1});
                    nkx::ui::property_row(ui, "Width", width, {0, 4096});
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
                    nkx::ui::property_row(ui, "Wide", wide, {0.0L, 1.0L, 0.125L});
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
                same_state = &nkx::ui::internal_access::state(grid) == &props;
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(same_state);
        CHECK(first_width < 150); // a quarter of the width, not the default half
    }

    TEST_CASE("an enumeration that declares its choices: a combo box and a property row take its variable") {
        ui_test::menu_frames f;
        toolkit_engine::stance box = toolkit_engine::stance::hold;
        toolkit_engine::stance row = toolkit_engine::stance::attack;
        int changes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    changes += nkx::ui::combo_box(ui, "stance", box) ? 1 : 0;
                }
                nkx_ui_property_grid(ui, "props", {.height = 180, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx_ui_property_section(ui, "Unit") {
                        changes += nkx::ui::property_row(ui, "Stance", row) ? 1 : 0;
                    }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Hold").has_value());   // the box shows its value's text
        CHECK(f.where("Attack").has_value()); // and so does the row

        // Tab focuses the box; Down chooses the next choice's value
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event(nkx::ui::key::down, true);
        f.ui->key_event(nkx::ui::key::down, false);
        f.run(ui_test::move(0, 0), body);
        CHECK(box == toolkit_engine::stance::attack);
        CHECK(changes == 1);

        // the row's editor: focused by a click on its box, Down chooses the next
        const auto name = f.where("Stance");
        REQUIRE(name.has_value());
        const struct nk_vec2 editor{name->x + 170, name->y};
        f.run(ui_test::at(editor), body);
        f.run(ui_test::press_at(editor), body);
        f.run(ui_test::release_at(editor), body);
        f.ui->key_escape(); // the list went down: up again
        f.run(ui_test::move(editor.x, editor.y), body);
        f.ui->key_event(nkx::ui::key::down, true);
        f.ui->key_event(nkx::ui::key::down, false);
        f.run(ui_test::move(editor.x, editor.y), body);
        CHECK(row == toolkit_engine::stance::retreat);
    }

    TEST_CASE("an enumeration's choices: a value no choice has shows an empty box; generated choices work too") {
        ui_test::menu_frames f;
        auto box = static_cast<toolkit_engine::stance>(7);
        toolkit_engine::level row = toolkit_engine::level::high;
        int changes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    changes += nkx::ui::combo_box(ui, "stance", box) ? 1 : 0;
                }
                nkx_ui_property_grid(ui, "props", {.height = 180, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx_ui_property_section(ui, "Unit") {
                        changes += nkx::ui::property_row(ui, "Level", row) ? 1 : 0;
                    }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(f.where("Hold").has_value()); // no choice has the value: the box is empty
        CHECK_FALSE(f.where("Attack").has_value());
        CHECK_FALSE(f.where("Retreat").has_value());
        CHECK(f.where("High").has_value());       // the generated choices' text
        CHECK(changes == 0);
        CHECK(box == static_cast<toolkit_engine::stance>(7)); // shown, not changed

        // Tab focuses the box; Down chooses a choice: a declared value
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event(nkx::ui::key::down, true);
        f.ui->key_event(nkx::ui::key::down, false);
        f.run(ui_test::move(0, 0), body);
        CHECK(box == toolkit_engine::stance::hold);
        CHECK(changes == 1);
    }

    TEST_CASE("an engine picture in the toolkit: a tool button, a tree node's icon option") {
        ui_test::menu_frames f;
        const toolkit_engine::picture coin{7, 16, 16};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_toolbar(ui) {
                    (void)nkx::ui::tool_button(ui, coin);
                }
                nkx_ui_tree(ui, "units", {.height = 180}) {
                    nkx_ui_tree_node(ui, "Archer", {.icon = coin}) {}
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        REQUIRE(f.image_ids.size() == 2);
        CHECK(f.image_ids[0] == 7);
        CHECK(f.image_ids[1] == 7);
    }
}
