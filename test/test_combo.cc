/**
 * @file test_combo.cc
 * @brief Unit tests for nkx::combo and nkx::dropdown
 */

#include <doctest/doctest.h>
#include <nuklearpp/combo.hh>
#include <nuklearpp/menu.hh>

#include "widget_frames.hh"

#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

using test_support::frames;

namespace combo_test {
    /// An enumeration that declares its choices, for nkx::combo's overload taking its variable alone.
    enum class speed { walk, run, sprint };

    constexpr std::array<nkx::combo_choice<speed>, 3> choices(nkx::choices_for<speed>) {
        return {{{speed::walk, "Walk"}, {speed::run, "Run"}, {speed::sprint, "Sprint"}}};
    }
}
using test_support::no_input;

namespace {
    enum class mode { fast, safe, slow };

    template<typename Body>
    void click(frames& f, struct nk_rect r, Body&& body) {
        const int x = static_cast<int>(r.x + r.w / 2);
        const int y = static_cast<int>(r.y + r.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
    }

    /// The bounds of the n-th item of an open list combo: items fill rows below the header, inside the popup
    struct nk_rect item_bounds(const nk_context& ctx, struct nk_rect header, int n) {
        // (Nuklear's automatic row height in the popup)
        const float item = ctx.style.font->height + 2 * ctx.style.text.padding.y + 2 * ctx.style.window.min_row_height_padding;
        const float spacing = ctx.style.window.spacing.y;
        const struct nk_vec2 padding = ctx.style.window.combo_padding;
        const float top = header.y + header.h + padding.y;
        return nk_rect(header.x + padding.x + 4, top + static_cast<float>(n) * (item + spacing) + 2,
                       header.w - 2 * padding.x - 8, item - 4);
    }

    bool filled_with(nk_context& ctx, struct nk_color color) {
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &ctx) {
            if (cmd->type == NK_COMMAND_RECT_FILLED) {
                const auto c = reinterpret_cast<const struct nk_command_rect_filled*>(cmd)->color;
                if (c.r == color.r && c.g == color.g && c.b == color.b && c.a == color.a) {
                    return true;
                }
            }
        }
        return false;
    }
}

namespace {
    // Items are read in place: a range making strings on the fly is rejected (its text would dangle:
    // docs/design/toolkit.md §15.1)
    template<typename Range>
    concept combo_items = requires(nkx::context_ref ctx, int& selected, const Range& items) {
        nkx::combo(ctx, selected, items);
    };
    using made_strings =
        decltype(std::views::iota(0, 3) | std::views::transform([](int i) { return std::to_string(i); }));
    using made_views =
        decltype(std::views::iota(0, 3) | std::views::transform([](int) { return std::string_view("x"); }));
    static_assert(!combo_items<made_strings>);
    static_assert(combo_items<made_views>);
    static_assert(combo_items<std::vector<std::string>>);
    static_assert(combo_items<std::array<const char*, 2>>);
    static_assert(nkx::detail::in_place_text_range<std::vector<std::string_view>>);

    // Choices made on the fly are read by value
    enum class pick { a, b };
    using made_choices = decltype(std::views::iota(0, 2) | std::views::transform([](int i) {
                                      return nkx::combo_choice<pick>{static_cast<pick>(i), "x"};
                                  }));
    template<typename Range>
    concept choice_items = requires(nkx::context_ref ctx, pick& selected, const Range& choices) {
        nkx::combo(ctx, nkx::combo_options{}, selected, choices);
    };
    static_assert(choice_items<made_choices>);

    /// Instantiated (not run): the body reads choices made on the fly without a reference to a temporary
    [[maybe_unused]] void combo_of_made_choices(nkx::context_ref ctx) {
        pick selected = pick::a;
        const auto choices = std::views::iota(0, 2) | std::views::transform([](int i) {
                                 return nkx::combo_choice<pick>{static_cast<pick>(i), "x"};
                             });
        nkx::combo(ctx, nkx::combo_options{}, selected, choices);
    }
}

