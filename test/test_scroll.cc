/**
 * @file test_scroll.cc
 * @brief Unit tests for scrolling groups (by name) and popups from code
 */

#include <doctest/doctest.h>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/popup.hh>

#include "widget_frames.hh"

using test_support::frames;
using test_support::no_input;

namespace {
    /// Where "row 0" was drawn in the last frame (-1: not drawn); content scrolls up as the offset grows
    [[nodiscard]] float first_row_y(const frames& f) {
        for (const auto& t : f.texts) {
            if (t.text == "row 0") {
                return t.y;
            }
        }
        return -1;
    }

    void rows(nk::context_ref ctx) {
        nk_grid(ctx, 20, 1) {
            for (int i = 0; i < 40; ++i) {
                nk::label(ctx, "row ", i);
            }
        }
    }
}

TEST_SUITE("nuklearpp_scroll") {

    TEST_CASE("group_scroll / set_group_scroll scroll a group opened by name") {
        frames f;
        nk_scroll seen{};
        bool request = false;
        const auto body = [&](nk::context_ref ctx) {
            if (request) {
                nk::set_group_scroll(ctx, "log", nk_scroll{0, 15}); // before the group: used when it is drawn
                request = false;
            }
            nk_row(ctx, 200, 1) {
                nk_group(ctx, "log") { rows(ctx); }
            }
            seen = nk::group_scroll(ctx, "log"); // after the group
        };
        f.run(no_input, body);
        CHECK(seen.y == 0);
        const float top = first_row_y(f);
        REQUIRE(top > 0);

        request = true;
        f.run(no_input, body);
        CHECK(seen.y == 15);
        CHECK(first_row_y(f) == doctest::Approx(top - 15)); // the content moved up

        f.run(no_input, body);
        CHECK(seen.y == 15); // kept by Nuklear between frames
    }

    TEST_CASE("a popup scrolls from its scope") {
        frames f;
        bool open = true;
        nk_scroll seen{};
        int frame = 0;
        const auto body = [&](nk::context_ref ctx) {
            if (auto p = nk::popup(ctx, open, "list", {10, 10, 200, 150})) {
                rows(ctx);
                if (frame == 1) {
                    p.set_scroll(nk_scroll{0, 60});
                }
                seen = p.scroll();
            }
            ++frame;
        };
        f.run(no_input, body);
        CHECK(seen.y == 0);
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(seen.y == 60);
    }

    TEST_CASE("a popup scrolls from inside an nk_popup block") {
        frames f;
        bool open = true;
        nk_scroll seen{};
        int frame = 0;
        const auto body = [&](nk::context_ref ctx) {
            nk_popup(ctx, open, "list", {10, 10, 200, 150}) {
                rows(ctx);
                if (frame == 1) {
                    nk::set_popup_scroll(ctx, nk_scroll{0, 80});
                }
                seen = nk::popup_scroll(ctx);
            }
            ++frame;
        };
        f.run(no_input, body);
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(seen.y == 80);
    }

    TEST_CASE("list_view builds only the visible rows, of any number") {
        frames f;
        std::size_t built = 0;
        std::size_t first = 99;
        const auto body = [&](nk::context_ref ctx) {
            built = 0;
            nk_row(ctx, 200, 1) {
                for (std::size_t i : nk::list_view(ctx, "big", 100000, {.row_height = 20})) {
                    if (built == 0) {
                        first = i;
                    }
                    nk::label(ctx, "row ", i);
                    ++built;
                }
            }
        };
        f.run(no_input, body);
        CHECK(first == 0);
        CHECK(built > 5);
        CHECK(built < 15); // about 200 px / (20 px + spacing)
        CHECK(f.drew("row 0"));
        CHECK_FALSE(f.drew("row 500"));
    }

    TEST_CASE("scroll_list_view_to shows a row first; a declared view reports its range") {
        frames f;
        const nk::list_view_options options{.row_height = 20};
        bool jump = false;
        std::size_t first = 0, count = 0, total = 0;
        const auto body = [&](nk::context_ref ctx) {
            if (jump) {
                nk::scroll_list_view_to(ctx, "big", 5000, options);
                jump = false;
            }
            nk_row(ctx, 200, 1) {
                nk::list_view view(ctx, "big", 100000, options);
                for (std::size_t i : view) {
                    nk::label(ctx, "row ", i);
                }
                first = view.first();
                count = view.count();
                total = view.total();
            }
        };
        f.run(no_input, body);
        jump = true;
        f.run(no_input, body);
        CHECK(first == 5000);
        CHECK(f.drew("row 5000"));
        CHECK(count > 5);
        CHECK(total == 100000);
    }

    TEST_CASE("a list that shrinks while scrolled past its end yields nothing, and recovers") {
        frames f;
        const nk::list_view_options options{.row_height = 20};
        std::size_t rows = 1000;
        std::size_t built = 0;
        bool to_top = false;
        const auto body = [&](nk::context_ref ctx) {
            if (to_top) {
                nk::scroll_list_view_to(ctx, "list", 0, options);
            }
            nk_row(ctx, 200, 1) {
                built = 0;
                for (std::size_t i : nk::list_view(ctx, "list", rows, options)) {
                    nk::label(ctx, "row ", i);
                    ++built;
                }
            }
        };
        f.run(no_input, [&](nk::context_ref ctx) { nk::scroll_list_view_to(ctx, "list", 900, options); body(ctx); });
        f.run(no_input, body);
        CHECK(built > 0);
        rows = 5;
        f.run(no_input, body);
        CHECK(built == 0);
        to_top = true;
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(built == 5); // all of them fit
    }

    TEST_CASE("a list view out of sight yields nothing and leaves the window balanced") {
        frames f;
        std::size_t built = 0;
        bool after = false;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 2000, 1) { nk::label(ctx, "tall"); } // pushes the list below the 600 px window
            nk_row(ctx, 200, 1) {
                for (std::size_t i : nk::list_view(ctx, "hidden", 50, {.row_height = 20})) {
                    (void)i;
                    ++built;
                }
            }
            nk_row(ctx, 20, 1) { nk::label(ctx, "after"); }
            after = true;
        });
        CHECK(built == 0);
        CHECK(after);
    }

    TEST_CASE("list view rows can hold several columns") {
        frames f;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 200, 1) {
                for (std::size_t i : nk::list_view(ctx, "table", 100, {.row_height = 20, .columns = 3})) {
                    nk::label(ctx, "a", i);
                    nk::label(ctx, "b", i);
                    nk::label(ctx, "c", i);
                }
            }
        });
        float ax = -1, bx = -1, ay = -1, by = -1, a1y = -1;
        for (const auto& t : f.texts) {
            if (t.text == "a0") { ax = t.x; ay = t.y; }
            if (t.text == "b0") { bx = t.x; by = t.y; }
            if (t.text == "a1") { a1y = t.y; }
        }
        CHECK(bx > ax);
        CHECK(by == doctest::Approx(ay));
        CHECK(a1y > ay);
    }
}
