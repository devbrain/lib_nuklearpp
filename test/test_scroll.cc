/**
 * @file test_scroll.cc
 * @brief Unit tests for scrolling groups (by name) and popups from code
 */

#include <doctest/doctest.h>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/window.hh>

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

    void rows(nkx::context_ref ctx) {
        nkx_grid(ctx, 20, 1) {
            for (int i = 0; i < 40; ++i) {
                nkx::label(ctx, "row ", i);
            }
        }
    }
}

TEST_SUITE("nuklearpp_scroll") {

    TEST_CASE("group_scroll / set_group_scroll scroll a group opened by name") {
        frames f;
        nkx::point seen{};
        bool request = false;
        const auto body = [&](nkx::context_ref ctx) {
            if (request) {
                nkx::set_group_scroll(ctx, "log", {0, 15}); // before the group: used when it is drawn
                request = false;
            }
            nkx_row(ctx, 200, 1) {
                nkx_group(ctx, "log") { rows(ctx); }
            }
            seen = nkx::group_scroll(ctx, "log"); // after the group
        };
        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(0));
        const float top = first_row_y(f);
        REQUIRE(top > 0);

        request = true;
        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(15));
        CHECK(first_row_y(f) == doctest::Approx(top - 15)); // the content moved up

        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(15)); // kept by Nuklear between frames
    }

    TEST_CASE("a popup scrolls from its scope") {
        frames f;
        bool open = true;
        nkx::point seen{};
        int frame = 0;
        const auto body = [&](nkx::context_ref ctx) {
            if (auto p = nkx::popup(ctx, open, "list", {10, 10, 200, 150})) {
                rows(ctx);
                if (frame == 1) {
                    p.set_scroll({0, 60});
                }
                seen = p.scroll();
            }
            ++frame;
        };
        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(0));
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(60));
    }

    TEST_CASE("a popup scrolls from inside an nkx_popup block") {
        frames f;
        bool open = true;
        nkx::point seen{};
        int frame = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_popup(ctx, open, "list", {10, 10, 200, 150}) {
                rows(ctx);
                if (frame == 1) {
                    nkx::current_window(ctx).set_scroll({0, 80}); // inside a popup, the popup's
                }
                seen = nkx::current_window(ctx).scroll();
            }
            ++frame;
        };
        f.run(no_input, body);
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(seen.y == doctest::Approx(80));
    }

    TEST_CASE("list_view builds only the visible rows, of any number") {
        frames f;
        std::size_t built = 0;
        std::size_t first = 99;
        const auto body = [&](nkx::context_ref ctx) {
            built = 0;
            nkx_row(ctx, 200, 1) {
                for (std::size_t i : nkx::list_view(ctx, {.row_height = 20}, "big", 100000)) {
                    if (built == 0) {
                        first = i;
                    }
                    nkx::label(ctx, "row ", i);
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
        const nkx::list_view_options options{.row_height = 20};
        bool jump = false;
        std::size_t first = 0, count = 0, total = 0;
        const auto body = [&](nkx::context_ref ctx) {
            if (jump) {
                nkx::scroll_list_view_to(ctx, "big", 5000, options.row_height);
                jump = false;
            }
            nkx_row(ctx, 200, 1) {
                nkx::list_view view(ctx, options, "big", 100000);
                for (std::size_t i : view) {
                    nkx::label(ctx, "row ", i);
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

    TEST_CASE("scroll_list_view_to counts rows as the view lays them out, a row under a pixel tall being one pixel") {
        frames f;
        const nkx::list_view_options options{.row_height = 0.4f};
        bool jump = false;
        std::size_t first = 0;
        const auto body = [&](nkx::context_ref ctx) {
            if (jump) {
                nkx::scroll_list_view_to(ctx, "tiny", 50, options.row_height);
                jump = false;
            }
            nkx_row(ctx, 200, 1) {
                nkx::list_view view(ctx, options, "tiny", 1000);
                for (std::size_t i : view) {
                    (void)i;
                    nkx::spacing(ctx);
                }
                first = view.first();
            }
        };
        f.run(no_input, body);
        jump = true;
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(first == 50);
    }

    TEST_CASE("group_scroll of a group with no scroll state reads zero without adding state to the window") {
        frames f;
        std::size_t before = 0, after = 0;
        nkx::point offset{1, 1};
        const auto count = [](const nk_window* w) {
            std::size_t n = 0;
            for (const nk_table* t = w->tables; t != nullptr; t = t->next) {
                n += t->size;
            }
            return n;
        };
        f.run(no_input, [&](nkx::context_ref ctx) {
            before = count(ctx.native()->current);
            offset = nkx::group_scroll(ctx, "never built");
            after = count(ctx.native()->current);
        });
        CHECK(offset.x == 0);
        CHECK(offset.y == 0);
        CHECK(after == before);
    }

    TEST_CASE("a list that shrinks while scrolled past its end yields nothing, and recovers") {
        frames f;
        const nkx::list_view_options options{.row_height = 20};
        std::size_t rows = 1000;
        std::size_t built = 0;
        bool to_top = false;
        const auto body = [&](nkx::context_ref ctx) {
            if (to_top) {
                nkx::scroll_list_view_to(ctx, "list", 0, options.row_height);
            }
            nkx_row(ctx, 200, 1) {
                built = 0;
                for (std::size_t i : nkx::list_view(ctx, options, "list", rows)) {
                    nkx::label(ctx, "row ", i);
                    ++built;
                }
            }
        };
        f.run(no_input, [&](nkx::context_ref ctx) { nkx::scroll_list_view_to(ctx, "list", 900, options.row_height); body(ctx); });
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
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 2000, 1) { nkx::label(ctx, "tall"); } // pushes the list below the 600 px window
            nkx_row(ctx, 200, 1) {
                for (std::size_t i : nkx::list_view(ctx, {.row_height = 20}, "hidden", 50)) {
                    (void)i;
                    ++built;
                }
            }
            nkx_row(ctx, 20, 1) { nkx::label(ctx, "after"); }
            after = true;
        });
        CHECK(built == 0);
        CHECK(after);
    }

    TEST_CASE("list view rows can hold several columns") {
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 200, 1) {
                for (std::size_t i : nkx::list_view(ctx, {.row_height = 20, .columns = 3}, "table", 100)) {
                    nkx::label(ctx, "a", i);
                    nkx::label(ctx, "b", i);
                    nkx::label(ctx, "c", i);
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

    TEST_CASE("groups are named or keyed: two keys are two scroll states; group_scroll takes the key (§32.2)") {
        frames f;
        nkx::point first{}, second{};
        auto body = [&](nkx::context_ref ctx) {
            for (int key : {1, 2}) {
                nkx_row(ctx, 100, 1) {
                    nkx_group(ctx, key) {
                        for (int i = 0; i < 30; ++i) {
                            nkx_row(ctx, 20, 1) { nkx::label(ctx, "row"); }
                        }
                    }
                }
            }
            first = nkx::group_scroll(ctx, 1);
            second = nkx::group_scroll(ctx, 2);
        };
        f.run(no_input, body);
        f.run([](nk_context*) {}, [&](nkx::context_ref ctx) {
            nkx::set_group_scroll(ctx, 2, {0, 40});
            body(ctx);
        });
        f.run(no_input, body);
        CHECK(first.y == 0);
        CHECK(second.y == 40);
    }

    TEST_CASE("a named group shows its name as its title; a keyed one opens without a title (§32.2)") {
        frames f;
        bool keyed = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 2) {
                nkx_group(ctx, "Card", nkx::group_flags::border | nkx::group_flags::title) {}
                nkx_group(ctx, 7, nkx::group_flags::border) { keyed = true; }
            }
        });
        CHECK(f.drew("Card"));
        CHECK(keyed);
        for (const auto& t : f.texts) {
            CHECK(t.text.find("##") == std::string::npos);
        }
    }
}