TEST_SUITE("nuklearpp_combo") {

    TEST_CASE("a combo shows the selected item; clicking another item selects it") {
        static constexpr std::array weapons{"Fist", "Pistol", "Shotgun", "Plasma", "BFG"};
        frames f;
        int selected = 1;
        struct nk_rect header{};
        bool changed = false; // on whichever frame of a click the item fires (press or release, per the build)
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 200.0f) {
                const auto result = nkx::combo(ctx, selected, weapons);
                header = result.bounds;
                changed = changed || result.changed;
            }
        };
        f.run(no_input, body);
        CHECK(f.drew("Pistol"));
        CHECK_FALSE(f.drew("Shotgun")); // closed: only the header

        click(f, header, body);
        f.run(no_input, body);
        CHECK(f.drew("Shotgun"));        // open: the items

        changed = false;
        click(f, item_bounds(f.ctx, header, 3), body);
        CHECK(changed);
        CHECK(selected == 3);
        f.run(no_input, body);
        CHECK(f.drew("Plasma"));
        CHECK_FALSE(f.drew("Shotgun"));  // closed again
    }

    TEST_CASE("a combo over an enumeration's declared choices writes the value of the item picked") {
        frames f;
        combo_test::speed s = combo_test::speed::run;
        struct nk_rect header{};
        bool changed = false;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 200.0f) {
                const auto result = nkx::combo(ctx, s);
                header = result.bounds;
                changed = changed || result.changed;
            }
        };
        f.run(no_input, body);
        CHECK(f.drew("Run"));
        click(f, header, body);
        f.run(no_input, body);
        changed = false;
        click(f, item_bounds(f.ctx, header, 2), body);
        CHECK(changed);
        CHECK(s == combo_test::speed::sprint);
        f.run(no_input, body);
        CHECK(f.drew("Sprint"));
    }

    TEST_CASE("a combo takes any range of strings and any index type") {
        std::vector<std::string> names{"alpha", "beta"};
        std::size_t index = 1;
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1) { nkx::combo(ctx, {.size = {150, 100}, .item_height = 20}, index, names); }
        });
        CHECK(f.drew("beta"));
    }

    TEST_CASE("a combo over values selects by value") {
        frames f;
        mode m = mode::safe;
        struct nk_rect header{};
        bool changed = false;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 1, 200.0f) {
                const auto result = nkx::combo(ctx, m, {{mode::fast, "Fast"}, {mode::safe, "Safe"}, {mode::slow, "Slow"}});
                header = result.bounds;
                changed = changed || result.changed;
            }
        };
        f.run(no_input, body);
        CHECK(f.drew("Safe"));
        click(f, header, body);
        f.run(no_input, body);
        changed = false;
        click(f, item_bounds(f.ctx, header, 0), body);
        CHECK(changed);
        CHECK(m == mode::fast);

        // clicking the selected value again is not a change
        click(f, header, body);
        f.run(no_input, body);
        changed = false;
        click(f, item_bounds(f.ctx, header, 0), body);
        CHECK_FALSE(changed);
    }

    TEST_CASE("dropdown headers: joined text, a color, a symbol") {
        frames f;
        const struct nk_color swatch{12, 34, 56, 255};
        nk_input_begin(&f.ctx);
        nk_input_end(&f.ctx);
        if (nk_begin(&f.ctx, "Widgets", nk_rect(0, 0, 408, 600), 0)) {
            const nkx::context_ref ctx(&f.ctx);
            nkx_grid(ctx, 25, 1) {
                nkx_dropdown(ctx, {200, 200}, "Total: ", 42) {}
                nkx_dropdown(ctx, {200, 200}, swatch) {}
                nkx_dropdown(ctx, {200, 200}, nkx::symbol::plus, "Add") {}
            }
        }
        nk_end(&f.ctx);
        CHECK(filled_with(f.ctx, swatch));
        nk_clear(&f.ctx);

        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_grid(ctx, 25, 1) {
                nkx_dropdown(ctx, {200, 200}, "Total: ", 42) {}
                nkx_dropdown(ctx, {200, 200}, nkx::symbol::plus, "Add") {}
            }
        });
        CHECK(f.drew("Total: 42"));
        CHECK(f.drew("Add"));
        CHECK(f.drew("+"));
    }

    TEST_CASE("a dropdown's content runs while open; close_menu closes it") {
        frames f;
        struct nk_rect header{};
        bool open = false;
        bool close_now = false;
        auto body = [&](nkx::context_ref ctx) {
            open = false;
            nkx_row(ctx, 25, 1, 200.0f) {
                header = nkx::next_widget_bounds(ctx);
                nkx_dropdown(ctx, {200, 200}, "Pick") {
                    open = true;
                    nkx_row(ctx, 25, 1) { nkx::label(ctx, "inside"); }
                    if (close_now) {
                        nkx::close_menu(ctx);
                    }
                }
            }
        };
        f.run(no_input, body);
        CHECK_FALSE(open);
        click(f, header, body);
        f.run(no_input, body);
        CHECK(open);
        CHECK(f.drew("inside"));

        close_now = true;
        f.run(no_input, body);
        close_now = false;
        f.run(no_input, body);
        CHECK_FALSE(open);
    }

    TEST_CASE("combos are told apart by order: opening the second leaves the first closed") {
        frames f;
        struct nk_rect second{};
        bool first_open = false;
        bool second_open = false;
        auto body = [&](nkx::context_ref ctx) {
            first_open = second_open = false;
            nkx_grid(ctx, 25, 1, 200.0f) {
                nkx_dropdown(ctx, {200, 100}, "First") { first_open = true; }
                second = nkx::next_widget_bounds(ctx);
                nkx_dropdown(ctx, {200, 100}, "Second") { second_open = true; }
            }
        };
        f.run(no_input, body);
        click(f, second, body);
        f.run(no_input, body);
        CHECK_FALSE(first_open);
        CHECK(second_open);
    }
}
