/**
 * @file test_ui_string_list.cc
 * @brief nkx::ui::string_list: what converts to it, reading in place, and the widgets taking it
 * (docs/design/toolkit.md §14.2)
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <array>
#include <deque>
#include <list>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "ui_frames.hh"

using nkx::ui::string_list;

namespace {
    [[nodiscard]] std::string joined(string_list l) {
        std::string out;
        for (const std::string_view s : l) {
            out += s;
            out += '|';
        }
        return out;
    }

    // What converts: lists of strings held somewhere
    static_assert(std::is_convertible_v<const std::vector<std::string>&, string_list>);
    static_assert(std::is_convertible_v<const std::vector<std::string_view>&, string_list>);
    static_assert(std::is_convertible_v<std::span<const std::string>, string_list>);
    static_assert(std::is_convertible_v<const std::array<const char*, 2>&, string_list>);
    static_assert(std::is_convertible_v<const char* const (&)[2], string_list>);
    // What doesn't: one string (a range of char), and strings made on the fly (a view would dangle)
    static_assert(!std::is_convertible_v<const std::string&, string_list>);
    static_assert(!std::is_convertible_v<std::string_view, string_list>);
    static_assert(!std::is_convertible_v<const char*, string_list>);
    using made = decltype(std::views::iota(0, 3) | std::views::transform([](int i) { return std::to_string(i); }));
    static_assert(!std::is_convertible_v<const made&, string_list>);
    static_assert(!std::is_convertible_v<const std::vector<bool>&, string_list>);
    static_assert(!std::is_convertible_v<const std::list<std::string>&, string_list>); // not random access
    // Its iterators are random access and outlive a temporary list
    static_assert(std::random_access_iterator<string_list::iterator>);
    static_assert(std::ranges::borrowed_range<string_list>);
}

TEST_SUITE("ui::string_list") {
    TEST_CASE("braced literals, vectors, spans and arrays read in place") {
        CHECK(joined({"OK", "Cancel"}) == "OK|Cancel|");
        const std::vector<std::string> strings{"a", "bb"};
        CHECK(joined(strings) == "a|bb|");
        const std::vector<std::string_view> views{"x"};
        CHECK(joined(views) == "x|");
        const std::array<const char*, 3> cs{"1", "2", "3"};
        CHECK(joined(cs) == "1|2|3|");
        const char* const raw[] = {"p", "q"};
        CHECK(joined(raw) == "p|q|");
        CHECK(joined(std::span<const std::string>(strings).subspan(1)) == "bb|");
        const string_list empty;
        CHECK(empty.empty());
        CHECK(joined(empty).empty());
        const string_list l = strings;
        CHECK(l.size() == 2);
        CHECK(l[1] == "bb");
        // Not contiguous: read through the range
        const std::deque<std::string> queue{"d1", "d2"};
        CHECK(joined(queue) == "d1|d2|");
        // Random access, and ranges algorithms
        CHECK(*std::ranges::find(l, "bb") == "bb");
        CHECK(l.end() - l.begin() == 2);
    }

    TEST_CASE("spans of mutable strings and views (a span's constness is shallow)") {
        std::vector<std::string> strings{"m1", "m2"};
        std::vector<std::string_view> views{"v1"};
        std::vector<const char*> cs{"c1"};
        CHECK(joined(std::span<std::string>(strings)) == "m1|m2|");
        CHECK(joined(std::span<std::string_view>(views)) == "v1|");
        CHECK(joined(std::span<const char*>(cs)) == "c1|");
        CHECK(joined(strings) == "m1|m2|"); // a non-const vector
    }

    TEST_CASE("a list kept from a temporary span reads the vector's strings, which outlive the span") {
        const std::vector<std::string> strings{"kept", "too"};
        const string_list l = std::span<const std::string>(strings); // the span ends here; the strings don't
        CHECK(l.size() == 2);
        CHECK(l[0] == "kept");
        CHECK(l[1] == "too");
    }

    TEST_CASE("the widgets take any of them: a combo box of literals, tabs from a vector") {
        ui_test::menu_frames f;
        int selected = 0, current = 0;
        const std::vector<std::string> pages{"General", "Advanced"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::combo_box(ui, "kind", selected, {"Integer", "Real"}); }
                (void)nkx::ui::tab_bar(ui, pages, current);
                (void)nkx::ui::tab_bar(ui, "named", {"One", "Two"});
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Integer").has_value());
        CHECK(f.where("Advanced").has_value());
        CHECK(f.where("Two").has_value());
    }

    TEST_CASE("vectors to list rows, dialog buttons, editable combo boxes and property rows; braced lists across frames") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        const std::vector<std::string> cells{"name.txt", "12"};
        const std::vector<std::string> buttons{"Yes", "No"};
        const std::vector<std::string> history{"calc", "write"};
        std::string text;
        int kind = 0, width = 10;
        bool open = false; // the dialog last: a modal takes the input from the window
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "files", 1, {.height = 60, .columns = {{"Name", 0}, {"Size", 60}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        (void)nkx::ui::list_row(ui, i, cells);
                    }
                }
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit_combo(ui, "open", text, history); }
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    (void)nkx::ui::property_row(ui, "Kind", kind, {"Window", "Dialog"}); // a braced list
                    (void)nkx::ui::property_row(ui, "Width", width, {0, 100});           // a range, step 1
                }
            }
            nkx_ui_dialog(ui, "D", open, {.size = {200, 100}, .title = "D", .position = nk_vec2(300, 200)}) {
                (void)nkx::ui::dialog_buttons(ui, buttons, {.default_index = 0, .cancel_index = 1});
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("name.txt").has_value());
        // The kind's list, from a braced list, dropped down: the popup layer keeps its own copy across frames
        const auto window = f.where("Window");
        REQUIRE(window.has_value());
        f.run(ui_test::at(*window), body);
        f.run(ui_test::press_at(*window), body);
        f.run(ui_test::release_at(*window), body);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Dialog").has_value());
        open = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Yes").has_value());
    }
}
