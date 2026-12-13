/**
 * @file test_ui_mdi.cc
 * @brief Unit tests for MDI areas: children as framed panels, their order and timing, input isolation and capture
 * (docs/design/toolkit.md §27)
 */

#include <doctest/doctest.h>
#include <nuklearpp/input.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/tree.hh>
#include <nuklearpp/value.hh>

#include <algorithm>
#include <functional>
#include <map>
#include <span>
#include <cstddef>
#include <string>
#include <type_traits>
#include <vector>

#include "nuklearpp/ui/internals.hh"
#include "ui_frames.hh"

using namespace ui_test;
using nkx::id;

namespace {
    constexpr float away = -1.0e5f; // below this, the mouse is hidden

    /// A framed window "P" with an MDI area; children named by strings, each with one button filling its client
    struct mdi_app {
        nkx::ui::window_state parent;
        nkx::ui::mdi_state mdi;
        std::vector<std::string> extra;  ///< children to build that the order doesn't have yet
        std::vector<std::string> skip;   ///< children not to build
        nkx::ui::window_options options;
        nkx::ui::window_options parent_options{.padding = nkx::size(0, 0)};
        std::function<void(nkx::ui::context&)> inside; ///< run in the area, before the children
        float area_height{0};
        // This frame's
        struct nk_vec2 origin{};
        std::vector<std::string> built;
        std::map<std::string, struct nk_vec2> seen;   ///< the mouse each child's body saw
        std::map<std::string, bool> clicked;
        std::map<std::string, nk_hash> logical;       ///< the logical window in each child's body
        nk_hash logical_after{1};

        mdi_app() { parent.bounds = nk_rect(0, 0, 600, 420); }

        [[nodiscard]] static std::string name_of(id c) {
            for (const char* n : {"A", "B", "C", "D"}) {
                if (id(n) == c) {
                    return n;
                }
            }
            return "?";
        }

        void child(nkx::ui::context& ui, const std::string& n) {
            nkx_ui_child(ui, id(n), options) {
                seen[n] = ui.native()->input.mouse.pos;
                logical[n] = nkx::ui::internal::building(ui).child_window;
                nkx_row(ui, 400, 1) {
                    clicked[n] = nk_button_label(ui.native(), n.c_str()) != 0;
                }
            }
        }

        void operator()(nkx::ui::context& ui) {
            built.clear();
            seen.clear();
            clicked.clear();
            logical.clear();
            nkx_ui_window(ui, "P", parent, parent_options) {
                nkx_ui_mdi(ui, "area", mdi, {.height = area_height}) {
                    const struct nk_rect o = nk_layout_space_rect_to_screen(ui.native(), nk_rect(0, 0, 0, 0));
                    origin = nk_vec2(o.x, o.y);
                    if (inside) {
                        inside(ui);
                    }
                    const std::span<const id> order = mdi.order(); // (it stays as it is while the area is built)
                    for (const id c : order) {
                        const std::string n = name_of(c);
                        if (std::ranges::find(skip, n) == skip.end()) {
                            built.push_back(n);
                            child(ui, n);
                        }
                    }
                    for (const std::string& n : extra) {
                        if (std::ranges::find(order, id(n)) == order.end()) {
                            built.push_back(n);
                            child(ui, n);
                        }
                    }
                }
                logical_after = nkx::ui::internal::building(ui).child_window;
            }
        }

        /// A child's frame on the screen, as the default painter lays it out
        [[nodiscard]] nkx::ui::frame_layout layout(menu_frames& f, const std::string& n) {
            const nkx::ui::window_state& s = mdi.window(id(n));
            nkx::ui::frame_view v{};
            v.bounds = nk_rect(origin.x + s.bounds.x, origin.y + s.bounds.y, s.bounds.w, s.bounds.h);
            v.kind = nkx::ui::frame_kind::child;
            v.buttons = options.buttons;
            v.sizable = options.sizable;
            v.font = f.ctx.style.font;
            return nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
        }

        [[nodiscard]] std::vector<std::string> order() const {
            std::vector<std::string> out;
            for (const id c : mdi.order()) {
                out.push_back(name_of(c));
            }
            return out;
        }
    };

    bool contains(const struct nk_rect& r, struct nk_vec2 p) {
        return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h;
    }

    struct nk_vec2 center(const struct nk_rect& r) {
        return nk_vec2(r.x + r.w / 2, r.y + r.h / 2);
    }

    /// A and B open, B overlapping A's right part; A below
    void two_children(menu_frames& f, mdi_app& app) {
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(110, 60, 200, 150)});
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a child's name is a string: nullptr is none") {
        static_assert(std::is_constructible_v<nkx::ui::child_window, nkx::ui::context&, const char*>);
        static_assert(std::is_constructible_v<nkx::ui::child_window, nkx::ui::context&, std::string>);
        static_assert(!std::is_constructible_v<nkx::ui::child_window, nkx::ui::context&, std::nullptr_t>);
    }

    TEST_CASE("children are framed panels in the area, their bounds relative to it; the client is a panel") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        REQUIRE(app.built == std::vector<std::string>{"A", "B"});
        CHECK(app.origin.y > 0); // under the parent's caption
        const nkx::ui::frame_layout l = app.layout(f, "A");
        const struct nk_vec2 inner = center(nk_rect(l.client.x, l.client.y, 40, 20));
        f.run(at(inner), std::ref(app));
        REQUIRE(app.seen.contains("A"));
        CHECK(app.seen["A"].x == doctest::Approx(inner.x)); // A's body sees the mouse: nothing above it there
        CHECK(app.mdi.active() == id("B"));
        CHECK(app.logical["A"] != 0);
        CHECK(app.logical["A"] != app.logical["B"]); // each child is its own logical window (§27.4)
        CHECK(app.logical_after == 0);               // and the area's window again after it
    }

    TEST_CASE("overlapping children: only the one above sees the mouse where it covers the other (§27.3)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 both = nk_vec2(lb.client.x + 20, lb.client.y + 20); // in A's client and B's
        REQUIRE(contains(app.layout(f, "A").client, both));
        f.run(at(both), std::ref(app));
        CHECK(app.seen["A"].x < away); // hovering: B covers A there
        CHECK(app.seen["B"].x == doctest::Approx(both.x));
        f.run(press_at(both), std::ref(app));
        CHECK(app.seen["A"].x < away); // hidden from A: B covers it
        CHECK(app.seen["B"].x == doctest::Approx(both.x));
        f.run(release_at(both), std::ref(app));
        CHECK(app.clicked["B"]);
        CHECK_FALSE(app.clicked["A"]); // a raw Nuklear button of the child below takes no click
    }

    TEST_CASE("a press activates its child and raises it when the area ends: the order holds during the frame (§27.2)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const struct nk_vec2 own = nk_vec2(app.layout(f, "A").client.x + 10, app.layout(f, "A").client.y + 10);
        f.run(at(own), std::ref(app));
        f.run(press_at(own), std::ref(app));
        CHECK(app.built == std::vector<std::string>{"A", "B"}); // built in the order as it was
        CHECK(app.order() == std::vector<std::string>{"B", "A"});
        CHECK(app.mdi.active() == id("A"));
        f.run(release_at(own), std::ref(app));
        CHECK(app.built == std::vector<std::string>{"B", "A"}); // A on top from the next frame
        CHECK(app.clicked["A"]);
    }

    TEST_CASE("order() stays as it is while the area is built: built from it directly, every command and a press "
              "apply when the area ends (§31.2)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        app.mdi.insert(id("C"), {.bounds = nk_rect(200, 100, 200, 150)});
        f.run(move(590, 410), std::ref(app));
        REQUIRE(app.order() == std::vector<std::string>{"A", "B", "C"});
        const struct nk_vec2 own = nk_vec2(app.layout(f, "A").client.x + 10, app.layout(f, "A").client.y + 10);
        std::vector<std::vector<std::string>> seen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent, app.parent_options) {
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const id c : app.mdi.order()) { // (no copy)
                        seen.push_back(app.order());
                        nkx_ui_child(ui, c, app.options) {
                            app.mdi.activate(id("A"));
                            app.mdi.open(id("D"));
                            app.mdi.next();
                            app.mdi.previous();
                            app.mdi.maximize(id("B"));
                            app.mdi.minimize(id("C"));
                            app.mdi.restore(id("B"));
                            app.mdi.close(id("C"));
                            app.mdi.forget(id("C"));
                            app.mdi.cascade();
                        }
                        seen.push_back(app.order());
                    }
                }
            }
        };
        f.run(press_at(own), body);
        REQUIRE(seen.size() == 6);
        for (const auto& o : seen) {
            CHECK(o == std::vector<std::string>{"A", "B", "C"});
        }
        CHECK(app.order() != std::vector<std::string>{"A", "B", "C"}); // (applied when the area ended)
    }

    TEST_CASE("a press on a child's caption activates it too, and the parent window") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const struct nk_vec2 cap = nk_vec2(app.layout(f, "A").caption.x + 10, app.layout(f, "A").caption.y + 4);
        f.run(at(cap), std::ref(app));
        f.run(press_at(cap), std::ref(app));
        CHECK(app.mdi.active() == id("A"));
        CHECK(nkx::ui::is_window_active(*f.ui, "P"));
        f.run(release_at(cap), std::ref(app));
    }

    TEST_CASE("a child first built is drawn, takes no input that frame, and comes on top, active") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        // (C gets the default bounds, 40, 40, 320 x 240, when first built: the point is in its client and A's)
        const struct nk_vec2 p = nk_vec2(app.origin.x + 60, app.origin.y + 80);
        f.run(at(p), std::ref(app));
        app.extra = {"C"};
        f.run(press_at(p), std::ref(app)); // C's first frame
        CHECK(app.built.back() == "C");
        CHECK(app.seen["C"].x < away);
        CHECK(app.order() == std::vector<std::string>{"B", "A", "C"}); // A pressed (it was the one there), then C
        CHECK(app.mdi.active() == id("C"));
        f.run(release_at(p), std::ref(app));
        CHECK_FALSE(app.clicked["C"]); // its press wasn't C's
    }

    TEST_CASE("a child not built leaves the order; the next one down becomes active") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        app.skip = {"B"};
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"A"});
        CHECK(app.mdi.active() == id("A"));
        REQUIRE(app.mdi.find(id("B")) != nullptr); // its state stays: opened again, it is where it was
        CHECK(app.mdi.find(id("B"))->bounds.x == doctest::Approx(110));
    }

    TEST_CASE("commands in the area apply when it ends; outside it, at once") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        app.inside = [&](nkx::ui::context&) {
            app.mdi.activate(id("A"));
            CHECK(app.order() == std::vector<std::string>{"A", "B"}); // not yet
        };
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B", "A"});
        app.inside = nullptr;
        app.mdi.close(id("A"));
        CHECK(app.order() == std::vector<std::string>{"B"});
        CHECK(app.mdi.active() == id("B"));
    }

    TEST_CASE("a press held in a child keeps the mouse for it: the others see none until the release (§27.3)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const nkx::ui::frame_layout la = app.layout(f, "A");
        const struct nk_vec2 own = nk_vec2(la.client.x + 10, la.client.y + 10);       // A's, uncovered
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 b_only = nk_vec2(lb.client.x + lb.client.w - 10, lb.client.y + 10); // only B there
        f.run(at(own), std::ref(app));
        f.run(press_at(own), std::ref(app));
        f.run(at(b_only), std::ref(app)); // held, over B (A is on top now, but doesn't cover it there)
        CHECK(app.seen["A"].x == doctest::Approx(b_only.x));
        CHECK(app.seen["B"].x < away);
        f.run(release_at(b_only), std::ref(app));
        CHECK(app.seen["B"].x < away); // the release frame is the capture's too
        CHECK_FALSE(app.clicked["B"]);
        f.run(at(b_only), std::ref(app));
        CHECK(app.seen["B"].x == doctest::Approx(b_only.x)); // released
    }

    TEST_CASE("a caption drag moves a child in the area's coordinates; its caption stays in the area") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const struct nk_vec2 grab = center(app.layout(f, "B").title);
        f.run(at(grab), std::ref(app));
        f.run(press_at(grab), std::ref(app));
        f.run(at(nk_vec2(grab.x + 30, grab.y + 20)), std::ref(app));
        f.run(release_at(nk_vec2(grab.x + 30, grab.y + 20)), std::ref(app));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(140));
        CHECK(app.mdi.window(id("B")).bounds.y == doctest::Approx(80));

        const struct nk_vec2 again = center(app.layout(f, "B").title);
        f.run(at(again), std::ref(app));
        f.run(press_at(again), std::ref(app));
        f.run(at(nk_vec2(again.x - 900, again.y - 500)), std::ref(app)); // beyond the area, and the window
        f.run(release_at(nk_vec2(again.x - 900, again.y - 500)), std::ref(app));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(24 - 200)); // keep_visible, in the area
        CHECK(app.mdi.window(id("B")).bounds.y == doctest::Approx(0));
    }

    TEST_CASE("an outline move moves a child on release, in the area's coordinates") {
        menu_frames f;
        mdi_app app;
        app.options.move = nkx::ui::move_mode::outline;
        two_children(f, app);
        const struct nk_vec2 grab = center(app.layout(f, "B").title);
        f.run(at(grab), std::ref(app));
        f.run(press_at(grab), std::ref(app));
        f.run(at(nk_vec2(grab.x + 30, grab.y + 20)), std::ref(app));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(110)); // not yet
        f.run(release_at(nk_vec2(grab.x + 30, grab.y + 20)), std::ref(app));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(140));
    }

    TEST_CASE("an outline beyond the area is clipped to it (§27.9)") {
        menu_frames f;
        mdi_app app;
        app.options.move = nkx::ui::move_mode::outline;
        two_children(f, app);
        const struct nk_vec2 grab = center(app.layout(f, "B").title);
        f.run(at(grab), std::ref(app));
        f.run(press_at(grab), std::ref(app));
        struct recorder final : nkx::ui::window_painter {
            nk_context* ctx{nullptr};
            mutable std::vector<struct nk_rect> clips;
            void outline(const nkx::canvas& c, nkx::rect bounds, const nkx::ui::resolved_theme& t) const override {
                clips.push_back(ctx->current->buffer.clip);
                nkx::ui::default_window_painter().outline(c, bounds, t);
            }
        } painter;
        painter.ctx = &f.ctx;
        f.ui->set_window_painter(&painter);
        f.run(at(nk_vec2(grab.x - 400, grab.y)), std::ref(app)); // the outline's left part off the area
        REQUIRE_FALSE(painter.clips.empty());
        CHECK(painter.clips.back().x >= app.origin.x);
        f.run(release_at(nk_vec2(grab.x - 400, grab.y)), std::ref(app));
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("the area clips its children: a part below a shorter area takes no click") {
        menu_frames f;
        mdi_app app;
        app.area_height = 200;
        two_children(f, app); // B (built second) runs to 210, below the area
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 below = nk_vec2(lb.client.x + lb.client.w - 10, app.origin.y + 205);
        REQUIRE(contains(lb.client, below));
        f.run(at(below), std::ref(app));
        f.run(press_at(below), std::ref(app));
        f.run(release_at(below), std::ref(app));
        CHECK_FALSE(app.clicked["B"]);
    }

    TEST_CASE("a child snaps to its siblings' edges, not to top-level windows") {
        menu_frames f;
        mdi_app app;
        app.options.snap = 8;
        two_children(f, app);
        // B's left edge to 5 pixels right of A's right edge (210): it snaps to touch it
        const struct nk_vec2 grab = center(app.layout(f, "B").title);
        const float dx = 215 - 110;
        f.run(at(grab), std::ref(app));
        f.run(press_at(grab), std::ref(app));
        f.run(at(nk_vec2(grab.x + dx, grab.y)), std::ref(app));
        f.run(release_at(nk_vec2(grab.x + dx, grab.y)), std::ref(app));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(210));
    }

    TEST_CASE("a child doesn't snap to a top-level window's edges") {
        menu_frames f;
        mdi_app app;
        app.options.snap = 8;
        nkx::ui::window_state q;
        q.bounds = nk_rect(500, 300, 90, 90);
        const auto body = [&](nkx::ui::context& ui) {
            app(ui);
            nkx_ui_window(ui, "Q", q) {}
        };
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.open(id("A"));
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        // A's right edge to 4 pixels left of Q's left edge (on the screen)
        const nkx::ui::frame_layout l = app.layout(f, "A");
        const float right = app.origin.x + 10 + 200;
        const float dx = 500 - 4 - right;
        const struct nk_vec2 grab = center(l.title);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + dx, grab.y)), body);
        f.run(release_at(nk_vec2(grab.x + dx, grab.y)), body);
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(10 + dx));
    }

    TEST_CASE("only the active child's frame is drawn active") {
        menu_frames f;
        mdi_app app;
        struct recorder final : nkx::ui::window_painter {
            mutable std::vector<nkx::ui::frame_view> views;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                views.push_back(v);
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
        } painter;
        f.ui->set_window_painter(&painter);
        app.options.title = "child";
        two_children(f, app);
        painter.views.clear();
        f.run(move(590, 410), std::ref(app));
        std::vector<bool> active;
        for (const nkx::ui::frame_view& v : painter.views) {
            if (v.kind == nkx::ui::frame_kind::child) {
                active.push_back(v.active);
                CHECK(v.title == "child");
            }
        }
        CHECK(active == std::vector<bool>{false, true}); // A, then B (active)
        const struct nk_vec2 own = nk_vec2(app.layout(f, "A").client.x + 10, app.layout(f, "A").client.y + 10);
        f.run(at(own), std::ref(app));
        painter.views.clear();
        f.run(press_at(own), std::ref(app));
        active.clear();
        for (const nkx::ui::frame_view& v : painter.views) {
            if (v.kind == nkx::ui::frame_kind::child) {
                active.push_back(v.active);
            }
        }
        CHECK(active == std::vector<bool>{true, false}); // the press shows A active at once
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("a modal during a child's drag cancels it: a live move goes back (§27.9)") {
        menu_frames f;
        mdi_app app;
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            app(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.open(id("A"));
        f.run(move(590, 410), body);
        const struct nk_vec2 grab = center(app.layout(f, "A").title);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 30, grab.y + 20)), body);
        REQUIRE(app.mdi.window(id("A")).bounds.x == doctest::Approx(40)); // moving
        open = true;
        f.run(at(nk_vec2(grab.x + 40, grab.y + 20)), body);
        f.run(at(nk_vec2(grab.x + 50, grab.y + 20)), body);
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(10)); // back where it started
        open = false;
        f.run(release_at(nk_vec2(grab.x + 50, grab.y + 20)), body);
        f.run(move(590, 410), body);
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(10)); // and stays ended
    }

    TEST_CASE("a text field in a child: a click focuses it and the parent stays the active window (§27 step 2 review)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 300, 150)});
        mdi.open(id("A"));
        std::string text;
        bool focused = false;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {
                        nkx_row(ui, 28, 1) {
                            field = nk_widget_bounds(ui.native());
                            focused = nkx::ui::edit(ui, "t", text).focused;
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "P"));
        CHECK(focused);
        f.run(at(p), body);
        CHECK(focused); // and it stays
    }

    TEST_CASE("each child keeps its own state: two children's kept values of one name are two") {
        menu_frames f;
        mdi_app app;
        std::map<std::string, int*> kept;
        two_children(f, app);
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const char* n : {"A", "B"}) {
                        nkx_ui_child(ui, id(n)) {
                            kept[n] = &ui.state<int>("counter");
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        CHECK(kept["A"] != kept["B"]);
    }

    TEST_CASE("a child opened over another takes the press in its first frame drawn") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        app.mdi.insert(id("C"), {.bounds = nk_rect(20, 20, 150, 100)});
        app.mdi.open(id("C")); // in the order, never laid out
        const struct nk_vec2 p = nk_vec2(app.origin.x + 60, app.origin.y + 80); // in C's client, and A's
        f.run(at(p), std::ref(app)); // C's first frame drawn: it takes no input, covers nothing yet
        CHECK(app.seen["C"].x < away);
        CHECK(app.seen["A"].x == doctest::Approx(p.x));
        f.run(press_at(p), std::ref(app)); // laid out now: it is above A there
        CHECK(app.seen["A"].x < away);
        CHECK(app.seen["C"].x == doctest::Approx(p.x));
        CHECK(app.order().back() == "C");
        CHECK(app.mdi.active() == id("C"));
        f.run(release_at(p), std::ref(app));
        CHECK_FALSE(app.clicked["A"]);
        CHECK(app.clicked["C"]);
    }

    TEST_CASE("a press held from the window outside the area hides the mouse from every child") {
        menu_frames f;
        mdi_app app;
        app.area_height = 300;
        two_children(f, app);
        const struct nk_vec2 below = nk_vec2(app.origin.x + 100, app.origin.y + 330); // P's, under the area
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 b = nk_vec2(lb.client.x + lb.client.w - 10, lb.client.y + 10);
        f.run(at(below), std::ref(app));
        f.run(press_at(below), std::ref(app));
        f.run(at(b), std::ref(app));
        CHECK(app.seen["B"].x < away);
        f.run(release_at(b), std::ref(app));
        f.run(at(b), std::ref(app));
        CHECK(app.seen["B"].x == doctest::Approx(b.x));
    }

    TEST_CASE("children beyond the area's right edge don't widen the window's content") {
        menu_frames f;
        mdi_app app;
        float before = 0, after = 0;
        app.mdi.insert(id("A"), {.bounds = nk_rect(500, 10, 300, 150)});
        app.mdi.open(id("A"));
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                before = ui.native()->current->layout->max_x;
                nkx_ui_mdi(ui, "area", app.mdi) {
                    nkx_ui_child(ui, id("A")) {}
                }
                after = ui.native()->current->layout->max_x;
            }
        };
        f.run(move(0, 0), body);
        CHECK(after == doctest::Approx(before));
    }

    TEST_CASE("forget drops a child's state; close keeps it") {
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(1, 2, 3, 4)});
        mdi.open(id("A"));
        mdi.close(id("A"));
        CHECK(mdi.find(id("A")) != nullptr);
        mdi.open(id("A"));
        mdi.forget(id("A"));
        CHECK(mdi.find(id("A")) == nullptr);
        CHECK(mdi.order().empty());
        CHECK(mdi.active().empty());
    }

    TEST_CASE("a caption button of a child is pressed on release over it") {
        menu_frames f;
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::close;
        two_children(f, app);
        const struct nk_vec2 close = center(app.layout(f, "B").close);
        f.run(at(close), std::ref(app));
        f.run(press_at(close), std::ref(app));
        f.run(release_at(close), std::ref(app));
        CHECK(app.mdi.window(id("B")).closed);
        CHECK_FALSE(app.mdi.window(id("A")).closed);
    }

    TEST_CASE("a caption button of a child is pressed by a click with no move before it (a touch, a tap)") {
        menu_frames f;
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::close;
        two_children(f, app);
        f.run(move(5, 5), std::ref(app));
        const struct nk_vec2 close = center(app.layout(f, "B").close);
        f.run(press_at(close), std::ref(app)); // (the motion and the press in one frame)
        f.run(release_at(close), std::ref(app));
        CHECK(app.mdi.window(id("B")).closed);
    }
}

