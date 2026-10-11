/**
 * @file test_tree.cc
 * @brief Unit tests for nkx::tree, nkx::bool_tree, nkx::tree_element and their macros
 */

#include <doctest/doctest.h>
#include <nuklearpp/tree.hh>

#include "widget_frames.hh"

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

using test_support::frames;
using test_support::no_input;

namespace {
    // A full click at a point: press in one frame, release in the next
    template<typename Body>
    void click(frames& f, int x, int y, Body&& body) {
        f.run([x, y](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([x, y](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
    }

    // The first header of a window: the first row, below the window padding
    constexpr int header_x = 200;
    constexpr int header_y = 12;
}

TEST_SUITE("nuklearpp_tree") {

    TEST_CASE("tree ids accept any integer, and fold wide ones") {
        static_assert(std::is_convertible_v<int, nkx::id>);
        static_assert(std::is_convertible_v<std::size_t, nkx::id>);
        static_assert(std::is_convertible_v<std::uint8_t, nkx::id>);
        static_assert(!std::is_convertible_v<bool, nkx::id>);
        static_assert(nkx::detail::tree_seed(7) == 7);
        static_assert(nkx::detail::tree_seed(-1) == -1);
        static_assert(nkx::detail::tree_seed(-1) != nkx::detail::tree_seed(0));
        static_assert(nkx::detail::tree_seed(std::uint64_t{1} << 32) != nkx::detail::tree_seed(0));
        static_assert(nkx::detail::tree_seed(nkx::id{"a"}) != nkx::detail::tree_seed(nkx::id{"b"})); // a name too
        // One order with options: options first (§29.8)
        static_assert(std::is_constructible_v<nkx::tree, nkx::context_ref, nkx::tree_site, nkx::tree_options,
                                              nkx::tree_kind, const char*>);
        static_assert(!std::is_constructible_v<nkx::tree, nkx::context_ref, nkx::tree_site, nkx::tree_kind,
                                               nkx::tree_options, const char*>);
        constexpr nkx::tree_options options{.open = true, .id = std::size_t{3}};
        static_assert(nkx::detail::tree_seed(options.id) == 3);
        CHECK(true);
    }

    TEST_CASE("a tree starts closed: the header is drawn, the content isn't run") {
        frames f;
        bool content = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_tree(ctx, nkx::tree_kind::tab, "Widgets ", 2) {
                content = true;
            }
        });
        CHECK(f.drew("Widgets 2"));
        CHECK_FALSE(content);
    }

    TEST_CASE("open = true opens it the first time; clicking the header closes and reopens it") {
        frames f;
        int runs = 0;
        auto body = [&](nkx::context_ref ctx) {
            nkx_tree(ctx, {.open = true}, nkx::tree_kind::tab, "Section") {
                ++runs;
                nkx_row(ctx, 20, 1) { nkx::label(ctx, "inside"); }
            }
        };
        f.run(no_input, body);
        CHECK(runs == 1);
        CHECK(f.drew("inside"));

        click(f, header_x, header_y, body); // closes on release
        runs = 0;
        f.run(no_input, body);
        CHECK(runs == 0);

        click(f, header_x, header_y, body);
        runs = 0;
        f.run(no_input, body);
        CHECK(runs == 1);
    }

    TEST_CASE("content is indented, and the indentation ends with the tree") {
        frames f;
        float outside = 0.0f;
        float inside = 0.0f;
        float nested = 0.0f;
        float after = 0.0f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 20, 1) { outside = nkx::next_widget_bounds(ctx).x; nkx::label(ctx, "a"); }
            nkx_tree(ctx, {.open = true}, nkx::tree_kind::tab, "Outer") {
                nkx_row(ctx, 20, 1) { inside = nkx::next_widget_bounds(ctx).x; nkx::label(ctx, "b"); }
                nkx_tree(ctx, {.open = true}, nkx::tree_kind::node, "Inner") {
                    nkx_row(ctx, 20, 1) { nested = nkx::next_widget_bounds(ctx).x; nkx::label(ctx, "c"); }
                }
            }
            nkx_row(ctx, 20, 1) { after = nkx::next_widget_bounds(ctx).x; nkx::label(ctx, "d"); }
        });
        CHECK(inside > outside);
        CHECK(nested > inside);
        CHECK(after == doctest::Approx(outside));
    }

    TEST_CASE("trees in a loop share one state unless they have ids") {
        frames f;
        int with_ids = 0;
        int without_ids = 0;
        f.run(no_input, [&](nkx::context_ref ctx) {
            for (int i = 0; i < 2; ++i) {
                nkx_tree(ctx, {.open = i == 0, .id = i}, nkx::tree_kind::node, "Item ", i) { ++with_ids; }
            }
            for (int i = 0; i < 2; ++i) {
                // same source line, no id: the second tree finds the state the first one created (open)
                nkx_tree(ctx, {.open = i == 0}, nkx::tree_kind::node, "Shared ", i) { ++without_ids; }
            }
        });
        CHECK(with_ids == 1);
        CHECK(without_ids == 2);
    }

    TEST_CASE("two trees on one source line are two (§31.14)") {
        frames f;
        int first = 0, second = 0;
        f.run(no_input, [&](nkx::context_ref ctx) {
            // clang-format off
            nkx_tree(ctx, {.open = true}, nkx::tree_kind::node, "A") { ++first; } nkx_tree(ctx, nkx::tree_kind::node, "B") { ++second; }
            // clang-format on
        });
        CHECK(first == 1);
        CHECK(second == 0); // (its own state: closed, as it starts)
    }

    TEST_CASE("tree_state: your bool decides, and clicking the header flips it") {
        frames f;
        bool open = false;
        int runs = 0;
        auto body = [&](nkx::context_ref ctx) {
            nkx_bool_tree(ctx, nkx::tree_kind::tab, open, "Mine") { ++runs; }
        };
        f.run(no_input, body);
        CHECK(runs == 0);

        open = true; // opened from code
        f.run(no_input, body);
        CHECK(runs == 1);

        click(f, header_x, header_y, body);
        CHECK_FALSE(open); // closed by the user
    }

    TEST_CASE("tree_element passes its selection through, and keys its state like nkx::tree") {
        frames f;
        bool selected = true;
        int runs = 0;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_tree_element(ctx, {.open = true}, nkx::tree_kind::node, selected, "main.cc") { ++runs; }
        });
        CHECK(selected);
        CHECK(runs == 1);
        CHECK(f.drew("main.cc"));
    }

    TEST_CASE("the class works without the macro, with an explicit key") {
        frames f;
        bool content = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            if (nkx::tree t(ctx, nkx::tree_site{"settings"}, {.open = true}, nkx::tree_kind::tab, "Settings"); t) {
                content = true;
            }
        });
        CHECK(content);
    }

    TEST_CASE("a tree takes its options right after the context, as every other widget (§25.10)") {
        frames f;
        std::vector<bool> open(3, false);
        f.run(no_input, [&](nkx::context_ref ctx) {
            for (int i = 0; i < 3; ++i) {
                nkx_tree(ctx, {.open = i == 1, .id = i}, nkx::tree_kind::node, "Item ", i) { open[static_cast<std::size_t>(i)] = true; }
            }
        });
        CHECK_FALSE(open[0]);
        CHECK(open[1]); // its own state, apart from its loop's siblings
        CHECK_FALSE(open[2]);
    }
}
