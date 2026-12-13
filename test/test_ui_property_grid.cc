/**
 * @file test_ui_property_grid.cc
 * @brief Unit tests for the toolkit's property grid: sections, the typed rows
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>

#include <limits>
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
                        (void)nkx::ui::property_text(ui, "Version", "1.0");
                    }
                }
            }
        }
    };
}

TEST_SUITE("ui::property_grid") {
    TEST_CASE("sections with the same title open and close on their own; a section in a section: its rows indented "
              "further, the outer section's rows after it still the outer's") {
        menu_frames f;
        std::string top_twin = "top", outer_twin = "outer";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 350, .row_height = 24}) {
                    nkx_ui_property_section(ui, "Same") { (void)nkx::ui::property_text(ui, "First", "1"); }
                    nkx_ui_property_section(ui, "Same") { (void)nkx::ui::property_text(ui, "Second", "2"); }
                    (void)nkx::ui::property_text(ui, "Top", "t");
                    (void)nkx::ui::property_row(ui, "Twin", top_twin);
                    nkx_ui_property_section(ui, "Outer") {
                        nkx_ui_property_section(ui, "Inner") { (void)nkx::ui::property_text(ui, "Deep", "d"); }
                        (void)nkx::ui::property_text(ui, "After", "a");
                        (void)nkx::ui::property_row(ui, "Twin", outer_twin); // (Outer's: not the top one)
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(f.where("Top").has_value());
        REQUIRE(f.where("After").has_value());
        REQUIRE(f.where("Deep").has_value());
        CHECK(f.where("After")->x > f.where("Top")->x);  // (in Outer)
        CHECK(f.where("Deep")->x > f.where("After")->x); // (in Inner, in Outer)
        // Typed into Outer's "Twin", the top one keeps its text: the rows after Inner are Outer's
        const auto outer = f.where("outer");
        REQUIRE(outer.has_value());
        f.run(press_at(*outer), body);
        f.run(release_at(*outer), body);
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, body);
        f.run(move(0, 0), body);
        CHECK(outer_twin.find('X') != std::string::npos);
        CHECK(top_twin == "top");
        const auto header = f.where("Same");
        REQUIRE(header.has_value());
        f.run(press_at(*header), body);
        f.run(release_at(*header), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.where("First").has_value());
        CHECK(f.where("Second").has_value()); // (the other "Same": still open)
    }

    TEST_CASE("rows are keyed by mixed identities: section A's row B/C and section A/B's row C are two; property_text "
              "reports hover (§31.10)") {
        menu_frames f;
        int x = 7, y = 9;
        nkx::widget_result text{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 350, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx_ui_property_section(ui, "A") {
                        (void)nkx::ui::property_row(ui, "B/C", x, {0, 100, 1});
                    }
                    nkx_ui_property_section(ui, "A/B") {
                        (void)nkx::ui::property_row(ui, "C", y, {0, 100, 1});
                        text = nkx::ui::property_text(ui, "Note", "hello");
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(K::tab); // B/C's
        f.run(move(0, 0), body);
        f.ui->key_event(K::up);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(x == 8);
        CHECK(y == 9);
        f.ui->key_event(K::tab); // C's
        f.run(move(0, 0), body);
        f.ui->key_event(K::up);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(x == 8);
        CHECK(y == 10);
        const auto hello = f.where("hello");
        REQUIRE(hello.has_value());
        f.run(at(*hello), body);
        f.run(at(*hello), body);
        CHECK(text.hovered);
    }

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

    TEST_CASE("number rows take the keyboard: Tab reaches them, the arrows step within the range (§24.3)") {
        menu_frames f;
        std::string name = "x";
        int count = 9;
        float scale = 0.5f;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 200, .name_ratio = 0.4f, .row_height = 24}) {
                    nkx::ui::property_row(ui, "Name", name);
                    nkx::ui::property_row(ui, "Count", count, {0, 10, 2});
                    nkx::ui::property_row(ui, "Scale", scale, {0.0f, 1.0f, 0.25f});
                }
            }
        };
        const auto key = [&](K k) {
            f.ui->key_event(k, true);
            f.ui->key_event(k, false);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        key(K::tab); // Name
        key(K::tab); // Count
        key(K::up);
        CHECK(count == 10); // 9 + 2, within the range
        key(K::down);
        key(K::left);
        CHECK(count == 6);
        key(K::tab); // Scale
        key(K::right);
        CHECK(scale == doctest::Approx(0.75f));
        CHECK(count == 6); // the keys are the focused row's
    }

    TEST_CASE("a number row being typed in: the arrows are the text's, Tab away commits it; a step stops at the range's "
              "end (§24.3)") {
        menu_frames f;
        int count = 5;
        int big = std::numeric_limits<int>::max();
        float scale = 0.5f;
        nkx::widget_result count_row{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 200, .name_ratio = 0.4f, .row_height = 24}) {
                    count_row = nkx::ui::property_row(ui, "Count", count, {0, 100, 1});
                    nkx::ui::property_row(ui, "Big", big, {0, std::numeric_limits<int>::max(), 1});
                    nkx::ui::property_row(ui, "Scale", scale, {0.0f, 1.0f, 0.25f});
                }
            }
        };
        const auto key = [&](K k) {
            f.ui->key_event(k, true);
            f.ui->key_event(k, false);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        // The number's text, at the right before the arrow (the middle drags)
        const struct nk_vec2 mid = nk_vec2(count_row.bounds.x + count_row.bounds.w - 22,
                                           count_row.bounds.y + count_row.bounds.h / 2);
        f.run(press_at(mid), body); // into the field's text
        f.run(release_at(mid), body);
        f.run([&](nk_context* c) { nk_input_unicode(c, '7'); }, body);
        // Left as a backend sends it: to the toolkit and to Nuklear
        f.ui->key_event(K::left, true);
        f.ui->key_event(K::left, false);
        f.run([&](nk_context* c) {
            nk_input_key(c, NK_KEY_LEFT, nk_true);
        }, body);
        f.run([&](nk_context* c) { nk_input_key(c, NK_KEY_LEFT, nk_false); }, body);
        CHECK(count == 5); // the arrow moved the text's cursor, not the value
        key(K::tab);       // away, the typed text committed
        f.run(move(0, 0), body);
        CHECK(count == 57);

        key(K::up); // Big has the focus now: at its end, it stays
        CHECK(big == std::numeric_limits<int>::max());
    }

    TEST_CASE("a number row being typed in, left for the text row above it (Shift+Tab, or a click): the text row "
              "takes the keys from the first frame, and the number is committed") {
        for (const bool by_click : {false, true}) {
            CAPTURE(by_click);
            menu_frames f;
            std::string name = "nm";
            int count = 5;
            nkx::widget_result count_row{};
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_ui_property_grid(ui, "props", {.height = 200, .name_ratio = 0.4f, .row_height = 24}) {
                        nkx::ui::property_row(ui, "Name", name);
                        count_row = nkx::ui::property_row(ui, "Count", count, {0, 100, 1});
                    }
                }
            };
            const auto typed = [](char ch) { return [=](nk_context* c) { nk_input_char(c, ch); }; };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            const struct nk_vec2 mid = nk_vec2(count_row.bounds.x + count_row.bounds.w - 22,
                                               count_row.bounds.y + count_row.bounds.h / 2);
            f.run(press_at(mid), body); // into the number's text
            f.run(release_at(mid), body);
            f.run(typed('7'), body);
            const auto text_row = f.where("nm");
            REQUIRE(text_row.has_value());
            if (by_click) {
                f.run(press_at(*text_row), body);
                f.run(release_at(*text_row), body);
            } else {
                f.ui->key_event(K::tab, true, {.shift = true});
                f.ui->key_event(K::tab, false, {.shift = true});
                f.run(move(0, 0), body);
            }
            CHECK(count == 57);
            f.run(typed('a'), body);
            f.run(typed('b'), body);
            CHECK(name.find("ab") != std::string::npos);
            CHECK(count == 57);
        }
    }
}

namespace {
    template<typename V>
    concept property_row_takes = requires(nkx::ui::context& ui, V value) { nkx::ui::property_row(ui, "x", value); };
}

TEST_SUITE("ui::property_grid") {
    TEST_CASE("a const string isn't a read-only row by mistake: property_text is (§29.8)") {
        static_assert(property_row_takes<std::string&>);
        static_assert(!property_row_takes<const std::string&>);
        CHECK(true);
    }
}