namespace {
    /// "P" with an area of children named A, B, C, each with two text fields (and a context menu in its client)
    struct kb_app {
        nkx::ui::window_state parent;
        nkx::ui::mdi_state mdi;
        nkx::ui::mdi_options area_options;
        nkx::ui::window_options options{.system_box = true};
        std::map<std::string, std::string> one, two;
        // This frame's
        std::map<std::string, bool> focused1, focused2, keyboard;
        std::map<std::string, struct nk_rect> field1, client;
        std::vector<std::string> built;
        float bar_indent{0};
        std::string title;
        struct nk_vec2 origin{};
        bool one_disabled{false}; ///< the children's first field disabled
        std::function<void()> in_area; ///< run in the area, before the children (once, then cleared)

        kb_app() {
            parent.bounds = nk_rect(0, 0, 600, 420);
            mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 250, 150)});
            mdi.insert(id("B"), {.bounds = nk_rect(300, 10, 250, 150)});
            mdi.open(id("A"));
            mdi.open(id("B"));
        }

        void operator()(nkx::ui::context& ui) {
            focused1.clear();
            focused2.clear();
            keyboard.clear();
            field1.clear();
            client.clear();
            built.clear();
            bar_indent = nkx::ui::mdi_menubar(mdi, {}).indent;
            title = nkx::ui::mdi_title(mdi, "P");
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_ui_mdi(ui, "area", mdi, area_options) {
                    const struct nk_rect at = nk_layout_space_rect_to_screen(ui.native(), nk_rect(0, 0, 0, 0));
                    origin = nk_vec2(at.x, at.y);
                    if (in_area) {
                        in_area();
                        in_area = nullptr;
                    }
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        const std::string n = mdi_app::name_of(c);
                        built.push_back(n);
                        nkx::ui::window_options o = options;
                        o.title = n;
                        nkx_ui_child(ui, c, o) {
                            keyboard[n] = nkx::ui::has_keyboard(ui);
                            client[n] = nkx::content_region(ui);
                            nkx_row(ui, 28, 1) {
                                field1[n] = nk_widget_bounds(ui.native());
                                focused1[n] = nkx::ui::edit(ui, "one", one[n], {.disabled = one_disabled}).focused;
                            }
                            nkx_row(ui, 28, 1) {
                                focused2[n] = nkx::ui::edit(ui, "two", two[n]).focused;
                            }
                        }
                    }
                }
            }
        }

        [[nodiscard]] std::vector<std::string> order() const {
            std::vector<std::string> out;
            for (const id c : mdi.order()) {
                out.push_back(mdi_app::name_of(c));
            }
            return out;
        }
    };

    void idle(menu_frames& f, kb_app& app, int n = 2) {
        for (int i = 0; i < n; ++i) {
            f.run(move(595, 415), std::ref(app));
        }
    }

    void click(menu_frames& f, kb_app& app, struct nk_vec2 p) {
        f.run(at(p), std::ref(app));
        f.run(press_at(p), std::ref(app));
        f.run(release_at(p), std::ref(app));
        f.run(at(p), std::ref(app));
    }

    void keys(menu_frames& f, kb_app& app, const nkx::ui::keys& k) {
        f.ui->key_event(k);
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("the keyboard goes to the active child; a press on another moves it there (§27.5)") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        CHECK(app.keyboard["B"]);
        CHECK_FALSE(app.keyboard["A"]);
        const struct nk_vec2 a = center(app.field1["A"]);
        f.run(at(a), std::ref(app));
        f.run(press_at(a), std::ref(app));
        CHECK(app.keyboard["A"]); // in the press's frame already (the area raises A when it ends)
        f.run(release_at(a), std::ref(app));
        f.run(at(a), std::ref(app));
        CHECK(app.keyboard["A"]);
        CHECK_FALSE(app.keyboard["B"]);
        CHECK(app.focused1["A"]);
        CHECK(nkx::ui::is_window_active(*f.ui, "P"));
    }

    TEST_CASE("Tab cycles within the active child") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        click(f, app, center(app.field1["A"]));
        REQUIRE(app.focused1["A"]);
        keys(f, app, "Tab");
        CHECK(app.focused2["A"]);
        keys(f, app, "Tab");
        CHECK(app.focused1["A"]); // back to A's first, not on to B's
        CHECK_FALSE(app.focused1["B"]);
    }

    TEST_CASE("Ctrl+F6 goes to the next child, which gets its focus back; Shift+Ctrl+F6 to the previous") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        click(f, app, center(app.field1["A"]));
        keys(f, app, "Tab"); // A's second field
        click(f, app, center(app.field1["B"]));
        REQUIRE(app.focused1["B"]);
        REQUIRE(app.order() == std::vector<std::string>{"A", "B"});
        keys(f, app, "Ctrl+F6");
        CHECK(app.order() == std::vector<std::string>{"B", "A"});
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.focused2["A"]); // where A had it
        CHECK_FALSE(app.focused1["B"]);
        keys(f, app, "Shift+Ctrl+F6");
        CHECK(app.mdi.active() == id("B"));
        CHECK(app.focused1["B"]);
    }

    TEST_CASE("Ctrl+Tab does Ctrl+F6's work only when the area takes it") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        keys(f, app, "Ctrl+Tab");
        CHECK(app.mdi.active() == id("B"));
        app.area_options.ctrl_tab = true;
        keys(f, app, "Ctrl+Tab");
        CHECK(app.mdi.active() == id("A"));
    }

    TEST_CASE("Ctrl+F4 closes the active child; the system menu says so") {
        menu_frames f;
        kb_app app;
        app.options.buttons = nkx::ui::caption_buttons::close;
        idle(f, app);
        f.ui->key_event("Ctrl+F4");
        f.run(move(595, 415), std::ref(app));
        CHECK(app.mdi.window(id("B")).closed);
        CHECK_FALSE(app.mdi.window(id("A")).closed);
    }

    TEST_CASE("Alt+- opens the active child's system menu, with Close Ctrl+F4") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'-');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'-');
        idle(f, app);
        CHECK(f.where("Close").has_value());
        CHECK(f.where("Ctrl+F4").has_value());
    }

    TEST_CASE("a widget of an inactive child taking the focus activates the child") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 10, 250, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        std::string text;
        bool focus_a = false, focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            nkx_row(ui, 28, 1) {
                                if (focus_a && c == id("A")) {
                                    nkx::ui::set_focus(ui, "one");
                                    focus_a = false;
                                }
                                const bool f1 = nkx::ui::edit(ui, "one", text).focused;
                                if (c == id("A")) {
                                    focused = f1;
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        REQUIRE(mdi.active() == id("B"));
        focus_a = true;
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(mdi.active() == id("A"));
        CHECK(focused);
    }

    TEST_CASE("a child's activated event is set when it becomes the active one") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        CHECK_FALSE(app.mdi.window(id("A")).activated);
        click(f, app, center(app.field1["A"]));
        // (set when the area ended in the press frame; cleared when it next begins)
        f.run(at(center(app.field1["B"])), std::ref(app));
        f.run(press_at(center(app.field1["B"])), std::ref(app));
        CHECK(app.mdi.window(id("B")).activated);
        f.run(release_at(center(app.field1["B"])), std::ref(app));
        CHECK_FALSE(app.mdi.window(id("B")).activated);
    }

    TEST_CASE("a maximized child fills the area without a frame; its box and buttons go in the menu bar (§27.6)") {
        menu_frames f;
        kb_app app;
        app.options.buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::maximize;
        app.area_options.height = 300;
        idle(f, app);
        // The bar: a strip of the window the application lays out (here: under the area)
        const float bar_y = app.origin.y + 300;
        app.area_options.menu_bar = nkx::rect(app.origin.x, bar_y, 590, 18);
        app.mdi.window(id("B")).show = nkx::ui::show_state::maximized;
        idle(f, app);
        const struct nk_rect c = app.client["B"];
        CHECK(c.w > 580); // the whole area
        CHECK(c.h == doctest::Approx(300));
        CHECK(app.bar_indent > 0);
        CHECK(app.title == "P - [B]");
        // Its restore button at the bar's right end
        const struct nk_vec2 restore = nk_vec2(app.origin.x + 590 - 18 - 18 + 9, bar_y + 9); // (close, maximize)
        f.run(at(restore), std::ref(app));
        f.run(press_at(restore), std::ref(app));
        f.run(release_at(restore), std::ref(app));
        idle(f, app);
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(app.bar_indent == doctest::Approx(0));
        CHECK(app.title == "P");
    }

    TEST_CASE("maximization moves to the next child on Ctrl+F6, and on closing the maximized one") {
        menu_frames f;
        kb_app app;
        app.mdi.open(id("C"));
        app.mdi.window(id("C")).show = nkx::ui::show_state::maximized;
        idle(f, app);
        keys(f, app, "Ctrl+F6");
        CHECK(app.mdi.active() == id("B"));
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::maximized);
        CHECK(app.mdi.window(id("C")).show == nkx::ui::show_state::normal);
        app.mdi.close(id("B"));
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
    }

    TEST_CASE("next and previous skip hidden children") {
        nkx::ui::mdi_state mdi;
        for (const char* n : {"A", "B", "C"}) {
            mdi.open(id(n));
        }
        mdi.window(id("B")).show = nkx::ui::show_state::hidden;
        mdi.next(); // C to the back; B hidden: A
        CHECK(mdi.active() == id("A"));
        mdi.previous();
        CHECK(mdi.active() == id("C"));
    }

    TEST_CASE("a child minimized again keeps its icon's place while it is free, else takes the first free slot (§31.7)") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.options.buttons = nkx::ui::caption_buttons::minimize;
        idle(f, app);
        const nkx::ui::icon_slot_metrics im = nkx::ui::default_window_painter().icon_slots(f.ui->current_theme());
        const float first = (im.cell.w - im.icon.w) / 2;
        nkx::ui::window_state& a = app.mdi.window(id("A"));
        nkx::ui::window_state& b = app.mdi.window(id("B"));
        a.show = nkx::ui::show_state::minimized;
        idle(f, app);
        REQUIRE(a.icon_at.has_value());
        REQUIRE(a.icon_at->x == doctest::Approx(first));
        app.mdi.restore(id("A"));
        idle(f, app);
        // Restored and minimized again, nothing there since: the same place
        a.show = nkx::ui::show_state::minimized;
        idle(f, app);
        CHECK(a.icon_at->x == doctest::Approx(first));
        app.mdi.restore(id("A"));
        idle(f, app);
        b.show = nkx::ui::show_state::minimized; // B's icon takes the first slot
        idle(f, app);
        REQUIRE(b.icon_at->x == doctest::Approx(first));
        a.show = nkx::ui::show_state::minimized;
        idle(f, app);
        CHECK(a.icon_at->x == doctest::Approx(first + im.cell.w));
        CHECK(b.icon_at->x == doctest::Approx(first));
        // Minimized in a frame (a command in the area, as its button or menu does): the same rule, when the area ends
        app.mdi.restore(id("B"));
        idle(f, app);
        app.mdi.restore(id("A"));
        idle(f, app);
        b.icon_at = a.icon_at; // (B's place is where A's icon was)
        app.mdi.minimize(id("B"));
        idle(f, app);
        REQUIRE(b.icon_at->x == doctest::Approx(first + im.cell.w));
        app.in_area = [&] { app.mdi.minimize(id("A")); };
        idle(f, app);
        REQUIRE(a.show == nkx::ui::show_state::minimized);
        CHECK(a.icon_at->x == doctest::Approx(first)); // (its own was taken: the first free slot)
    }

    TEST_CASE("minimized to an icon: at the first free slot, a click opens its menu, a drag moves it, a double click "
              "restores it") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.options.buttons = nkx::ui::caption_buttons::minimize;
        idle(f, app);
        app.mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        idle(f, app);
        const nkx::ui::window_state& a = app.mdi.window(id("A"));
        REQUIRE(a.icon_at.has_value());
        const nkx::ui::icon_slot_metrics im = nkx::ui::default_window_painter().icon_slots(f.ui->current_theme());
        CHECK(a.icon_at->x == doctest::Approx((im.cell.w - im.icon.w) / 2));
        const nkx::rect box = app.mdi.system_box(id("A"));
        REQUIRE(box.w > 0);
        CHECK(box.y + box.h > 300); // at the area's bottom
        CHECK(app.client.count("A") == 0); // no client area
        const struct nk_vec2 on = nk_vec2(box.x + 4, box.y + 4);
        click(f, app, on);
        CHECK(app.mdi.window(id("A")).icon_clicked == false); // (that frame's event, gone)
        CHECK(f.where("Restore").has_value());
        f.ui->key_event(nkx::ui::key::escape, true);
        f.ui->key_event(nkx::ui::key::escape, false);
        idle(f, app);
        CHECK_FALSE(f.where("Restore").has_value());
        // A drag
        f.run(at(on), std::ref(app));
        f.run(press_at(on), std::ref(app));
        f.run(at(nk_vec2(on.x + 40, on.y - 30)), std::ref(app));
        f.run(release_at(nk_vec2(on.x + 40, on.y - 30)), std::ref(app));
        idle(f, app);
        CHECK(app.mdi.window(id("A")).icon_at->x == doctest::Approx((im.cell.w - im.icon.w) / 2 + 40));
        CHECK_FALSE(f.where("Restore").has_value());
        // A double click
        const nkx::rect box2 = app.mdi.system_box(id("A"));
        const struct nk_vec2 on2 = nk_vec2(box2.x + 4, box2.y + 4);
        f.run(at(on2), std::ref(app));
        f.run(press_at(on2), std::ref(app));
        f.run(release_at(on2), std::ref(app));
        f.run(ui_test::button(NK_BUTTON_DOUBLE, on2.x, on2.y, true), std::ref(app));
        f.run(press_at(on2), std::ref(app));
        f.run(release_at(on2), std::ref(app));
        idle(f, app);
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::normal);
    }

    TEST_CASE("cascade, tile and arrange_icons lay the children out when the area next ends (§27.7)") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.mdi.open(id("C"));
        idle(f, app);
        const nkx::rect a0 = app.client["A"];
        (void)a0;
        app.mdi.cascade();
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(10)); // not yet: it needs the area
        idle(f, app, 1);
        const float step = app.mdi.window(id("B")).bounds.x;
        CHECK(step > 0);
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(0));
        CHECK(app.mdi.window(id("C")).bounds.x == doctest::Approx(2 * step));
        app.mdi.tile();
        idle(f, app, 1);
        // Three: two columns, two rows; the active (C) first
        CHECK(app.mdi.window(id("C")).bounds.x == doctest::Approx(0));
        CHECK(app.mdi.window(id("C")).bounds.y == doctest::Approx(0));
        CHECK(app.mdi.window(id("B")).bounds.x > 0);
        CHECK(app.mdi.window(id("A")).bounds.y > 0);
        app.mdi.tile(nkx::ui::tile_mode::columns);
        idle(f, app, 1);
        CHECK(app.mdi.window(id("A")).bounds.y == doctest::Approx(0));
        CHECK(app.mdi.window(id("A")).bounds.x > app.mdi.window(id("B")).bounds.x);
        // Two icons, B's where the first slot is: arranged in order, A (below) first
        const nkx::ui::icon_slot_metrics im = nkx::ui::default_window_painter().icon_slots(f.ui->current_theme());
        const float first = (im.cell.w - im.icon.w) / 2;
        app.mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        app.mdi.window(id("A")).icon_at = nkx::point(300, 20);
        idle(f, app, 1);
        const float first_y = app.mdi.window(id("A")).icon_at->y; // (unchanged: it had a place)
        (void)first_y;
        app.mdi.window(id("B")).show = nkx::ui::show_state::minimized;
        idle(f, app, 1);
        const nkx::point b_slot = *app.mdi.window(id("B")).icon_at; // the first free slot
        REQUIRE(b_slot.x == doctest::Approx(first));
        app.mdi.arrange_icons();
        idle(f, app, 1);
        CHECK(app.mdi.window(id("A")).icon_at->x == doctest::Approx(first));
        CHECK(app.mdi.window(id("B")).icon_at->x == doctest::Approx(first + im.cell.w));
    }

    TEST_CASE("a context menu declared in a child is reached only where that child is the one at the point") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(110, 60, 200, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                // (A's menu over all of the window: B covers part of it)
                                nkx_ui_context_menu(ui, "m", nkx::rect(0, 0, 600, 420)) {
                                    (void)nkx::ui::menu_item(ui, "A-item");
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 on_b = nk_vec2(160, 120); // in A's client, where B covers it
        f.run(at(on_b), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, on_b.x, on_b.y, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, on_b.x, on_b.y, false), body);
        f.run(at(on_b), body);
        CHECK_FALSE(f.where("A-item").has_value());
        const struct nk_vec2 on_a = nk_vec2(40, 60); // A's own
        f.run(at(on_a), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, on_a.x, on_a.y, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, on_a.x, on_a.y, false), body);
        f.run(at(on_a), body);
        CHECK(f.where("A-item").has_value());
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a raw Nuklear text field: its child's order changing doesn't move it; another child active ends it") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 10, 250, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        char buf[2][32] = {{0}, {0}};
        int len[2] = {0, 0};
        std::map<std::string, nk_flags> state;
        std::map<std::string, struct nk_rect> field;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        const int i = c == id("A") ? 0 : 1;
                        const std::string n = i == 0 ? "A" : "B";
                        nkx_ui_child(ui, c) {
                            nkx_row(ui, 28, 1) {
                                field[n] = nk_widget_bounds(ui.native());
                                state[n] = nk_edit_string(ui.native(), NK_EDIT_FIELD, buf[i], &len[i], 32,
                                                          nk_filter_default);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 a = center(field["A"]);
        f.run(at(a), body);
        f.run(press_at(a), body); // A's field: active, and A comes on top (the order changes)
        f.run(release_at(a), body);
        f.run(move(595, 415), body);
        CHECK((state["A"] & NK_EDIT_ACTIVE) != 0);
        CHECK((state["B"] & NK_EDIT_ACTIVE) == 0);
        f.ui->key_event("Ctrl+F6"); // B active: A's raw field ends
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(mdi.active() == id("B"));
        CHECK((state["A"] & NK_EDIT_ACTIVE) == 0);
    }

    TEST_CASE("a core text field with a child's keys, ended as another child is active: the child back, the control "
              "it had before takes them") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 10, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        std::string a = "a";
        std::string b = "b";
        std::string c = "c";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool a_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id child : order) {
                        nkx_ui_child(ui, child) {
                            if (child == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    ra = nkx::ui::edit(ui, "a", a);
                                    a_focused = nkx::ui::has_focus(ui, "a");
                                }
                                nkx_row(ui, 28, 1) { rb = nkx::edit(ui, b); }
                            } else {
                                nkx_row(ui, 28, 1) { (void) nkx::ui::edit(ui, "c", c); }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        f.run(press(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(release(ra.bounds.x + 10, ra.bounds.y + 5), body);
        f.run(move(595, 415), body);
        REQUIRE(ra.focused);
        f.run(press(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(release(rb.bounds.x + 10, rb.bounds.y + 5), body);
        f.run(move(595, 415), body);
        REQUIRE(rb.focused);
        REQUIRE_FALSE(a_focused);
        f.ui->key_event("Ctrl+F6"); // (B active: A's core field ends)
        for (int i = 0; i < 3; ++i) {
            f.run(move(595, 415), body);
        }
        REQUIRE(mdi.active() == id("B"));
        f.ui->key_event("Ctrl+F6");
        for (int i = 0; i < 3; ++i) {
            f.run(move(595, 415), body);
        }
        REQUIRE(mdi.active() == id("A"));
        f.run([](nk_context* x) { nk_input_char(x, '1'); }, body);
        f.run(move(595, 415), body);
        CHECK(a_focused);
        CHECK(ra.focused);
        CHECK(a == "1"); // (focused anew: its text selected)
        CHECK(b == "b");
    }

    TEST_CASE("a property typed into: another child active ends it, its text committed, and the keys are let go") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        int value = 12;
        struct nk_rect prop{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) { prop = nkx::property(ui, "#n", value, 0, 1000, 1).bounds; }
                            }
                        }
                    }
                }
            }
        };
        const auto typing = [&f] {
            bool any = false;
            for (const struct nk_window* w = f.ctx.begin; w != nullptr; w = w->next) {
                any = any || w->property.active != 0;
            }
            return any;
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = nk_vec2(prop.x + prop.w - 26, prop.y + prop.h / 2); // (its value: typed into)
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        REQUIRE(typing());
        REQUIRE(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
        f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
        mdi.activate(id("B"));
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(typing());
        CHECK_FALSE(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
        CHECK(value == 129); // (its typed text committed, as Nuklear hands a property over)
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a maximized child's controls in the bar leave the bar's titles to the window (§27 step 3 review)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.open(id("A"));
        mdi.window(id("A")).show = nkx::ui::show_state::maximized;
        struct nk_vec2 origin{};
        bool chosen = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                const nkx::rect region = nkx::content_region(ui);
                const nkx::rect bar(region.x, region.y + 300, region.w, 18);
                nkx_ui_mdi(ui, "area", mdi, {.height = 300.0f, .menu_bar = bar, .menu_group = "bar"}) {
                    const struct nk_rect at = nk_layout_space_rect_to_screen(ui.native(), nk_rect(0, 0, 0, 0));
                    origin = nk_vec2(at.x, at.y);
                    nkx_ui_child(ui, id("A"), {.title = "A", .buttons = nkx::ui::caption_buttons::maximize,
                                               .system_box = true}) {}
                }
                nkx_ui_menubar(ui, nkx::ui::mdi_menubar(mdi, {.bounds = bar, .group = "bar"})) {
                    nkx_ui_menu(ui, "&File") {
                        chosen = nkx::ui::menu_item(ui, "E&xit") || chosen;
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const auto file = f.where("File");
        REQUIRE(file.has_value());
        f.run(at(*file), body);
        f.run(press_at(*file), body);
        f.run(release_at(*file), body);
        f.run(at(*file), body);
        CHECK(f.where("Exit").has_value());
    }

    TEST_CASE("an area in a window with a menu bar row puts a maximized child's box there, in the bar's group (§30.1)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120), .show = nkx::ui::show_state::maximized});
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.menu_bar = true}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A"), {.title = "A", .buttons = nkx::ui::caption_buttons::maximize,
                                               .system_box = true}) {}
                }
                nkx_ui_menubar(ui, nkx::ui::mdi_menubar(mdi, {})) {
                    nkx_ui_menu(ui, "&File") {
                        (void)nkx::ui::menu_item(ui, "E&xit");
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const auto file = f.where("File");
        REQUIRE(file.has_value());
        const nkx::rect box = mdi.system_box(id("A"));
        REQUIRE(box.w > 0);
        CHECK(std::abs((box.y + box.h / 2) - file->y) < nkx::ui::menu_bar_height(*f.ui)); // (in the row)
        // Its system menu opens from the box, and the bar's title takes over on hover: one group
        const struct nk_vec2 b = center(box);
        f.run(at(b), body);
        f.run(press_at(b), body);
        f.run(release_at(b), body);
        f.run(at(b), body);
        REQUIRE(f.where("Restore").has_value());
        f.run(at(*file), body);
        f.run(at(*file), body);
        CHECK(f.where("Exit").has_value());
        CHECK_FALSE(f.where("Restore").has_value());
    }

    TEST_CASE("a child without a state takes the next cascade position: opened, or first built (§30.4)") {
        menu_frames f;
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::minimize |
                              nkx::ui::caption_buttons::maximize;
        app.options.system_box = true;
        app.options.sizable = true;
        f.run(move(595, 415), std::ref(app)); // (the area known)
        const nkx::rect area = app.mdi.bounds();
        const float w = std::floor(area.w * 3 / 4), h = std::floor(area.h * 3 / 4);
        app.mdi.open(id("A"));
        f.run(move(595, 415), std::ref(app));
        const nkx::ui::window_state& a = app.mdi.window(id("A"));
        CHECK(a.bounds.x == doctest::Approx(0));
        CHECK(a.bounds.y == doctest::Approx(0));
        CHECK(a.bounds.w == doctest::Approx(w));
        CHECK(a.bounds.h == doctest::Approx(h));
        const float step = app.layout(f, "A").client.y - (app.origin.y + a.bounds.y); // (a frame's top inset)
        REQUIRE(step > 0);
        app.mdi.open(id("B"));
        CHECK(app.mdi.window(id("B")).bounds.x == doctest::Approx(step));
        CHECK(app.mdi.window(id("B")).bounds.y == doctest::Approx(step));
        app.extra = {"C"};
        f.run(move(595, 415), std::ref(app));
        CHECK(app.mdi.window(id("C")).bounds.x == doctest::Approx(2 * step));
        // One with a state keeps it; a minimized one doesn't count
        app.mdi.insert(id("D"), {.bounds = nk_rect(7, 9, 100, 80)});
        CHECK(app.mdi.window(id("D")).bounds.x == doctest::Approx(7));
        app.mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        app.mdi.forget(id("C"));
        app.mdi.open(id("C"));
        CHECK(app.mdi.window(id("C")).bounds.x == doctest::Approx(2 * step)); // (B and D before it)
    }

    TEST_CASE("children first built in one frame take successive cascade positions (§30.4)") {
        menu_frames f;
        mdi_app app;
        f.run(move(595, 415), std::ref(app)); // (the area known)
        app.extra = {"A", "B"};
        f.run(move(595, 415), std::ref(app));
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(0));
        CHECK(app.mdi.window(id("B")).bounds.x > 0);
    }

    TEST_CASE("cascade positions start again at the top left where a child would leave the area (§30.4)") {
        menu_frames f;
        mdi_app app;
        app.area_height = 100; // (a quarter of it: one step, two positions)
        f.run(move(595, 415), std::ref(app));
        app.mdi.open(id("A"));
        app.mdi.open(id("B"));
        app.mdi.open(id("C"));
        CHECK(app.mdi.window(id("B")).bounds.y > 0);
        CHECK(app.mdi.window(id("C")).bounds.y == doctest::Approx(0));
    }

    TEST_CASE("a maximized child minimized to an icon is restored maximized: restore(), a double click (§30.4)") {
        menu_frames f;
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::minimize | nkx::ui::caption_buttons::maximize;
        app.options.system_box = true;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150), .show = nkx::ui::show_state::maximized});
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
        app.mdi.minimize(id("A"));
        f.run(move(595, 415), std::ref(app));
        REQUIRE(app.mdi.window(id("A")).show == nkx::ui::show_state::minimized);
        app.mdi.restore(id("A"));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
        // A double click on its icon
        app.mdi.minimize(id("A"));
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
        REQUIRE(app.mdi.window(id("A")).show == nkx::ui::show_state::minimized);
        const struct nk_vec2 icon = center(app.mdi.system_box(id("A")));
        f.run(at(icon), std::ref(app));
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(icon.x), static_cast<int>(icon.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(icon.x), static_cast<int>(icon.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(icon.x), static_cast<int>(icon.y), nk_true);
        }, std::ref(app));
        f.run(release_at(icon), std::ref(app));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
        // Hidden, then opened (a Window menu's list): maximized again too
        app.mdi.window(id("A")).show = nkx::ui::show_state::hidden;
        f.run(move(595, 415), std::ref(app));
        app.mdi.open(id("A"));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
    }

    TEST_CASE("the minimize button minimizes a child to its icon; the icon's title is drawn") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.options.buttons = nkx::ui::caption_buttons::minimize;
        idle(f, app);
        // A's minimize button: the default painter's, right of its caption
        nkx::ui::frame_view v{};
        const nkx::ui::window_state& a = app.mdi.window(id("A"));
        v.bounds = nk_rect(app.origin.x + a.bounds.x, app.origin.y + a.bounds.y, a.bounds.w, a.bounds.h);
        v.kind = nkx::ui::frame_kind::child;
        v.buttons = app.options.buttons;
        v.system_box = true;
        v.font = f.ctx.style.font;
        const nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
        const struct nk_vec2 min = center(l.minimize);
        f.run(at(min), std::ref(app));
        f.run(press_at(min), std::ref(app));
        f.run(release_at(min), std::ref(app));
        idle(f, app);
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::minimized);
        CHECK(app.mdi.window(id("A")).icon_at.has_value());
        const auto title = f.where("A");
        REQUIRE(title.has_value());
        CHECK(title->y > app.mdi.system_box(id("A")).y); // under its icon
        CHECK(app.mdi.active() == id("A")); // (the press activated it; an icon can stay the active child)

        // An icon with its own minimize button (Windows 95's minimized bar): it restores the child (§28.15)
        struct bar_icons final : nkx::ui::window_painter {
            [[nodiscard]] nkx::ui::frame_layout lay_out_icon(const nkx::ui::frame_view& v,
                                                         const nkx::ui::resolved_theme& t) const override {
                nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out_icon(v, t);
                l.minimize = nkx::rect(v.bounds.x + v.bounds.w - 10, v.bounds.y, 10, 10);
                l.system_box.w -= 10;
                return l;
            }
        } painter;
        f.ui->set_window_painter(&painter);
        idle(f, app);
        const nkx::rect box = app.mdi.system_box(id("A"));
        const struct nk_vec2 restore{box.x + box.w + 5, box.y + 5};
        f.run(at(restore), std::ref(app));
        f.run(press_at(restore), std::ref(app));
        f.run(release_at(restore), std::ref(app));
        idle(f, app);
        f.ui->set_window_painter(nullptr);
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::normal);

        // A box a painter insets in the icon (Windows 3.1's, 2 pixels in) takes the mouse all over
        struct inset_icons final : nkx::ui::window_painter {
            [[nodiscard]] nkx::ui::frame_layout lay_out_icon(const nkx::ui::frame_view& v,
                                                         const nkx::ui::resolved_theme& t) const override {
                nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out_icon(v, t);
                l.system_box.x += 4;
                l.system_box.y += 4;
                return l;
            }
        } inset;
        app.mdi.minimize(id("A"));
        f.ui->set_window_painter(&inset);
        idle(f, app);
        const nkx::rect in = app.mdi.system_box(id("A"));
        const struct nk_vec2 corner{in.x + in.w - 2, in.y + in.h - 2}; // in the box, past the icon's bounds
        f.run(at(corner), std::ref(app));
        f.run([&](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(corner.x), static_cast<int>(corner.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(corner.x), static_cast<int>(corner.y), nk_true);
        }, std::ref(app));
        f.run(release_at(corner), std::ref(app));
        idle(f, app);
        f.ui->set_window_painter(nullptr);
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::normal);
    }

    TEST_CASE("an icon is shown in the area, wherever its place") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        app.mdi.window(id("A")).icon_at = nkx::point(5000, -40);
        idle(f, app);
        const nkx::ui::window_state& a = app.mdi.window(id("A"));
        CHECK(a.icon_at->x == doctest::Approx(5000)); // its place stays (it is saved as it was)
        const nkx::rect box = app.mdi.system_box(id("A"));
        CHECK(box.y >= app.origin.y);                 // shown in the area
        CHECK(box.x + box.w <= app.origin.x + 600);
    }

    TEST_CASE("two areas in one window: each one's children get the keyboard when used") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        left.insert(id("L"), {.bounds = nk_rect(5, 5, 200, 120)});
        right.insert(id("R"), {.bounds = nk_rect(5, 5, 200, 120)});
        left.open(id("L"));
        right.open(id("R"));
        std::map<std::string, bool> keyboard;
        std::map<std::string, struct nk_rect> field;
        std::string t1, t2;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_ui_mdi(ui, "left", left, {.height = 180.0f}) {
                    nkx_ui_child(ui, id("L")) {
                        keyboard["L"] = nkx::ui::has_keyboard(ui);
                        nkx_row(ui, 28, 1) {
                            field["L"] = nk_widget_bounds(ui.native());
                            (void)nkx::ui::edit(ui, "t", t1);
                        }
                    }
                }
                nkx_ui_mdi(ui, "right", right, {.height = 180.0f}) {
                    nkx_ui_child(ui, id("R")) {
                        keyboard["R"] = nkx::ui::has_keyboard(ui);
                        nkx_row(ui, 28, 1) {
                            field["R"] = nk_widget_bounds(ui.native());
                            (void)nkx::ui::edit(ui, "t", t2);
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        for (const char* n : {"L", "R", "L"}) {
            const struct nk_vec2 p = center(field[n]);
            f.run(at(p), body);
            f.run(press_at(p), body);
            f.run(release_at(p), body);
            f.run(at(p), body);
            f.run(at(p), body);
            CHECK(keyboard[n]);
            CHECK_FALSE(keyboard[std::string(n) == "L" ? "R" : "L"]);
        }
    }

    TEST_CASE("a click on the window's own control beside the area gives the window the keyboard, the child staying "
              "active; a press on the child gives it back (§31.5)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 200, 120)});
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        std::string tool, tool2, text;
        bool tool_focused = false, tool2_focused = false, child_keyboard = false, window_keyboard = false;
        bool child_text_focused = false, focus_child = false, focus_tool2 = false, keyboard_after_focus = false;
        struct nk_rect tool_field{}, child_field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_row(ui, 28, 2) {
                    tool_field = nk_widget_bounds(ui.native());
                    tool_focused = nkx::ui::edit(ui, "tool", tool).focused;
                    if (focus_tool2) {
                        nkx::ui::set_focus(ui, id("tool2"));
                        focus_tool2 = false;
                    }
                    tool2_focused = nkx::ui::edit(ui, "tool2", tool2).focused;
                }
                window_keyboard = nkx::ui::has_keyboard(ui);
                nkx_ui_mdi(ui, "area", mdi) {
                    for (const id c : mdi.order()) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                child_keyboard = nkx::ui::has_keyboard(ui);
                                nkx_row(ui, 28, 1) {
                                    child_field = nk_widget_bounds(ui.native());
                                    if (focus_child) {
                                        nkx::ui::set_focus(ui, id("t"));
                                        keyboard_after_focus = nkx::ui::has_keyboard(ui); // (at once)
                                        focus_child = false;
                                    }
                                    child_text_focused = nkx::ui::edit(ui, "t", text).focused;
                                }
                            }
                        }
                    }
                }
            }
        };
        const auto idle = [&] {
            f.run(move(595, 415), body);
            f.run(move(595, 415), body);
        };
        const auto click = [&](struct nk_vec2 p) {
            f.run(at(p), body);
            f.run(press_at(p), body);
            f.run(release_at(p), body);
            f.run(at(p), body);
            f.run(at(p), body);
        };
        idle();
        REQUIRE(mdi.active() == id("A"));
        REQUIRE(child_keyboard);
        click(center(tool_field));
        CHECK(tool_focused);
        CHECK(window_keyboard);
        CHECK_FALSE(child_keyboard);
        CHECK(mdi.active() == id("A"));
        CHECK(nkx::ui::is_window_active(*f.ui, "P"));
        // set_focus on another of the window's own controls moves the focus there
        focus_tool2 = true;
        idle();
        CHECK(tool2_focused);
        CHECK_FALSE(tool_focused);
        // A press on the child gives it the keyboard back, from that frame
        const struct nk_vec2 in_child = center(child_field);
        f.run(at(in_child), body);
        f.run(press_at(in_child), body);
        CHECK(child_keyboard);
        f.run(release_at(in_child), body);
        idle();
        CHECK(child_keyboard);
        CHECK_FALSE(window_keyboard);
        CHECK_FALSE(tool2_focused);
        // A press on the window's background (the area's, no control there) leaves it with the child
        click(nk_vec2(250, 300));
        CHECK(child_keyboard);
        // set_focus on the child's control from code gives it back too
        click(center(tool_field));
        REQUIRE(tool_focused);
        focus_child = true;
        idle();
        CHECK(keyboard_after_focus);
        idle();
        CHECK(child_keyboard);
        CHECK(child_text_focused);
        CHECK_FALSE(tool_focused);
        // ... as an activation does: from code, or Ctrl+F6
        click(center(tool_field));
        REQUIRE(tool_focused);
        mdi.activate(id("A"));
        idle();
        CHECK(child_keyboard);
        CHECK_FALSE(tool_focused);
        click(center(tool_field));
        REQUIRE(tool_focused);
        f.ui->key_event("Ctrl+F6");
        idle();
        f.run(move(595, 415), body); // (a field's focus is reported a frame after it is parked)
        CHECK(mdi.active() == id("B"));
        CHECK_FALSE(window_keyboard);
        CHECK_FALSE(tool_focused);
    }

    TEST_CASE("a child's part beyond a shorter area doesn't take the window's context menu there") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 100, 200, 250)}); // runs past the area's 150
        mdi.open(id("A"));
        struct nk_vec2 origin{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_ui_context_menu(ui, "pm", nkx::rect(0, 0, 600, 420)) {
                    (void)nkx::ui::menu_item(ui, "P-item");
                }
                nkx_ui_mdi(ui, "area", mdi, {.height = 150.0f}) {
                    const struct nk_rect at = nk_layout_space_rect_to_screen(ui.native(), nk_rect(0, 0, 0, 0));
                    origin = nk_vec2(at.x, at.y);
                    nkx_ui_child(ui, id("A")) {}
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 below = nk_vec2(origin.x + 100, origin.y + 200); // A's, but below the area
        f.run(at(below), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, below.x, below.y, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, below.x, below.y, false), body);
        f.run(at(below), body);
        CHECK(f.where("P-item").has_value());
    }

    TEST_CASE("a child's activated event is seen in its own body in the next frame") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 200, 120)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        bool seen = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A") && mdi.window(c).activated) {
                                seen = true;
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        mdi.activate(id("A"));
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(seen);
    }

    TEST_CASE("tile in whole pixels: each cell the area's size divided") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        app.mdi.tile(nkx::ui::tile_mode::columns);
        idle(f, app, 1);
        const nkx::rect a = app.mdi.window(id("A")).bounds, b = app.mdi.window(id("B")).bounds;
        CHECK(b.x == doctest::Approx(0)); // the active one first
        CHECK(a.x == doctest::Approx(b.w));
        CHECK(a.w == doctest::Approx(b.w));
        CHECK(a.w == doctest::Approx(std::floor(a.w)));
    }

    TEST_CASE("forget keeps the other children's window states where they are") {
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {});
        mdi.insert(id("B"), {});
        mdi.insert(id("C"), {});
        nkx::ui::window_state& a = mdi.window(id("A"));
        nkx::ui::window_state& c = mdi.window(id("C"));
        a.bounds = nk_rect(1, 2, 3, 4);
        c.bounds = nk_rect(5, 6, 7, 8);
        mdi.forget(id("B"));
        CHECK(&mdi.window(id("A")) == &a);
        CHECK(&mdi.window(id("C")) == &c);
        CHECK(c.bounds.x == doctest::Approx(5));
    }

    TEST_CASE("minimize, maximize and restore: one maximized child, the active one") {
        nkx::ui::mdi_state mdi;
        for (const char* n : {"A", "B", "C"}) {
            mdi.open(id(n));
        }
        mdi.maximize(id("A"));
        CHECK(mdi.active() == id("A"));
        CHECK(mdi.maximized() == id("A"));
        mdi.maximize(id("B"));
        CHECK(mdi.window(id("A")).show == nkx::ui::show_state::normal);
        CHECK(mdi.maximized() == id("B"));
        mdi.minimize(id("B"));
        CHECK(mdi.active() == id("B"));
        CHECK(mdi.window(id("B")).show == nkx::ui::show_state::minimized);
        mdi.restore(id("B"));
        CHECK(mdi.window(id("B")).show == nkx::ui::show_state::normal);
        // A maximized child read from a saved layout under its siblings comes up, active
        mdi.window(id("A")).show = nkx::ui::show_state::maximized;
        mdi.activate(id("C"));
        CHECK(mdi.active() == id("A"));
        CHECK(mdi.order().back() == id("A"));
    }

    TEST_CASE("an application's own system menu for a child: declared in child_scope, opened on an icon's click") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 200, 120)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        bool restore = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.title = c == id("A") ? "A" : "B", .system_box = true,
                                             .system_menu = c == id("A") ? "A's menu" : "B's menu",
                                             .minimize = nkx::ui::on_minimize::icon}) {}
                    }
                }
                const nkx::ui::child_scope scope(ui, mdi, id("A"));
                nkx_ui_menu_at(ui, "A's menu", mdi.system_box(id("A")), {.opens_on_press = false}) {
                    restore = nkx::ui::menu_item(ui, "&Restore") || restore;
                } // (an icon's click opens it: the toolkit knows its title, §30.2)
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const nkx::rect box = mdi.system_box(id("A"));
        REQUIRE(box.w > 0);
        const struct nk_vec2 on = nk_vec2(box.x + 4, box.y + 4);
        f.run(at(on), body);
        f.run(press_at(on), body);
        f.run(release_at(on), body);
        f.run(at(on), body);
        f.run(at(on), body);
        CHECK(f.where("Restore").has_value());
    }

    TEST_CASE("begin_keyboard_move moves a child by the arrow keys, in the area's coordinates") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        nkx::ui::begin_keyboard_move(*f.ui, app.mdi, id("A"));
        keys(f, app, "Right");
        keys(f, app, "Enter");
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(18));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a maximized child's controls are painted in a bar outside the body's clip (a Nuklear menu bar's)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.open(id("A"));
        mdi.window(id("A")).show = nkx::ui::show_state::maximized;
        nkx::rect bar{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                const nkx::rect region = nkx::content_region(ui);
                bar = nkx::rect(region.x, region.y - 18, region.w, 18); // above the body: its clip excludes it
                nkx_ui_mdi(ui, "area", mdi, {.menu_bar = bar}) {
                    nkx_ui_child(ui, id("A"), {.title = "A", .buttons = nkx::ui::caption_buttons::none,
                                               .system_box = true}) {}
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        bool box = false; // (something of the box drawn in it: its mark)
        for (const struct nk_rect& r : f.fills) {
            box = box || (r.x >= bar.x && r.x + r.w <= bar.x + 18 && r.y >= bar.y && r.y + r.h <= bar.y + 18);
        }
        CHECK(box);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("an application's own system menu declared in child_scope is the child's: Alt+- opens it") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.open(id("A"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A"), {.title = "A", .system_box = true, .system_menu = "A's menu"}) {}
                }
                const nkx::ui::child_scope scope(ui, mdi, id("A"));
                nkx_ui_menu_at(ui, "A's menu", mdi.system_box(id("A")), {.system_box = true}) {
                    (void)nkx::ui::menu_item(ui, "&Restore");
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'-');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'-');
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(f.where("Restore").has_value());
    }

    TEST_CASE("the toolkit's system menu, open, draws its box pressed: a maximized child's in the menu bar, an icon's "
              "without a system box (§31.7)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        struct recorder final : nkx::ui::window_painter {
            mutable std::map<std::string, bool, std::less<>> open;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                open[std::string(v.title)] = v.system_menu_open;
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
            void icon(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                      const nkx::ui::resolved_theme& t) const override {
                open[std::string(v.title)] = v.system_menu_open;
                nkx::ui::default_window_painter().icon(c, v, l, t);
            }
            void bar_controls(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                              const nkx::ui::resolved_theme& t) const override {
                open[std::string(v.title)] = v.system_menu_open;
                nkx::ui::default_window_painter().bar_controls(c, v, l, t);
            }
        } painter;
        f.ui->set_window_painter(&painter);
        nkx::ui::window_state parent, icon;
        parent.bounds = nk_rect(0, 0, 600, 420);
        icon.bounds = nk_rect(620, 0, 150, 100);
        icon.show = nkx::ui::show_state::minimized;
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120), .show = nkx::ui::show_state::maximized});
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.title = "P", .menu_bar = true}) {
                nkx_ui_menubar(ui, nkx::ui::mdi_menubar(mdi, {})) {
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A"), {.title = "A", .buttons = nkx::ui::caption_buttons::maximize, .system_box = true}) {}
                }
            }
            nkx_ui_window(ui, "I", icon, {.title = "I", .minimize = nkx::ui::on_minimize::icon}) {}
        };
        f.run(move(795, 595), body);
        f.run(move(795, 595), body);
        CHECK_FALSE(painter.open["A"]);
        const nkx::rect box = mdi.system_box(id("A"));
        REQUIRE(box.w > 0);
        const struct nk_vec2 on = nk_vec2(box.x + box.w / 2, box.y + box.h / 2);
        f.run(at(on), body);
        f.run(press_at(on), body);
        f.run(release_at(on), body);
        f.run(at(on), body);
        REQUIRE(f.where("Restore").has_value());
        CHECK(painter.open["A"]);
        f.ui->key_event(nkx::ui::key::escape);
        f.run(move(795, 595), body);
        f.run(move(795, 595), body);
        REQUIRE_FALSE(f.where("Restore").has_value());
        CHECK_FALSE(painter.open["A"]);
        // The icon: a click opens its menu
        REQUIRE(icon.icon_at.has_value());
        const struct nk_vec2 at_icon = nk_vec2(icon.icon_at->x + 8, icon.icon_at->y + 8);
        f.run(at(at_icon), body);
        f.run(press_at(at_icon), body);
        f.run(release_at(at_icon), body);
        f.run(at(at_icon), body);
        REQUIRE(f.where("Restore").has_value());
        CHECK(painter.open["I"]);
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("an application's system menu, open, draws its box pressed: a window's and a child's (§30.2)") {
        menu_frames f;
        struct recorder final : nkx::ui::window_painter {
            mutable std::map<std::string, bool, std::less<>> open;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                open[std::string(v.title)] = v.system_menu_open;
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
        } painter;
        f.ui->set_window_painter(&painter);
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.title = "P", .system_box = true, .system_menu = "P's menu"}) {
                nkx_ui_menu_at(ui, "P's menu", nkx::ui::window_system_box(ui, "P"), {.system_box = true}) {
                    (void)nkx::ui::menu_item(ui, "&Close");
                }
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A"), {.title = "A", .system_box = true, .system_menu = "A's menu"}) {}
                }
                const nkx::ui::child_scope scope(ui, mdi, id("A"));
                nkx_ui_menu_at(ui, "A's menu", mdi.system_box(id("A")), {.system_box = true}) {
                    (void)nkx::ui::menu_item(ui, "&Restore");
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(painter.open["P"]);
        CHECK_FALSE(painter.open["A"]);
        nkx::ui::open_menu(*f.ui, "P's menu");
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(painter.open["P"]);
        CHECK_FALSE(painter.open["A"]);
        nkx::ui::open_menu(*f.ui, "A's menu");
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(painter.open["A"]);
        f.ui->set_window_painter(nullptr);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a double click on a child's caption maximizes it; its body doesn't see that press (§27 step 4)") {
        menu_frames f;
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::maximize;
        two_children(f, app);
        const struct nk_vec2 cap = center(app.layout(f, "B").title);
        f.run(at(cap), std::ref(app));
        f.run(press_at(cap), std::ref(app));
        f.run(release_at(cap), std::ref(app));
        const auto double_press = [&](nk_context* c) { // (Nuklear's double click comes with the left press)
            nk_input_motion(c, static_cast<int>(cap.x), static_cast<int>(cap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
        };
        f.run(double_press, std::ref(app)); // the maximized body now under the mouse
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::maximized);
        CHECK(app.seen["B"].x < away);
        f.run(release_at(cap), std::ref(app));
        CHECK_FALSE(app.clicked["B"]);
        f.run(at(cap), std::ref(app));
        CHECK(app.seen["B"].x == doctest::Approx(cap.x)); // the press over, the body sees the mouse again
    }

    TEST_CASE("under a modal, the active child keeps its active caption (the window's own shows the modal's)") {
        menu_frames f;
        mdi_app app;
        struct recorder final : nkx::ui::window_painter {
            mutable std::vector<nkx::ui::frame_view> views;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                views.push_back(v);
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
        } painter;
        f.ui->set_window_painter(&painter);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            app(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        app.mdi.open(id("A"));
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        open = true;
        f.run(move(590, 410), body);
        painter.views.clear();
        f.run(move(590, 410), body);
        bool child_active = false;
        for (const nkx::ui::frame_view& v : painter.views) {
            child_active = child_active || (v.kind == nkx::ui::frame_kind::child && v.active);
        }
        CHECK(child_active);
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("a press on an inactive child's own system box (its menu title) activates the child") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 200, 120)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.title = "x", .system_box = true,
                                             .system_menu = c == id("A") ? "A's menu" : "B's menu"}) {}
                    }
                }
                for (const char* n : {"A", "B"}) {
                    if (const nkx::rect box = mdi.system_box(id(n)); box.w > 0) {
                        const nkx::ui::child_scope scope(ui, mdi, id(n));
                        nkx_ui_menu_at(ui, std::string(n) + "'s menu", box, {.system_box = true}) {
                            (void)nkx::ui::menu_item(ui, std::string(n) + "-item");
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const nkx::rect box = mdi.system_box(id("A"));
        const struct nk_vec2 p = nk_vec2(box.x + box.w / 2, box.y + box.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        CHECK(mdi.active() == id("A"));
        f.run(release_at(p), body);
        f.run(at(p), body);
        CHECK(f.where("A-item").has_value());
    }

    TEST_CASE("an area at given bounds: its children are placed relative to them") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 20, 200, 120)});
        mdi.open(id("A"));
        struct nk_rect client{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi, {.bounds = nkx::rect(50, 100, 500, 300)}) {
                    nkx_ui_child(ui, id("A"), {.kind = nkx::ui::frame_kind::none, .padding = nkx::size(0, 0)}) {
                        client = nkx::content_region(ui);
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(client.x == doctest::Approx(60));
        CHECK(client.y == doctest::Approx(120));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a keyboard move ended by a click on a sibling: the child stays where the move had it; the click is eaten") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        nkx::ui::begin_keyboard_move(*f.ui, app.mdi, id("A"));
        keys(f, app, "Right");
        const struct nk_vec2 b = center(app.field1["B"]);
        f.run(at(b), std::ref(app)); // (the mouse moves it too, as Windows' keyboard move does)
        const float x = app.mdi.window(id("A")).bounds.x;
        CHECK(std::abs(x) < 1000);
        f.run(press_at(b), std::ref(app));
        f.run(release_at(b), std::ref(app));
        f.run(at(b), std::ref(app));
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(x)); // ended there
        CHECK_FALSE(app.focused1["B"]); // the click ended the move: it is not B's field's
    }

    TEST_CASE("under a modal, only the window that was active keeps its active child's caption") {
        menu_frames f;
        mdi_app app;
        struct recorder final : nkx::ui::window_painter {
            mutable std::vector<nkx::ui::frame_view> views;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                views.push_back(v);
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
        } painter;
        f.ui->set_window_painter(&painter);
        nkx::ui::window_state q;
        q.bounds = nk_rect(620, 10, 100, 100);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            app(ui);
            nkx_ui_window(ui, "Q", q) {} // opened last: the active window
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        app.mdi.open(id("A"));
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        open = true;
        f.run(move(590, 410), body);
        painter.views.clear();
        f.run(move(590, 410), body);
        bool child_active = false;
        for (const nkx::ui::frame_view& v : painter.views) {
            child_active = child_active || (v.kind == nkx::ui::frame_kind::child && v.active);
        }
        CHECK_FALSE(child_active);
        f.ui->set_window_painter(nullptr);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a keyboard move follows the mouse over a sibling above: the moved child keeps the mouse") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 over_b = nk_vec2(lb.client.x + 20, lb.client.y + 20); // B covers A there
        f.run(at(nk_vec2(over_b.x - 5, over_b.y)), std::ref(app));
        nkx::ui::begin_keyboard_move(*f.ui, app.mdi, id("A")); // (from where the mouse is)
        f.run(at(over_b), std::ref(app));
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(15)); // the mouse's 5 pixels
    }

    TEST_CASE("a right press on the caption while the left is held in the body leaves the body the mouse") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const nkx::ui::frame_layout lb = app.layout(f, "B");
        const struct nk_vec2 in_b = nk_vec2(lb.client.x + lb.client.w - 20, lb.client.y + 20);
        const struct nk_vec2 cap = center(lb.title);
        f.run(at(in_b), std::ref(app));
        f.run(press_at(in_b), std::ref(app));
        const auto right = [&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(cap.x), static_cast<int>(cap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(in_b.x), static_cast<int>(in_b.y), nk_true);
            nk_input_button(c, NK_BUTTON_RIGHT, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
        };
        f.run(right, std::ref(app));
        f.run(at(in_b), std::ref(app)); // (left still down)
        CHECK(app.seen["B"].x == doctest::Approx(in_b.x));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("commands queued in the area each settle before the next: one maximized child, two next() go two on") {
        menu_frames f;
        kb_app app;
        app.mdi.open(id("C"));
        idle(f, app); // order A, B, C
        bool once = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent) {
                nkx_ui_mdi(ui, "area", app.mdi) {
                    if (once) {
                        app.mdi.maximize(id("A"));
                        app.mdi.maximize(id("B"));
                        once = false;
                    }
                    const std::vector<id> order(app.mdi.order().begin(), app.mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {}
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::normal);
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::maximized);
        app.mdi.restore(id("B"));
        // B on top, active: two next() in one area pass reach the third from the top
        const id third = app.mdi.order()[0];
        bool twice = true;
        const auto body2 = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent) {
                nkx_ui_mdi(ui, "area", app.mdi) {
                    if (twice) {
                        app.mdi.next();
                        app.mdi.next();
                        twice = false;
                    }
                    const std::vector<id> order(app.mdi.order().begin(), app.mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {}
                    }
                }
            }
        };
        f.run(move(595, 415), body2);
        CHECK(app.mdi.active() == third);
    }

    TEST_CASE("two areas in one window: Ctrl+F6 goes to the area whose child has the keyboard") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        for (nkx::ui::mdi_state* m : {&left, &right}) {
            m->insert(id("A"), {.bounds = nk_rect(5, 5, 150, 100)});
            m->insert(id("B"), {.bounds = nk_rect(200, 5, 150, 100)});
            m->open(id("A"));
            m->open(id("B"));
        }
        struct nk_rect right_b{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (nkx::ui::mdi_state* m : {&left, &right}) {
                    nkx_ui_mdi(ui, m == &left ? "left" : "right", *m, {.height = 180.0f}) {
                        const std::vector<id> order(m->order().begin(), m->order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                if (m == &right && c == id("B")) {
                                    right_b = nkx::content_region(ui);
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(right_b);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.ui->key_event("Ctrl+F6");
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(left.active() == id("B")); // untouched
        CHECK(right.active() == id("A"));
    }

    TEST_CASE("a child's Tab waits while its own Nuklear popup is open (the window is held)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 400, 300)});
        mdi.open(id("A"));
        std::string t1, t2;
        bool f1 = false, f2 = false;
        struct nk_rect field{}, combo{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {
                        nkx_row(ui, 28, 1) {
                            field = nk_widget_bounds(ui.native());
                            f1 = nkx::ui::edit(ui, "one", t1).focused;
                        }
                        nkx_row(ui, 28, 1) {
                            f2 = nkx::ui::edit(ui, "two", t2).focused;
                        }
                        nkx_row(ui, 28, 1) {
                            combo = nk_widget_bounds(ui.native());
                            if (nk_combo_begin_label(ui.native(), "pick", nk_vec2(150, 100)) != 0) {
                                nk_layout_row_dynamic(ui.native(), 20, 1);
                                (void)nk_combo_item_label(ui.native(), "x", NK_TEXT_LEFT);
                                nk_combo_end(ui.native());
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 pf = center(field);
        f.run(at(pf), body);
        f.run(press_at(pf), body);
        f.run(release_at(pf), body);
        f.run(at(pf), body);
        REQUIRE(f1);
        const struct nk_vec2 pc = center(combo);
        f.run(at(pc), body);
        f.run(press_at(pc), body); // the core combo's list opens (the child's window's own popup)
        f.run(release_at(pc), body);
        f.run(at(pc), body);
        f.ui->key_event("Tab");
        f.run(at(pc), body);
        f.run(at(pc), body);
        CHECK_FALSE(f2); // held: Tab doesn't move on
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a child activated between frames gets the keyboard before its siblings take the frame's typing") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        click(f, app, center(app.field1["A"]));
        REQUIRE(app.focused1["A"]);
        app.mdi.activate(id("B")); // (from code, between frames)
        const auto typed = [](nk_context* c) { nk_input_char(c, 'x'); };
        f.run(typed, std::ref(app));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.one["A"].empty());
        CHECK_FALSE(app.focused1["A"]);
    }

    TEST_CASE("raw text fields of two areas' children don't share Nuklear's numbers") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        left.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 100)});
        right.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 100)});
        left.open(id("A"));
        right.open(id("A"));
        char buf[2][32] = {{0}, {0}};
        int len[2] = {0, 0};
        nk_flags state[2] = {0, 0};
        struct nk_rect field[2]{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (int i = 0; i < 2; ++i) {
                    nkx_ui_mdi(ui, i == 0 ? "area3" : "area5", i == 0 ? left : right, {.height = 180.0f}) {
                        nkx_ui_child(ui, id("A")) {
                            nkx_row(ui, 28, 1) {
                                field[i] = nk_widget_bounds(ui.native());
                                state[i] = nk_edit_string(ui.native(), NK_EDIT_FIELD, buf[i], &len[i], 32,
                                                          nk_filter_default);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(field[0]);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        f.run(at(p), body);
        CHECK((state[0] & NK_EDIT_ACTIVE) != 0);
        CHECK((state[1] & NK_EDIT_ACTIVE) == 0);
    }

    TEST_CASE("a modal's child keeps the keyboard: a background window's set_focus waits") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 120)});
        mdi.open(id("A"));
        bool open = true;
        std::string t1, t2;
        bool modal_focused = false;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 200, 100), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    nkx::ui::set_focus(ui, "bg");
                    (void)nkx::ui::edit(ui, "bg", t2);
                }
            }
            nkx_ui_modal(ui, "M", open, {.size = {400, 300}}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {
                        nkx_row(ui, 28, 1) {
                            field = nk_widget_bounds(ui.native());
                            modal_focused = nkx::ui::edit(ui, "t", t1).focused;
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        f.run(at(p), body);
        CHECK(modal_focused);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("after activate() between frames, Tab and mnemonics are the new child's at once") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        std::map<std::string, std::string> text;
        std::map<std::string, bool> one, two, run;
        std::map<std::string, struct nk_rect> field;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        const std::string n = c == id("A") ? "A" : "B";
                        nkx_ui_child(ui, c) {
                            nkx_row(ui, 28, 1) {
                                field[n] = nk_widget_bounds(ui.native());
                                one[n] = nkx::ui::edit(ui, "one", text[n + "1"]).focused;
                            }
                            nkx_row(ui, 28, 1) {
                                two[n] = nkx::ui::edit(ui, "two", text[n + "2"]).focused;
                            }
                            nkx_row(ui, 28, 1) {
                                run[n] = nkx::ui::button(ui, "&Run").clicked || run[n];
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 a = center(field["A"]);
        f.run(at(a), body);
        f.run(press_at(a), body);
        f.run(release_at(a), body);
        f.run(move(595, 415), body);
        REQUIRE(one["A"]);
        mdi.activate(id("B")); // between frames
        f.ui->key_event("Tab");
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(two["A"]); // not A's next field
        mdi.activate(id("A"));
        f.run(move(595, 415), body);
        mdi.activate(id("B"));
        f.ui->key_event("Alt+R");
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(run["A"]);
        CHECK(run["B"]);
    }

    TEST_CASE("activating a child of the second area between frames takes the keyboard from the first") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        for (nkx::ui::mdi_state* m : {&left, &right}) {
            m->insert(id("A"), {.bounds = nk_rect(5, 5, 150, 100)});
            m->insert(id("B"), {.bounds = nk_rect(200, 5, 150, 100)});
            m->open(id("A"));
            m->open(id("B"));
        }
        std::string left_text;
        struct nk_rect left_field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (nkx::ui::mdi_state* m : {&left, &right}) {
                    nkx_ui_mdi(ui, m == &left ? "left" : "right", *m, {.height = 180.0f}) {
                        const std::vector<id> order(m->order().begin(), m->order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                if (m == &left && c == id("B")) {
                                    nkx_row(ui, 28, 1) {
                                        left_field = nk_widget_bounds(ui.native());
                                        (void)nkx::ui::edit(ui, "t", left_text);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(left_field);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(move(595, 415), body);
        right.activate(id("A")); // between frames, in the other area
        const auto typed = [](nk_context* c) { nk_input_char(c, 'x'); };
        f.run(typed, body);
        f.run(move(595, 415), body);
        CHECK(left_text.empty());
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a raw property being typed into in a child lets go when another child is activated from code") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        int value = 12;
        struct nk_rect prop{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    prop = nk_widget_bounds(ui.native());
                                    nk_property_int(ui.native(), "#n", 0, &value, 1000, 1, 1);
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        // A click on the property's value (at its right, before the arrow): Nuklear's text mode
        const struct nk_vec2 p = nk_vec2(prop.x + prop.w - 26, prop.y + prop.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        REQUIRE(f.ctx.begin != nullptr);
        bool editing = false;
        for (const struct nk_window* w = f.ctx.begin; w != nullptr; w = w->next) {
            editing = editing || w->property.active != 0;
        }
        REQUIRE(editing);
        mdi.activate(id("B")); // between frames
        const auto typed = [](nk_context* c) {
            nk_input_char(c, '9');
            nk_input_key(c, NK_KEY_ENTER, nk_true);
        };
        f.run(typed, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_false); }, body);
        f.run(move(595, 415), body);
        CHECK(value == 12);
    }

    TEST_CASE("activations from code across areas: the last one made has the keyboard") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        for (nkx::ui::mdi_state* m : {&left, &right}) {
            m->insert(id("A"), {.bounds = nk_rect(5, 5, 150, 100)});
            m->insert(id("B"), {.bounds = nk_rect(200, 5, 150, 100)});
            m->open(id("A"));
            m->open(id("B"));
        }
        std::map<std::string, bool> keyboard;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (nkx::ui::mdi_state* m : {&left, &right}) {
                    const std::string area = m == &left ? "left" : "right";
                    nkx_ui_mdi(ui, area, *m, {.height = 180.0f}) {
                        const std::vector<id> order(m->order().begin(), m->order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                keyboard[area + (c == id("A") ? "A" : "B")] = nkx::ui::has_keyboard(ui);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        right.activate(id("A"));
        left.activate(id("A")); // the last: left's A has the keyboard
        f.run(move(595, 415), body);
        CHECK(keyboard["leftA"]);
        CHECK_FALSE(keyboard["rightA"]);
        f.run(move(595, 415), body); // and keeps it when the areas end
        CHECK(keyboard["leftA"]);
        CHECK_FALSE(keyboard["rightA"]);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("activations across areas in one batch: the last made wins, even to the child its area had") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        for (nkx::ui::mdi_state* m : {&left, &right}) {
            m->insert(id("A"), {.bounds = nk_rect(5, 5, 150, 100)});
            m->insert(id("B"), {.bounds = nk_rect(200, 5, 150, 100)});
            m->open(id("A"));
            m->open(id("B"));
        }
        std::map<std::string, bool> keyboard;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (nkx::ui::mdi_state* m : {&left, &right}) {
                    const std::string area = m == &left ? "left" : "right";
                    nkx_ui_mdi(ui, area, *m, {.height = 180.0f}) {
                        const std::vector<id> order(m->order().begin(), m->order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                keyboard[area + (c == id("A") ? "A" : "B")] = nkx::ui::has_keyboard(ui);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        right.activate(id("A"));
        left.activate(id("A"));
        left.activate(id("B")); // back to the child left had: still the last activation made
        f.run(move(595, 415), body);
        CHECK(keyboard["leftB"]);
        CHECK_FALSE(keyboard["rightA"]);
    }

    TEST_CASE("a raw property drag cut off by another child's activation lets the mouse grab go") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        int value = 12;
        struct nk_rect prop{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    prop = nk_widget_bounds(ui.native());
                                    nk_property_int(ui.native(), "#n", 0, &value, 1000, 1, 1);
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        // A press on the property's name drags it (the mouse is grabbed)
        const struct nk_vec2 p = nk_vec2(prop.x + 30, prop.y + prop.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(at(nk_vec2(p.x + 5, p.y)), body);
        REQUIRE(f.ctx.input.mouse.grabbed);
        f.ui->key_event("Ctrl+F6");
        f.run(at(nk_vec2(p.x + 6, p.y)), body);
        f.run(release_at(nk_vec2(p.x + 6, p.y)), body);
        f.run(move(595, 415), body);
        CHECK(mdi.active() == id("B"));
        CHECK_FALSE(f.ctx.input.mouse.grabbed);
    }
}

namespace {
    /// "P" with two areas, left and right, each of children A and B (B active); the keyboard per child each frame
    struct two_areas {
        nkx::ui::window_state parent;
        nkx::ui::mdi_state left, right;
        std::map<std::string, bool> keyboard;
        std::function<void(nkx::ui::mdi_state&, const std::string&)> inside; ///< run in each area, first

        two_areas() {
            parent.bounds = nk_rect(0, 0, 600, 420);
            for (nkx::ui::mdi_state* m : {&left, &right}) {
                m->insert(id("A"), {.bounds = nk_rect(5, 5, 150, 100)});
                m->insert(id("B"), {.bounds = nk_rect(200, 5, 150, 100)});
                m->open(id("A"));
                m->open(id("B"));
            }
        }

        void operator()(nkx::ui::context& ui) {
            keyboard.clear();
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (nkx::ui::mdi_state* m : {&left, &right}) {
                    const std::string area = m == &left ? "left" : "right";
                    nkx_ui_mdi(ui, area, *m, {.height = 180.0f}) {
                        if (inside) {
                            inside(*m, area);
                        }
                        const std::vector<id> order(m->order().begin(), m->order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                keyboard[area + (c == id("A") ? "A" : "B")] = nkx::ui::has_keyboard(ui);
                            }
                        }
                    }
                }
            }
        }
    };
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("an activation queued in the area takes the keyboard when it ends, the active child's too") {
        menu_frames f;
        two_areas app;
        f.run(move(595, 415), std::ref(app));
        app.right.activate(id("B")); // the keyboard: right's B
        f.run(move(595, 415), std::ref(app));
        REQUIRE(app.keyboard["rightB"]);
        app.inside = [&](nkx::ui::mdi_state& m, const std::string&) {
            if (&m == &app.left) {
                m.activate(id("B")); // (left's active child already)
                app.inside = nullptr;
            }
        };
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.keyboard["leftB"]);
        CHECK_FALSE(app.keyboard["rightB"]);
        // A batch A then B, queued in right's area
        app.inside = [&](nkx::ui::mdi_state& m, const std::string&) {
            if (&m == &app.right) {
                m.activate(id("A"));
                m.activate(id("B"));
                app.inside = nullptr;
            }
        };
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.keyboard["rightB"]);
        CHECK_FALSE(app.keyboard["leftB"]);
    }

    TEST_CASE("a command that doesn't apply takes no keyboard") {
        menu_frames f;
        two_areas app;
        f.run(move(595, 415), std::ref(app));
        app.right.activate(id("B"));
        f.run(move(595, 415), std::ref(app));
        REQUIRE(app.keyboard["rightB"]);
        app.left.activate(id("C"));
        app.left.maximize(id("C"));
        app.left.restore(id("C"));
        f.run(move(595, 415), std::ref(app));
        f.run(move(595, 415), std::ref(app));
        CHECK(app.keyboard["rightB"]);
        CHECK_FALSE(app.keyboard["leftB"]);
    }

    TEST_CASE("a modal's child has the modal's keys: its first Tab stop, its plain-letter mnemonics") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.open(id("A"));
        bool open = true, run = false, go = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_modal(ui, "M", open, {.size = {400, 300}}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {
                        nkx_row(ui, 28, 1) {
                            run = nkx::ui::button(ui, "&Run").clicked || run;
                        }
                        nkx_row(ui, 28, 1) {
                            go = nkx::ui::button(ui, "&Go").clicked || go;
                        }
                    }
                }
            }
        };
        for (int i = 0; i < 4; ++i) {
            f.run(move(0, 0), body);
        }
        f.ui->key_event("Space"); // the focused button: the modal's first Tab stop
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(run);
        f.ui->key_event(nkx::ui::key::character, true, {}, U'g');
        f.ui->key_event(nkx::ui::key::character, false, {}, U'g');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(go); // a plain letter, as in a dialog
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a modal's child: Alt+letter doesn't open a menu bar title declared outside every window") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.open(id("A"));
        bool open = true;
        const auto body = [&](nkx::ui::context& ui) {
            // (a title declared outside every window: any window's, in a group so Alt+letter reaches it)
            nkx_ui_menu_at(ui, "&File", nkx::rect(0, 460, 60, 20), {.group = "top"}) {
                (void)nkx::ui::menu_item(ui, "E&xit");
            }
            nkx_ui_modal(ui, "M", open, {.size = {400, 300}}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {}
                }
            }
        };
        for (int i = 0; i < 4; ++i) {
            f.run(move(0, 0), body);
        }
        f.ui->key_event("Alt+F");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.where("Exit").has_value());
    }

    TEST_CASE("an application popup whose child has the keyboard parks the focus left in the window under it") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.open(id("A"));
        std::string main_text, child_text;
        bool main_focused = false;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    field = nk_widget_bounds(ui.native());
                    main_focused = nkx::ui::edit(ui, "main", main_text).focused;
                }
            }
            nkx_ui_popup(ui, "pop", {300, 220}) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {
                        nkx_row(ui, 28, 1) {
                            (void)nkx::ui::edit(ui, "child", child_text);
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        REQUIRE(main_focused);
        nkx::ui::open_popup(*f.ui, "pop", nkx::rect(320, 10, 10, 10));
        for (int i = 0; i < 4; ++i) {
            f.run(move(600, 470), body);
        }
        CHECK_FALSE(main_focused); // the popup's child has the keyboard
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("an activation queued in one area ends the raw field another area's child left active") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state left, right;
        for (nkx::ui::mdi_state* m : {&left, &right}) {
            m->insert(id("A"), {.bounds = nk_rect(5, 5, 200, 100)});
            m->open(id("A"));
        }
        char buf[2][32] = {{0}, {0}};
        int len[2] = {0, 0};
        struct nk_rect field[2]{};
        bool queue = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                for (int i = 0; i < 2; ++i) {
                    nkx::ui::mdi_state& m = i == 0 ? left : right;
                    nkx_ui_mdi(ui, i == 0 ? "left" : "right", m, {.height = 180.0f}) {
                        if (i == 0 && queue) {
                            m.activate(id("A")); // queued in left's area
                            queue = false;
                        }
                        nkx_ui_child(ui, id("A")) {
                            nkx_row(ui, 28, 1) {
                                field[i] = nk_widget_bounds(ui.native());
                                (void)nk_edit_string(ui.native(), NK_EDIT_FIELD, buf[i], &len[i], 32,
                                                     nk_filter_default);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(field[1]);
        f.run(at(p), body);
        f.run(press_at(p), body); // right's raw field: active
        f.run(release_at(p), body);
        f.run(move(595, 415), body);
        queue = true;
        f.run(move(595, 415), body);
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, body);
        f.run(move(595, 415), body);
        CHECK(len[1] == 0);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("set_focus on another child's widget ends the raw field the child before left active") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        char buf[32] = {0};
        int len = 0;
        struct nk_rect field{};
        bool focus_b = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            nkx_row(ui, 28, 1) {
                                if (c == id("A")) {
                                    field = nk_widget_bounds(ui.native());
                                    (void)nk_edit_string(ui.native(), NK_EDIT_FIELD, buf, &len, 32, nk_filter_default);
                                } else {
                                    if (focus_b) {
                                        nkx::ui::set_focus(ui, "Go");
                                        focus_b = false;
                                    }
                                    (void)nkx::ui::button(ui, "Go");
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body); // A's raw field: active, A on top
        f.run(release_at(p), body);
        f.run(move(595, 415), body);
        focus_b = true;
        f.run(move(595, 415), body); // B's button takes the focus: B active
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, body);
        f.run(move(595, 415), body);
        CHECK(mdi.active() == id("B"));
        CHECK(len == 0);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a press on another child's own system box hands it the keyboard before that frame's typing") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        char buf[32] = {0};
        int len = 0;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.title = "x", .system_box = true,
                                             .system_menu = c == id("A") ? "A's menu" : "B's menu"}) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    field = nk_widget_bounds(ui.native());
                                    (void)nk_edit_string(ui.native(), NK_EDIT_FIELD, buf, &len, 32, nk_filter_default);
                                }
                            }
                        }
                    }
                }
                if (const nkx::rect box = mdi.system_box(id("B")); box.w > 0) {
                    const nkx::ui::child_scope scope(ui, mdi, id("B"));
                    nkx_ui_menu_at(ui, "B's menu", box, {.system_box = true}) {
                        (void)nkx::ui::menu_item(ui, "&Restore");
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body); // A's raw field: active (A on top, built after B)
        f.run(release_at(p), body);
        f.run(move(595, 415), body);
        const nkx::rect box = mdi.system_box(id("B"));
        const struct nk_vec2 q = nk_vec2(box.x + box.w / 2, box.y + box.h / 2);
        f.run(at(q), body);
        f.run([&](nk_context* c) { // B's box pressed, and a key typed, in one frame
            nk_input_motion(c, static_cast<int>(q.x), static_cast<int>(q.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(q.x), static_cast<int>(q.y), nk_true);
            nk_input_char(c, 'X');
        }, body);
        CHECK(len == 0);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("raw trees in two children are two with raw_seed; raw_name gives each child its group name") {
        bool core = false;
        SUBCASE("nk_tree_push_id") {}
        SUBCASE("nkx_tree, the core wrapper's (§28.20)") { core = true; }
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 200)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 200)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        std::map<std::string, bool> open;
        std::map<std::string, struct nk_rect> header;
        std::map<std::string, std::string> names;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        const std::string n = c == id("A") ? "A" : "B";
                        nkx_ui_child(ui, c) {
                            names[n] = nkx::ui::raw_name(ui, "list");
                            header[n] = nkx::content_region(ui); // (the tree lays out its own first row)
                            open[n] = false;
                            if (core) {
                                nkx_tree(ui.ref(), {.id = nkx::ui::raw_seed(ui)}, nkx::tree_kind::tab, "Items") {
                                    open[n] = true;
                                }
                                nkx_row(ui, 40, 1) {
                                    nkx_group(ui.ref(), nkx::ui::raw_name(ui, "list"), "List") {} // (as documented)
                                }
                            } else {
                                open[n] = nk_tree_push_id(ui.native(), NK_TREE_TAB, "Items", NK_MINIMIZED,
                                                          nkx::ui::raw_seed(ui)) != 0;
                                if (open[n]) {
                                    nk_tree_pop(ui.native());
                                }
                            }
                        }
                    }
                }
                names["P"] = nkx::ui::raw_name(ui, "list");
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(names["A"] != names["B"]);
        CHECK(names["P"] == "list"); // outside a child, as is
        const struct nk_vec2 p = nk_vec2(header["A"].x + 60, header["A"].y + 10); // on the tree's header
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(move(595, 415), body);
        CHECK(open["A"]);
        CHECK_FALSE(open["B"]); // its own tree
    }

    TEST_CASE("a hidden child keeps what it remembers of the keyboard: shown and active again, its field has the focus") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        click(f, app, center(app.field1["A"]));
        REQUIRE(app.focused1["A"]);
        app.mdi.window(id("A")).show = nkx::ui::show_state::hidden;
        idle(f, app, 4);
        CHECK_FALSE(app.focused1["A"]); // (not built: hidden)
        app.mdi.window(id("A")).show = nkx::ui::show_state::normal;
        app.mdi.activate(id("A"));
        idle(f, app, 2);
        CHECK(app.focused1["A"]);
    }

    TEST_CASE("a child's system menu has Next (Ctrl+F6): the next child becomes active") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        REQUIRE(app.mdi.active() == id("B"));
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'-');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'-');
        idle(f, app);
        const auto next = f.where("Next");
        REQUIRE(next.has_value());
        f.run(at(*next), std::ref(app));
        f.run(press_at(*next), std::ref(app));
        f.run(release_at(*next), std::ref(app));
        idle(f, app);
        CHECK(app.mdi.active() == id("A"));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a child minimized from code out of sight isn't shown: the visible one is active, Ctrl+F6 skips it (§28.18)") {
        nkx::ui::on_minimize policy = nkx::ui::on_minimize::hide;
        SUBCASE("hide") {}
        SUBCASE("report") { policy = nkx::ui::on_minimize::report; }
        menu_frames f;
        kb_app app;
        app.options.minimize = policy;
        idle(f, app);
        app.mdi.minimize(id("B"));
        idle(f, app);
        CHECK(app.mdi.active() == id("A"));
        keys(f, app, "Ctrl+F6");
        CHECK(app.mdi.active() == id("A")); // not to the invisible child
        click(f, app, center(app.field1["A"]));
        CHECK(app.focused1["A"]); // the keyboard is the visible child's
        app.mdi.open(id("B")); // open shows it again
        idle(f, app);
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(app.mdi.active() == id("B"));
    }

    TEST_CASE("a keyboard move of a child that becomes hidden ends: the next click is the clicked field's") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        nkx::ui::begin_keyboard_move(*f.ui, app.mdi, id("B"));
        idle(f, app, 1);
        app.mdi.window(id("B")).show = nkx::ui::show_state::hidden;
        idle(f, app, 2);
        click(f, app, center(app.field1["A"]));
        CHECK(app.focused1["A"]);
    }

    TEST_CASE("Next in a child's system menu by its letter, beside Maximize's") {
        menu_frames f;
        kb_app app;
        app.options.buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::minimize |
                              nkx::ui::caption_buttons::maximize;
        idle(f, app);
        f.ui->key_event(nkx::ui::key::character, true, {.alt = true}, U'-');
        f.ui->key_event(nkx::ui::key::character, false, {.alt = true}, U'-');
        idle(f, app);
        f.ui->key_event(nkx::ui::key::character, true, {}, U't');
        f.ui->key_event(nkx::ui::key::character, false, {}, U't');
        idle(f, app);
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
    }

    TEST_CASE("a child shown again with its remembered field disabled: enabled later, it doesn't take the focus") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        click(f, app, center(app.field1["A"]));
        REQUIRE(app.focused1["A"]);
        app.mdi.window(id("A")).show = nkx::ui::show_state::hidden;
        idle(f, app, 3);
        app.one_disabled = true;
        app.mdi.window(id("A")).show = nkx::ui::show_state::normal;
        app.mdi.activate(id("A"));
        idle(f, app, 3);
        app.one_disabled = false;
        idle(f, app, 2);
        CHECK_FALSE(app.focused1["A"]);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("no child shown (both minimized to hidden): the window's own controls take the focus from a click") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        mdi.insert(id("B"), {.bounds = nk_rect(250, 5, 200, 120)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        std::string tool;
        bool tool_focused = false;
        struct nk_rect field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_row(ui, 28, 1) {
                    field = nk_widget_bounds(ui.native());
                    tool_focused = nkx::ui::edit(ui, "tool", tool).focused;
                }
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.minimize = nkx::ui::on_minimize::hide}) {}
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        mdi.minimize(id("B"));
        mdi.minimize(id("A")); // (neither is shown: no child is active, §28.18)
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = center(field);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        CHECK(tool_focused);
    }

    TEST_CASE("nothing snaps to a hidden child") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 120)});
        mdi.insert(id("C"), {}); // (a child the test sets up: §30.5)
        mdi.window(id("C")).show = nkx::ui::show_state::hidden;
        mdi.open(id("C"));
        mdi.open(id("A"));
        struct nk_rect caption{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi, {.bounds = nkx::rect(100, 100, 400, 300)}) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.keep_visible = 0, .snap = 8}) {
                            if (c == id("A")) {
                                const struct nk_rect r = nkx::content_region(ui);
                                caption = nk_rect(r.x, r.y - 12, r.w, 8);
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        // A's left edge to 5 pixels right of the hidden child's (empty) record at the screen's 0: -95 in the area
        const struct nk_vec2 grab = center(caption);
        const float dx = -95 - 10;
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + dx, grab.y)), body);
        f.run(release_at(nk_vec2(grab.x + dx, grab.y)), body);
        CHECK(mdi.window(id("A")).bounds.x == doctest::Approx(-95));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("hiding a child during its keyboard move cancels the move: Escape, then a click, are another's") {
        menu_frames f;
        kb_app app;
        idle(f, app);
        nkx::ui::begin_keyboard_move(*f.ui, app.mdi, id("A"));
        keys(f, app, "Right"); // (moving: 8 pixels)
        REQUIRE(app.mdi.window(id("A")).bounds.x == doctest::Approx(18));
        app.mdi.window(id("A")).show = nkx::ui::show_state::hidden;
        f.ui->key_event("Escape");
        f.run(move(595, 415), std::ref(app));
        click(f, app, center(app.field1["B"]));
        CHECK(app.focused1["B"]);
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(10)); // cancelled: back where it started
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("hiding a child during its raw property drag lets the mouse grab go") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("B"));
        mdi.open(id("A"));
        int value = 12;
        struct nk_rect prop{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.minimize = nkx::ui::on_minimize::hide}) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    prop = nk_widget_bounds(ui.native());
                                    nk_property_int(ui.native(), "#n", 0, &value, 1000, 1, 1);
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = nk_vec2(prop.x + 30, prop.y + prop.h / 2);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(at(nk_vec2(p.x + 5, p.y)), body);
        REQUIRE(f.ctx.input.mouse.grabbed);
        mdi.minimize(id("A")); // hidden, still the active one
        f.run(at(nk_vec2(p.x + 6, p.y)), body);
        f.run(release_at(nk_vec2(p.x + 6, p.y)), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(f.ctx.input.mouse.grabbed);
    }

    TEST_CASE("hiding an icon during its drag puts the icon back, its restored bounds untouched") {
        menu_frames f;
        kb_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        idle(f, app);
        app.mdi.window(id("A")).show = nkx::ui::show_state::minimized;
        idle(f, app);
        const nkx::point place = *app.mdi.window(id("A")).icon_at;
        const nkx::rect bounds = app.mdi.window(id("A")).bounds;
        const nkx::rect box = app.mdi.system_box(id("A"));
        const struct nk_vec2 on = nk_vec2(box.x + 4, box.y + 4);
        f.run(at(on), std::ref(app));
        f.run(press_at(on), std::ref(app));
        f.run(at(nk_vec2(on.x + 40, on.y - 30)), std::ref(app)); // the icon follows
        REQUIRE(app.mdi.window(id("A")).icon_at->x == doctest::Approx(place.x + 40));
        app.mdi.window(id("A")).show = nkx::ui::show_state::hidden;
        f.run(at(nk_vec2(on.x + 41, on.y - 30)), std::ref(app));
        f.run(release_at(nk_vec2(on.x + 41, on.y - 30)), std::ref(app));
        CHECK(app.mdi.window(id("A")).icon_at->x == doctest::Approx(place.x));
        CHECK(app.mdi.window(id("A")).bounds == bounds);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a hidden sibling doesn't end the raw property being typed into in the active child") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("C"), {}); // (a child the test sets up: §30.5)
        mdi.window(id("C")).show = nkx::ui::show_state::hidden;
        mdi.open(id("C"));
        mdi.open(id("A"));
        int value = 12;
        struct nk_rect prop{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c) {
                            if (c == id("A")) {
                                nkx_row(ui, 28, 1) {
                                    prop = nk_widget_bounds(ui.native());
                                    nk_property_int(ui.native(), "#n", 0, &value, 1000, 1, 1);
                                }
                            }
                        }
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        const struct nk_vec2 p = nk_vec2(prop.x + prop.w - 26, prop.y + prop.h / 2); // its value: text mode
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_true); }, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_false); }, body);
        f.run(move(595, 415), body);
        CHECK(value != 12); // the typing reached it
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a closed child stays closed though the application still builds it, until open() (§28.4)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        app.extra = {"A", "B"}; // (the application builds its documents whatever the order says)
        app.mdi.close(id("A"));
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B"});
        CHECK_FALSE(app.seen.contains("A"));
        app.mdi.open(id("A"));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B", "A"});
        CHECK(app.mdi.active() == id("A"));
    }

    TEST_CASE("open() of a hidden child shows it (§28.4)") {
        nkx::ui::mdi_state mdi;
        mdi.open(id("A"));
        mdi.open(id("B"));
        mdi.window(id("B")).show = nkx::ui::show_state::hidden;
        mdi.activate(id("A"));
        mdi.open(id("B"));
        CHECK(mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(mdi.active() == id("B"));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("child_scope is the child's whole scope: kept states and focus identities name what the body's do (§28.19)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        int seen_outside = 0;
        bool focus_now = false, clicked = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_id_scope(ui, "documents") { // the area in a scope; child_scope below outside it
                    nkx_ui_mdi(ui, "area", mdi) {
                        const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                        for (const id c : order) {
                            nkx_ui_child(ui, c) {
                                if (c == id("A")) {
                                    ui.state<int>("count") = 5;
                                    nkx_row(ui, 24, 1) {
                                        clicked = nkx::ui::button(ui, "Go") || clicked;
                                    }
                                }
                            }
                        }
                    }
                }
                const nkx::ui::child_scope scope(ui, mdi, id("A"));
                seen_outside = ui.state<int>("count");
                if (focus_now) {
                    nkx::ui::set_focus(ui, "Go");
                    focus_now = false;
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(seen_outside == 5);
        REQUIRE(mdi.active() == id("B")); // A inactive: focusing its button activates it (§27.5)
        focus_now = true;
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        f.ui->key_event(nkx::ui::key::space, true);
        f.ui->key_event(nkx::ui::key::space, false);
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(clicked);
        CHECK(mdi.active() == id("A"));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a child named by a string is titled by it, unless its options say otherwise (§28.21)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("Document"), {.bounds = nk_rect(5, 5, 250, 150)});
        mdi.insert(id("Notes"), {.bounds = nk_rect(300, 5, 250, 150)});
        mdi.open(id("Document"));
        mdi.open(id("Notes"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, "Document") {}
                    nkx_ui_child(ui, std::string("Notes"), {.title = "Scratch"}) {}
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK(f.where("Document").has_value());
        CHECK(f.where("Scratch").has_value());
        CHECK_FALSE(f.where("Notes").has_value());
        CHECK(mdi.title(id("Document")) == "Document"); // the state's child is the name's
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("a child of a saved layout inserted hidden stays hidden when built; open() shows it (§28 review, §30.5)") {
        menu_frames f;
        mdi_app app;
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150), .show = nkx::ui::show_state::hidden});
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::hidden);
        CHECK(app.mdi.active() == id("A"));
        app.mdi.open(id("B"));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(app.mdi.active() == id("B"));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("Arrange Icons gives slots to icons only: a child minimized out of sight takes none (§28 review)") {
        menu_frames f;
        nkx::ui::window_state parent;
        parent.bounds = nk_rect(0, 0, 600, 420);
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150)});
        mdi.open(id("A"));
        mdi.open(id("B"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent) {
                nkx_ui_mdi(ui, "area", mdi) {
                    const std::vector<id> order(mdi.order().begin(), mdi.order().end());
                    for (const id c : order) {
                        nkx_ui_child(ui, c, {.minimize = c == id("A") ? nkx::ui::on_minimize::hide
                                                                      : nkx::ui::on_minimize::icon}) {}
                    }
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        mdi.minimize(id("A"));
        mdi.minimize(id("B"));
        f.run(move(595, 415), body);
        mdi.arrange_icons();
        f.run(move(595, 415), body);
        const nkx::ui::icon_slot_metrics im = nkx::ui::default_window_painter().icon_slots(f.ui->current_theme());
        CHECK_FALSE(mdi.window(id("A")).icon_at.has_value());
        REQUIRE(mdi.window(id("B")).icon_at.has_value());
        CHECK(mdi.window(id("B")).icon_at->x == doctest::Approx((im.cell.w - im.icon.w) / 2)); // the first slot
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("the state knows its area on the screen; tile by rows and by columns (§29.5)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app);
        const nkx::rect area = app.mdi.bounds();
        CHECK(area.x == doctest::Approx(app.origin.x));
        CHECK(area.y == doctest::Approx(app.origin.y));
        CHECK(area.w > 0);
        app.mdi.tile(nkx::ui::tile_mode::rows); // one above the other
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("A")).bounds.x == doctest::Approx(app.mdi.window(id("B")).bounds.x));
        CHECK(app.mdi.window(id("A")).bounds.y != doctest::Approx(app.mdi.window(id("B")).bounds.y));
        app.mdi.tile(nkx::ui::tile_mode::columns); // side by side
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("A")).bounds.y == doctest::Approx(app.mdi.window(id("B")).bounds.y));
        CHECK(app.mdi.window(id("A")).bounds.x != doctest::Approx(app.mdi.window(id("B")).bounds.x));
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("show_changed tells a child its show changed by the area's rules or a command too (§29 review)") {
        menu_frames f;
        mdi_app app;
        two_children(f, app); // A below, B active
        app.mdi.maximize(id("B"));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("B")).show_changed); // a command
        f.run(move(590, 410), std::ref(app));
        CHECK_FALSE(app.mdi.window(id("B")).show_changed); // until the area next ends
        app.mdi.activate(id("A")); // maximization moves to A: B restored by the area's rules
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
        CHECK(app.mdi.window(id("A")).show_changed);
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(app.mdi.window(id("B")).show_changed);
    }
}

