/**
 * @file test_ui_scrollbar.cc
 * @brief Unit tests for the toolkit's scroll bars: the layout under two looks' metrics, the arrows, the track, the
 * thumb (live and on release), and the widget's painter; a disabled widget lets a held press go
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using nkx::ui::scroll_axis;
using nkx::ui::scroll_part;
using nkx::ui::scrollbar_metrics;
using nkx::ui::scrollbar_state;

namespace {
    // Windows 3.1's: a 17-pixel bar, a square thumb overlapping the arrows' edges
    constexpr scrollbar_metrics win311{.thickness = 17, .thumb_length = 17, .min_thumb = 17, .overlap = 1};
    // Windows 95's: 16 pixels, a proportional thumb of 8 at least
    constexpr scrollbar_metrics win95{.thickness = 16, .thumb_length = 0, .min_thumb = 8, .overlap = 0};

    const struct nk_rect bar = nk_rect(100, 0, 17, 200); // vertical, 200 long

    /// One frame of the mouse at `y` along `bar`
    bool frame(scrollbar_state& s, const scrollbar_metrics& m, float y, bool pressed, bool down,
               const nkx::ui::scrollbar_options& o = {}) {
        return s.update(bar, m, nk_vec2(bar.x + 5, bar.y + y), pressed, down, o);
    }
}

TEST_SUITE("ui::scrollbar") {
    TEST_CASE("Windows 3.1's layout: a square thumb from the back arrow's edge to the forward one's") {
        scrollbar_state s;
        s.set_range(0, 100, 10, 1);
        auto v = s.view(bar, win311);
        CHECK(v.back.h == doctest::Approx(17));
        CHECK(v.forward.y == doctest::Approx(200 - 17));
        CHECK(v.thumb.y == doctest::Approx(16));       // over the back arrow's last pixel
        CHECK(v.thumb.h == doctest::Approx(17));
        s.set_position(100);
        v = s.view(bar, win311);
        CHECK(v.thumb.y + v.thumb.h == doctest::Approx(200 - 16)); // over the forward arrow's first pixel
        s.set_position(50);
        CHECK(s.view(bar, win311).thumb.y == doctest::Approx(16 + 50 * (200 - 49) / 100));
    }

    TEST_CASE("Windows 95's layout: a proportional thumb; a short bar halves its arrows and has none") {
        scrollbar_state s;
        s.set_range(0, 300, 100, 10);
        auto v = s.view(bar, win95);
        CHECK(v.thumb.y == doctest::Approx(16));
        CHECK(v.thumb.h == doctest::Approx(168 * 100 / 400)); // the track times the page's share
        s.set_range(0, 100000, 10, 1);
        CHECK(s.view(bar, win95).thumb.h == doctest::Approx(8)); // the shortest
        const struct nk_rect short_bar = nk_rect(0, 0, 16, 20);
        v = s.view(short_bar, win95);
        CHECK(v.back.h == doctest::Approx(10));
        CHECK(v.forward.y == doctest::Approx(10));
        CHECK(v.thumb.h == doctest::Approx(0));
        // Nothing to scroll: no thumb, and presses do nothing
        scrollbar_state idle;
        CHECK_FALSE(idle.enabled());
        CHECK(idle.view(bar, win95).thumb.h == doctest::Approx(0));
        CHECK_FALSE(idle.update(bar, win95, nk_vec2(105, 5), true, true));
        CHECK_FALSE(idle.captured());
    }

    TEST_CASE("arrows scroll a line and repeat while held over them; the track pages") {
        scrollbar_state s;
        s.set_range(0, 100, 10, 2);
        CHECK(frame(s, win95, 200 - 5, true, true)); // the forward arrow
        CHECK(s.position() == 2);
        CHECK(s.view(bar, win95).pressed == scroll_part::forward);
        for (int i = 0; i < 11; ++i) {
            frame(s, win95, 200 - 5, false, true);
        }
        CHECK(s.position() == 2);                    // 12 frames before the first repeat
        frame(s, win95, 200 - 5, false, true);
        CHECK(s.position() == 4);
        for (int i = 0; i < 3; ++i) {
            frame(s, win95, 200 - 5, false, true);
        }
        CHECK(s.position() == 6);                    // then every 3
        // Moved off the arrow: no repeat, not drawn pressed; back on it, again
        for (int i = 0; i < 6; ++i) {
            frame(s, win95, 100, false, true);
        }
        CHECK(s.position() == 6);
        CHECK(s.view(bar, win95).pressed == scroll_part::none);
        frame(s, win95, 200 - 5, false, false);      // released
        CHECK_FALSE(s.captured());
        // The track below the thumb pages forward
        CHECK(frame(s, win95, 190 - 16, true, true));
        CHECK(s.position() == 16);
        frame(s, win95, 190 - 16, false, false);
        // The back arrow, at the top
        frame(s, win95, 3, true, true);
        CHECK(s.position() == 14);
    }

    TEST_CASE("the thumb drags: live, or the position on its release") {
        scrollbar_state s;
        s.set_range(0, 100, 10, 1);
        const float top = s.view(bar, win311).thumb.y;
        frame(s, win311, top + 5, true, true);              // pressed on the thumb
        CHECK(s.position() == 0);
        CHECK(frame(s, win311, top + 5 + 151 / 2.0f, false, true)); // dragged halfway, live
        CHECK(s.position() == 50);
        CHECK(s.view(bar, win311).dragging);
        frame(s, win311, top + 5 + 151 / 2.0f, false, false);
        CHECK(s.position() == 50);

        scrollbar_state r;
        r.set_range(0, 100, 10, 1);
        const nkx::ui::scrollbar_options on_release{.live_thumb = false};
        frame(r, win311, top + 5, true, true, on_release);
        CHECK_FALSE(frame(r, win311, top + 5 + 151, false, true, on_release)); // dragged to the end
        CHECK(r.position() == 0);                                              // not yet
        CHECK(r.view(bar, win311).thumb.y == doctest::Approx(top + 151));      // the thumb is drawn there
        CHECK(frame(r, win311, top + 5 + 151, false, false, on_release));      // released
        CHECK(r.position() == 100);
    }

    TEST_CASE("the widget: the context's painter draws it; a press in the window scrolls it") {
        class recorder final : public nkx::ui::scrollbar_painter {
            public:
                mutable std::vector<nkx::ui::scrollbar_view> views;
                [[nodiscard]] scrollbar_metrics metrics(const nkx::ui::resolved_theme&) const override { return win95; }
                void paint(const nkx::canvas&, const nkx::ui::scrollbar_view& v,
                           const nkx::ui::resolved_theme&) const override {
                    views.push_back(v);
                }
        };
        menu_frames f;
        recorder painter;
        f.ui->set_scrollbar_painter(&painter);
        scrollbar_state s;
        s.set_range(0, 50, 10, 5);
        int changes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                if (nkx::ui::scrollbar(ui, s, nk_rect(200, 20, 16, 200))) {
                    ++changes;
                }
            }
        };
        f.run(move(205, 210), body);
        REQUIRE(painter.views.size() == 1);
        CHECK(painter.views.back().thumb.h > 0);
        f.run(press(205, 214), body);   // the forward arrow
        CHECK(s.position() == 5);
        CHECK(changes == 1);
        f.run(release(205, 214), body);
        CHECK(nkx::ui::current_scrollbar_metrics(*f.ui).thickness == doctest::Approx(16));
        f.ui->set_scrollbar_painter(nullptr);
    }

    TEST_CASE("the widget disabled while its thumb is dragged: the thumb stops where it was") {
        menu_frames f;
        scrollbar_state s;
        s.set_range(0, 100, 10, 1);
        bool off = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                const nkx::disabled scope(ui, off);
                nkx::ui::scrollbar(ui, s, nk_rect(200, 20, 16, 200));
            }
        };
        f.run(move(0, 0), body);
        const float top = s.view(nk_rect(200, 20, 16, 200), nkx::ui::current_scrollbar_metrics(*f.ui)).thumb.y;
        f.run(press(205, top + 3), body);
        f.run(move(205, top + 60), body);
        REQUIRE(s.captured());
        const int reached = s.position();
        REQUIRE(reached > 0);
        off = true;
        f.run(move(205, top + 120), body);
        CHECK_FALSE(s.captured());
        CHECK(s.position() == reached);
        off = false;
        f.run(move(205, top + 150), body); // enabled again, the button still down: ignored
        f.run(release(205, top + 150), body);
        CHECK(s.position() == reached);
    }

    TEST_CASE("update(ui, bounds, metrics): the caller's metrics; a press in the window scrolls; a modal lets a held "
              "thumb go (§22.3)") {
        menu_frames f;
        scrollbar_state s;
        s.set_range(0, 100, 10, 5);
        bool open = false;
        const struct nk_rect r = nk_rect(200, 20, 17, 200);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                s.update(ui, r, win311);
            }
            nkx_ui_modal(ui, "M", open, {.size = {80, 40}, .position = nk_vec2(0, 250)}) {}
        };
        f.run(move(0, 0), body);
        f.run(press(205, r.y + r.h - 8), body); // win311's forward arrow: 17 long
        CHECK(s.position() == 5);
        f.run(release(205, r.y + r.h - 8), body);
        const float top = s.view(r, win311).thumb.y;
        f.run(press(205, top + 3), body);
        f.run(move(205, top + 40), body);
        REQUIRE(s.captured());
        open = true;
        f.run(move(205, top + 60), body);
        f.run(move(205, top + 80), body);
        CHECK_FALSE(s.captured());
    }

    TEST_CASE("update(ui): a thumb dragged with live_thumb off, a modal over the mouse: the drag is cancelled, the "
              "position kept (§22.3)") {
        menu_frames f;
        scrollbar_state s;
        s.set_range(0, 100, 10, 5);
        bool open = false;
        const struct nk_rect r = nk_rect(200, 20, 17, 200);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "w", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                s.update(ui, r, win311, {.live_thumb = false});
            }
            nkx_ui_modal(ui, "M", open, {.size = {150, 250}, .position = nk_vec2(120, 0)}) {} // over the bar
        };
        f.run(move(0, 0), body);
        const float top = s.view(r, win311).thumb.y;
        f.run(press(205, top + 3), body);
        f.run(move(205, top + 80), body);
        REQUIRE(s.captured());
        REQUIRE(s.position() == 0); // not live: on its release
        open = true;
        f.run(move(205, top + 90), body);
        f.run(move(205, top + 90), body);
        f.run(release(205, top + 90), body);
        CHECK_FALSE(s.captured());
        CHECK(s.position() == 0); // cancelled, not committed
    }
}

TEST_SUITE("ui::scrollbar") {
    TEST_CASE("scroll_into_view scrolls by the least: up to the row, or down until it shows (§30.7)") {
        nkx::ui::scrollbar_state s(nkx::ui::scroll_axis::vertical);
        s.set_range(0, 90, 10, 1); // 100 rows, 10 shown
        s.scroll_into_view(5);
        CHECK(s.position() == 0); // shown already
        s.scroll_into_view(15);
        CHECK(s.position() == 6); // the last row shown
        s.scroll_into_view(3);
        CHECK(s.position() == 3); // the first row shown
        s.scroll_into_view(20, 4);
        CHECK(s.position() == 14); // all four
        s.scroll_into_view(99);
        CHECK(s.position() == 90);
    }
}