TEST_SUITE("ui::mdi") {
    TEST_CASE("insert loads a saved layout: states as they are, the maximized (else the last shown) one active, nothing "
              "moved, no events (§30.5)") {
        menu_frames f;
        mdi_app app;
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150), .show = nkx::ui::show_state::maximized});
        app.mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150)});
        app.mdi.insert(id("C"), {.bounds = nk_rect(30, 30, 200, 150), .show = nkx::ui::show_state::hidden});
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized); // not moved to B
        CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::normal);
        CHECK(app.mdi.active() == id("A")); // the maximized one (the area keeps it active), on top
        CHECK(app.mdi.order().back() == id("A"));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.order().back() == id("A"));
        CHECK(app.built.back() == "A"); // (drawn last: on top)
        CHECK_FALSE(app.mdi.window(id("A")).activated); // no event: a layout, not an activation
        CHECK_FALSE(app.mdi.window(id("B")).activated);
        CHECK_FALSE(app.mdi.window(id("A")).show_changed);
        CHECK(app.mdi.window(id("C")).show == nkx::ui::show_state::hidden);
    }

    TEST_CASE("insert without a maximized child: the last shown one active, no event (§30.5)") {
        menu_frames f;
        mdi_app app;
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150)});
        app.mdi.insert(id("C"), {.bounds = nk_rect(30, 30, 200, 150), .show = nkx::ui::show_state::hidden});
        CHECK(app.mdi.active() == id("B"));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.active() == id("B"));
        CHECK_FALSE(app.mdi.window(id("B")).activated);
    }

    TEST_CASE("insert takes the child's minimize policy: one minimized out of sight isn't made active; the area's "
              "first end settles without events (§31.7)") {
        for (const bool told : {true, false}) {
            CAPTURE(told);
            menu_frames f;
            mdi_app app;
            app.options.minimize = nkx::ui::on_minimize::hide;
            const nkx::ui::window_state minimized{.bounds = nk_rect(250, 10, 200, 150),
                                                  .show = nkx::ui::show_state::minimized};
            app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)}, nkx::ui::on_minimize::hide);
            if (told) {
                app.mdi.insert(id("B"), minimized, nkx::ui::on_minimize::hide);
                CHECK(app.mdi.active() == id("A"));
            } else {
                app.mdi.insert(id("B"), minimized); // (the default: collapse, shown)
                CHECK(app.mdi.active() == id("B"));
            }
            f.run(move(590, 410), std::ref(app));
            CHECK(app.mdi.active() == id("A"));
            for (const char* n : {"A", "B"}) {
                CAPTURE(n);
                CHECK_FALSE(app.mdi.window(id(n)).activated);
                CHECK_FALSE(app.mdi.window(id(n)).show_changed);
            }
            CHECK(app.mdi.window(id("B")).show == nkx::ui::show_state::minimized);
            // What comes after has its events
            app.mdi.restore(id("B"));
            f.run(move(590, 410), std::ref(app));
            CHECK(app.mdi.active() == id("B"));
            CHECK(app.mdi.window(id("B")).activated);
            CHECK(app.mdi.window(id("B")).show_changed);
        }
    }

    TEST_CASE("insert: a maximized child of the layout the application doesn't build passes its maximization on, "
              "without events (§31.7)") {
        menu_frames f;
        mdi_app app;
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150), .show = nkx::ui::show_state::maximized});
        app.skip = {"B"};
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::maximized);
        CHECK_FALSE(app.mdi.window(id("A")).show_changed);
        CHECK_FALSE(app.mdi.window(id("A")).activated);
    }

    TEST_CASE("insert: a hidden maximized child isn't made active, so no maximization moves from it (§31.7)") {
        menu_frames f;
        mdi_app app;
        nkx::ui::window_state b{.bounds = nk_rect(250, 10, 200, 150), .show = nkx::ui::show_state::hidden};
        b.restore_maximized = true;
        app.mdi.insert(id("B"), b);
        CHECK(app.mdi.active().empty());
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        f.run(move(590, 410), std::ref(app));
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.window(id("A")).show == nkx::ui::show_state::normal);
    }

    TEST_CASE("two children's menu bars without a group are their own: File opens in one, its item fires in it; a "
              "window's bar is its name's group (§31.4)") {
        menu_frames f;
        mdi_app app;
        std::map<std::string, int> chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent, app.parent_options) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&Window") { (void)nkx::ui::menu_item(ui, "&Tile"); }
                }
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const id c : app.mdi.order()) {
                        const std::string n = mdi_app::name_of(c);
                        nkx_ui_child(ui, c, {.title = n}) {
                            nkx_ui_menubar(ui) {
                                nkx_ui_menu(ui, "&File") {
                                    if (nkx::ui::menu_item(ui, "&Open")) {
                                        ++chosen[n];
                                    }
                                }
                            }
                        }
                    }
                }
            }
        };
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 30, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(300, 30, 200, 150)});
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        std::vector<struct nk_vec2> files;
        for (const auto& t : f.texts) {
            if (t.s == "File") {
                files.push_back(nk_vec2(t.x + 3, t.y + 3));
            }
        }
        REQUIRE(files.size() == 2);
        std::ranges::sort(files, {}, &nk_vec2::x);
        f.run(press_at(files[0]), body); // A's File
        f.run(release_at(files[0]), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        int opens = 0;
        for (const auto& t : f.texts) {
            opens += t.s == "Open" ? 1 : 0;
        }
        CHECK(opens == 1);
        const auto open_item = f.where("Open");
        REQUIRE(open_item.has_value());
        CHECK(open_item->x < files[1].x); // under A's
        f.run(press_at(*open_item), body);
        f.run(release_at(*open_item), body);
        f.run(move(0, 0), body);
        CHECK(chosen["A"] == 1);
        CHECK(chosen["B"] == 0);
        // The window's own bar: its name is the group
        nkx::ui::open_menu(*f.ui, "&Window", "P");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Window", "P"));
        CHECK(f.where("Tile").has_value());
    }

    TEST_CASE("icon views in children: only the active child's shows its selection as active; a press in the other "
              "focuses it through the keyboard's rules and activates the child (§31.5)") {
        class recorder final : public nkx::ui::widget_painter {
            public:
                mutable std::vector<nkx::ui::icon_item_view> items;
                void icon_item(const nkx::canvas&, const nkx::ui::icon_item_view& v,
                               const nkx::ui::resolved_theme&) const override {
                    items.push_back(v);
                }
        };
        menu_frames f;
        recorder painter;
        f.ui->set_widget_painter(&painter);
        mdi_app app;
        std::map<std::string, nkx::ui::icon_view_state> views;
        std::map<std::string, bool> active, focused;
        std::map<std::string, struct nk_rect> where;
        const std::vector<nkx::ui::icon_item> items{{.title = "x"}};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent, app.parent_options) {
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const id c : app.mdi.order()) {
                        const std::string n = mdi_app::name_of(c);
                        nkx_ui_child(ui, c, {.title = n}) {
                            nkx_row(ui, 100, 1) {
                                where[n] = nk_widget_bounds(ui.native());
                                painter.items.clear();
                                nkx::ui::icon_view(ui, "icons", views[n], items, where[n], {.cell = {80, 70}});
                                REQUIRE(painter.items.size() == 1);
                                active[n] = painter.items[0].active;
                                focused[n] = painter.items[0].focused;
                            }
                        }
                    }
                }
            }
        };
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)});
        app.mdi.insert(id("B"), {.bounds = nk_rect(300, 10, 200, 150)});
        views["A"].selected = 0;
        views["B"].selected = 0;
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        CHECK(app.mdi.active() == id("B"));
        CHECK(active["B"]);
        CHECK_FALSE(active["A"]);
        const struct nk_vec2 p = nk_vec2(where["A"].x + 40, where["A"].y + 20); // A's icon
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        f.run(at(p), body);
        CHECK(app.mdi.active() == id("A"));
        CHECK(active["A"]);
        CHECK(focused["A"]);
        CHECK_FALSE(active["B"]);
        f.ui->set_widget_painter(nullptr);
    }

    TEST_CASE("a window's own icon view beside its area is active only while the window's own controls have the "
              "keyboard (§31.5)") {
        class recorder final : public nkx::ui::widget_painter {
            public:
                mutable std::vector<nkx::ui::icon_item_view> items;
                void icon_item(const nkx::canvas&, const nkx::ui::icon_item_view& v,
                               const nkx::ui::resolved_theme&) const override {
                    items.push_back(v);
                }
        };
        menu_frames f;
        recorder painter;
        f.ui->set_widget_painter(&painter);
        nkx::ui::window_state parent{.bounds = nk_rect(0, 0, 600, 420)};
        nkx::ui::mdi_state mdi;
        mdi.insert(id("A"), {.bounds = nk_rect(5, 5, 200, 120)});
        nkx::ui::icon_view_state view;
        view.selected = 0;
        const std::vector<nkx::ui::icon_item> items{{.title = "x"}};
        bool active = false;
        struct nk_rect where{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_row(ui, 90, 1) {
                    where = nk_widget_bounds(ui.native());
                    painter.items.clear();
                    nkx::ui::icon_view(ui, "own", view, items, where, {.cell = {80, 70}});
                    active = !painter.items.empty() && painter.items[0].active;
                }
                nkx_ui_mdi(ui, "area", mdi) {
                    nkx_ui_child(ui, id("A")) {}
                }
            }
        };
        f.run(move(595, 415), body);
        f.run(move(595, 415), body);
        CHECK_FALSE(active); // (the child has the keyboard)
        const struct nk_vec2 p = nk_vec2(where.x + 40, where.y + 20);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        f.run(at(p), body);
        CHECK(active);
        CHECK(mdi.active() == id("A"));
        f.ui->set_widget_painter(nullptr);
    }

    TEST_CASE("child_outer_size: a child's frame around a client area, as the child is laid out (§32.6)") {
        // A look whose children's frames are thicker than its windows'
        struct look final : nkx::ui::window_painter {
            [[nodiscard]] nkx::ui::frame_layout lay_out(const nkx::ui::frame_view& v,
                                                         const nkx::ui::resolved_theme& t) const override {
                nkx::ui::frame_layout l = nkx::ui::window_painter::lay_out(v, t);
                if (v.kind == nkx::ui::frame_kind::child) {
                    l.client = l.client.inset(6);
                }
                return l;
            }
        } painter;
        menu_frames f;
        f.ui->set_window_painter(&painter);
        mdi_app app;
        app.options.buttons = nkx::ui::caption_buttons::minimize | nkx::ui::caption_buttons::maximize;
        const nkx::size outer = nkx::ui::child_outer_size(*f.ui, {200, 100}, app.options);
        CHECK(outer.w == doctest::Approx(nkx::ui::outer_size(*f.ui, {200, 100}, app.options).w + 12));
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, outer.w, outer.h)});
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        nkx::ui::frame_view v{};
        const nkx::ui::window_state& st = app.mdi.window(id("A"));
        v.bounds = nk_rect(0, 0, st.bounds.w, st.bounds.h);
        v.kind = nkx::ui::frame_kind::child;
        v.buttons = app.options.buttons;
        v.font = f.ctx.style.font;
        const nkx::ui::frame_layout l = painter.lay_out(v, f.ui->current_theme());
        CHECK(l.client.w == doctest::Approx(200));
        CHECK(l.client.h == doctest::Approx(100));
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("mdi_state::sync opens the children it doesn't know and forgets those the list lacks (§33.3)") {
        menu_frames f;
        mdi_app app; // (it builds the order: the children sync opens)
        const std::vector<id> two{id("A"), id("B")};
        app.mdi.sync(two);
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"A", "B"});
        const std::vector<id> one{id("B")};
        app.mdi.sync(one);
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B"});
        CHECK(app.mdi.find(id("A")) == nullptr); // (forgotten: built again, it is a new child)
    }

    TEST_CASE("mdi_state::sync in the area's scope: each against the state the one before leaves (§33.3)") {
        menu_frames f;
        mdi_app app;
        std::vector<std::vector<id>> lists;
        std::size_t during = 99;
        app.inside = [&](nkx::ui::context&) {
            for (const std::vector<id>& l : lists) {
                app.mdi.sync(l);
            }
            if (!lists.empty()) {
                during = app.mdi.order().size(); // (the order stays as it is while the area is built)
            }
            lists.clear();
        };
        lists = {{id("A")}, {id("B")}};
        f.run(move(590, 410), std::ref(app));
        CHECK(during == 0);
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B"}); // (the last list: A opened, then forgotten)
        CHECK(app.mdi.find(id("A")) == nullptr);
        app.mdi.window(id("B")).bounds = nk_rect(40, 30, 200, 150);
        lists = {{}, {id("B")}};
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B"}); // (forgotten, then a new child)
        CHECK(app.mdi.window(id("B")).bounds.x != doctest::Approx(40));
        lists = {{id("B")}, {id("B"), id("C")}};
        f.run(move(590, 410), std::ref(app));
        f.run(move(590, 410), std::ref(app));
        CHECK(app.order() == std::vector<std::string>{"B", "C"});
    }

    TEST_CASE("a maximized child's system box in the bar: Left from the first title reaches it, then the window's "
              "(the system boxes first, whichever was declared first: §33.1)") {
        menu_frames f;
        mdi_app app;
        app.parent_options = {.system_box = true, .menu_bar = true, .padding = nkx::size(0, 0)};
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150), .show = nkx::ui::show_state::maximized});
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent, app.parent_options) {
                nkx_ui_menubar(ui, nkx::ui::mdi_menubar(app.mdi, {})) { // (declared before the child's box)
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const id c : app.mdi.order()) {
                        nkx_ui_child(ui, c, {.title = "Alpha",
                                             .buttons = nkx::ui::caption_buttons::close |
                                                        nkx::ui::caption_buttons::maximize,
                                             .system_box = true}) {}
                    }
                }
            }
        };
        const auto frames = [&] {
            f.run(move(590, 410), body);
            f.run(move(590, 410), body);
        };
        frames();
        nkx::ui::open_menu(*f.ui, "&File", "P");
        frames();
        REQUIRE(f.where("Open").has_value());
        f.ui->key_event(nkx::ui::key::left);
        frames();
        CHECK_FALSE(f.where("Open").has_value());
        CHECK(f.where("Next").has_value()); // (the child's: Ctrl+F6)
        f.ui->key_event(nkx::ui::key::left);
        frames();
        CHECK_FALSE(f.where("Next").has_value());
        CHECK(f.where("Close").has_value()); // (the window's)
    }

    TEST_CASE("mdi_window_list: the children numbered in the order made, the active one checked; choosing one "
              "activates it, an icon restored (§33.3)") {
        menu_frames f;
        mdi_app app;
        app.options.minimize = nkx::ui::on_minimize::icon;
        app.options.title = "";
        app.mdi.insert(id("A"), {.bounds = nk_rect(10, 10, 200, 150)}, nkx::ui::on_minimize::icon);
        app.mdi.insert(id("B"), {.bounds = nk_rect(250, 10, 200, 150)}, nkx::ui::on_minimize::icon);
        app.mdi.insert(id("C"), {.bounds = nk_rect(30, 30, 200, 150), .show = nkx::ui::show_state::minimized},
                       nkx::ui::on_minimize::icon);
        std::map<std::string, std::string> titles{{"A", "Alpha"}, {"B", "Beta"}, {"C", "Gamma"}};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", app.parent, app.parent_options) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&Window") {
                        (void)nkx::ui::menu_item(ui, "&Cascade");
                        nkx::ui::mdi_window_list(ui, app.mdi);
                    }
                }
                nkx_ui_mdi(ui, "area", app.mdi) {
                    for (const id c : app.mdi.order()) {
                        const std::string n = mdi_app::name_of(c);
                        nkx_ui_child(ui, c, {.title = titles[n], .minimize = nkx::ui::on_minimize::icon}) {}
                    }
                }
            }
        };
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        nkx::ui::open_menu(*f.ui, "&Window", "P");
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        REQUIRE(f.where("1 Alpha").has_value());
        REQUIRE(f.where("2 Beta").has_value());
        REQUIRE(f.where("3 Gamma").has_value());
        CHECK(app.mdi.active() == id("C")); // (the icon inserted last)
        const auto choose = [&](const std::string& text) {
            const struct nk_vec2 p = *f.where(text);
            f.run(at(p), body);
            f.run(press_at(p), body);
            f.run(release_at(p), body);
            f.run(move(590, 410), body);
        };
        choose("1 Alpha");
        CHECK(app.mdi.active() == id("A"));
        CHECK(app.mdi.window(id("C")).show == nkx::ui::show_state::minimized);
        nkx::ui::open_menu(*f.ui, "&Window", "P");
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        choose("3 Gamma");
        CHECK(app.mdi.active() == id("C"));
        CHECK(app.mdi.window(id("C")).show == nkx::ui::show_state::normal);
    }

    TEST_CASE("mdi_window_list: after a separator, nine children at most, only the active one checked, a closed one "
              "left out (§33.3)") {
        // The default menu painter, recording the items it draws (their labels copied: they live only in the frame)
        struct item {
            std::string label;
            nkx::ui::menu_item_kind kind;
            bool checked;
        };
        class recorder final : public nkx::ui::menu_painter {
            public:
                mutable std::vector<item> items;
                [[nodiscard]] nkx::ui::menu_metrics metrics(const nkx::ui::resolved_theme& t,
                                                            nkx::font_ref font) const override {
                    return nkx::ui::default_menu_painter().metrics(t, font);
                }
                void popup(const nkx::canvas& c, const nkx::ui::menu_popup_view& v, const nkx::ui::menu_metrics& m,
                           const nkx::ui::resolved_theme& t) const override {
                    items.clear();
                    for (const nkx::ui::menu_item_view& i : v.items) {
                        items.push_back({std::string(i.label), i.kind, i.checked});
                    }
                    nkx::ui::default_menu_painter().popup(c, v, m, t);
                }
                void bar_title(const nkx::canvas& c, const nkx::ui::menu_title_view& v,
                               const nkx::ui::menu_metrics& m, const nkx::ui::resolved_theme& t) const override {
                    nkx::ui::default_menu_painter().bar_title(c, v, m, t);
                }
        } painter;
        menu_frames f;
        f.ui->set_menu_painter(&painter);
        nkx::ui::window_state parent{.bounds = nk_rect(0, 0, 600, 420)};
        nkx::ui::mdi_state mdi;
        std::vector<std::string> names;
        for (int i = 0; i < 11; ++i) {
            names.push_back(i == 1 ? "K&1" : "K" + std::to_string(i)); // (an `&` in a title: shown as written)
            mdi.insert(id(names.back()), {.bounds = nk_rect(10.0f * static_cast<float>(i), 10, 200, 150)});
        }
        mdi.close(id("K0"));
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "P", parent, {.padding = nkx::size(0, 0)}) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&Window") {
                        (void)nkx::ui::menu_item(ui, "&Cascade");
                        nkx::ui::mdi_window_list(ui, mdi);
                    }
                }
                nkx_ui_mdi(ui, "area", mdi) {
                    for (const id c : mdi.order()) {
                        const auto n = std::ranges::find_if(names, [&](const std::string& k) { return id(k) == c; });
                        nkx_ui_child(ui, c, {.title = *n}) {}
                    }
                }
            }
        };
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        nkx::ui::open_menu(*f.ui, "&Window", "P");
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        f.ui->set_menu_painter(nullptr);
        REQUIRE(painter.items.size() == 11); // Cascade, the separator, nine children
        CHECK(painter.items[0].label == "&Cascade");
        CHECK(painter.items[1].kind == nkx::ui::menu_item_kind::separator);
        CHECK(painter.items[2].label == "&1 K&&1"); // (K0 closed)
        CHECK(painter.items[10].label == "&9 K9"); // (K10: the tenth, not listed)
        CHECK(mdi.active() == id("K10"));
        for (std::size_t i = 2; i < painter.items.size(); ++i) {
            CHECK_FALSE(painter.items[i].checked); // (the active one is past the nine)
        }
        mdi.activate(id("K3"));
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        nkx::ui::open_menu(*f.ui, "&Window", "P");
        f.ui->set_menu_painter(&painter);
        f.run(move(590, 410), body);
        f.run(move(590, 410), body);
        f.ui->set_menu_painter(nullptr);
        REQUIRE(painter.items.size() == 11);
        for (std::size_t i = 2; i < painter.items.size(); ++i) {
            CHECK(painter.items[i].checked == (painter.items[i].label == "&3 K3"));
        }
    }

    TEST_CASE("a child's menu_command is an event: reset when the child is next built (§33.1)") {
        menu_frames f;
        mdi_app app;
        app.mdi.open(id("A"));
        f.run(move(590, 410), std::ref(app));
        app.mdi.window(id("A")).menu_command = 7;
        f.run(move(590, 410), std::ref(app));
        CHECK_FALSE(app.mdi.window(id("A")).menu_command.has_value());
    }
}
