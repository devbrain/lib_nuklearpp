/**
 * @file test_ui_window.cc
 * @brief Unit tests for framed windows: moving, sizing, caption buttons, minimize and maximize, activation
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using nkx::ui::caption_buttons;
using nkx::ui::show_state;

namespace {
    /// Where the default painter puts a frame's parts
    nkx::ui::frame_layout layout_of(menu_frames& f, struct nk_rect bounds, const nkx::ui::window_options& o = {},
                                     bool maximized = false) {
        nkx::ui::frame_view v{};
        v.bounds = bounds;
        v.kind = o.kind;
        v.buttons = o.buttons;
        v.system_box = o.system_box;
        v.sizable = o.sizable && !maximized;
        v.maximized = maximized;
        v.font = f.ctx.style.font;
        return nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
    }

    struct nk_vec2 center(const struct nk_rect& r) {
        return nk_vec2(r.x + r.w / 2, r.y + r.h / 2);
    }

    /// One framed window with a button in it
    struct one_window {
        nkx::ui::window_state state;
        nkx::ui::window_options options;
        bool built = false;
        bool clicked = false;
        struct nk_rect button_bounds{};

        void operator()(nkx::ui::context& ui) {
            built = false;
            clicked = false;
            nkx_ui_window(ui, "W", state, options) {
                built = true;
                nkx_row(ui, 24, 1) {
                    button_bounds = nk_widget_bounds(ui.native());
                    clicked = nk_button_label(ui.native(), "Go") != 0;
                }
            }
        }
    };

    /// A press, a move, and a release: a drag from `a` to `b`
    template<typename Body>
    void drag(menu_frames& f, struct nk_vec2 a, struct nk_vec2 b, Body& body) {
        f.run(at(a), std::ref(body));
        f.run(press_at(a), std::ref(body));
        f.run(at(b), std::ref(body));
        f.run(release_at(b), std::ref(body));
    }
}

namespace {
    /// The default painter, recording the views it frames
    class view_recorder final : public nkx::ui::window_painter {
        public:
            mutable std::vector<nkx::ui::frame_view> views;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override {
                views.push_back(v);
                nkx::ui::default_window_painter().frame(c, v, l, t);
            }
    };
}

TEST_SUITE("ui::window") {
    TEST_CASE("a window's icon reaches its painter") {
        menu_frames f;
        view_recorder painter;
        f.ui->set_window_painter(&painter);
        one_window w;
        w.options.system_box = true;
        w.options.icon = nk_image_id(42);
        f.run(move(0, 0), std::ref(w));
        REQUIRE_FALSE(painter.views.empty());
        REQUIRE(painter.views.back().icon != nullptr);
        CHECK(painter.views.back().icon->handle.id == 42);
        painter.views.clear();
        w.options.icon.reset();
        f.run(move(0, 0), std::ref(w));
        REQUIRE_FALSE(painter.views.empty());
        CHECK(painter.views.back().icon == nullptr);
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("the caption drags the window; the content is laid out in the client area") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        f.run(move(0, 0), std::ref(w));
        CHECK(w.built);
        const nkx::ui::frame_layout l = layout_of(f, w.state.bounds, w.options);
        CHECK(w.button_bounds.y >= l.client.y);
        CHECK(w.button_bounds.x >= l.client.x);

        const struct nk_vec2 grab = center(l.title);
        drag(f, grab, nk_vec2(grab.x + 30, grab.y + 20), w);
        CHECK(w.state.bounds.x == doctest::Approx(130));
        CHECK(w.state.bounds.y == doctest::Approx(120));
        CHECK(w.state.bounds.w == doctest::Approx(200));
    }

    TEST_CASE("an outline move moves the window on release only") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.options.move = nkx::ui::move_mode::outline;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        f.run(press_at(grab), std::ref(w));
        f.run(at(nk_vec2(grab.x + 40, grab.y)), std::ref(w));
        CHECK(w.state.bounds.x == doctest::Approx(100));
        f.run(release_at(nk_vec2(grab.x + 40, grab.y)), std::ref(w));
        CHECK(w.state.bounds.x == doctest::Approx(140));
    }

    TEST_CASE("a caption button acts on release over it, not on release elsewhere") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 close = center(layout_of(f, w.state.bounds, w.options).close);
        f.run(at(close), std::ref(w));
        f.run(press_at(close), std::ref(w));
        CHECK_FALSE(w.state.closed);
        f.run(at(nk_vec2(close.x - 60, close.y + 60)), std::ref(w));
        f.run(release_at(nk_vec2(close.x - 60, close.y + 60)), std::ref(w));
        CHECK_FALSE(w.state.closed);
        CHECK(w.state.bounds.x == doctest::Approx(50)); // a button press doesn't drag

        f.run(press_at(close), std::ref(w));
        f.run(release_at(close), std::ref(w));
        CHECK(w.state.closed);
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.state.closed); // an event lasts one frame
    }

    TEST_CASE("sizable windows size from a corner, within their minimum size") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.options.sizable = true;
        w.options.min_size = nk_vec2(120, 80);
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 corner{50 + 200 - 2, 50 + 150 - 2};
        f.run(at(corner), std::ref(w));
        CHECK(nkx::ui::cursor_hint(*f.ui) == nkx::ui::cursor_shape::size_nwse);
        drag(f, corner, nk_vec2(corner.x + 40, corner.y + 30), w);
        CHECK(w.state.bounds.w == doctest::Approx(240));
        CHECK(w.state.bounds.h == doctest::Approx(180));

        const struct nk_vec2 left{51, 50 + 90};
        drag(f, left, nk_vec2(left.x + 500, left.y), w); // past the minimum: the right edge stays
        CHECK(w.state.bounds.w == doctest::Approx(120));
        CHECK(w.state.bounds.x + w.state.bounds.w == doctest::Approx(290));
    }

    TEST_CASE("minimize collapses to the caption (the body isn't built) and restores") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.options.buttons = caption_buttons::close | caption_buttons::minimize;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 min = center(layout_of(f, w.state.bounds, w.options).minimize);
        f.run(press_at(min), std::ref(w));
        f.run(release_at(min), std::ref(w));
        CHECK(w.state.minimize_requested);
        CHECK(w.state.show_changed); // (§29.5)
        CHECK(w.state.show == show_state::minimized);
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.state.show_changed); // one frame
        CHECK_FALSE(w.built);
        CHECK(nk_window_find(&f.ctx, "W")->bounds.h < 40);
        f.run(press_at(min), std::ref(w));
        f.run(release_at(min), std::ref(w));
        CHECK(w.state.show_changed);
        CHECK_FALSE(w.state.minimize_requested); // the button restored it
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.show == show_state::normal);
        CHECK(w.built);
    }

    TEST_CASE("on_minimize::report leaves the window to the application; a hidden window keeps its state") {
        menu_frames f;
        nkx::ui::window_state state;
        state.bounds = nk_rect(50, 50, 200, 150);
        int* kept = nullptr;
        auto body = [&](nkx::ui::context& ui) {
            kept = nullptr;
            nkx_ui_window(ui, "W", state, {.buttons = caption_buttons::minimize, .minimize = nkx::ui::on_minimize::report}) {
                kept = &ui.state<int>("n");
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(kept != nullptr);
        *kept = 7;
        const struct nk_vec2 min = center(layout_of(f, state.bounds, {.buttons = caption_buttons::minimize}).minimize);
        f.run(press_at(min), body);
        f.run(release_at(min), body);
        CHECK(state.minimize_requested);
        CHECK_FALSE(state.show_changed); // the application's to do
        CHECK(state.show == show_state::normal);
        state.show = show_state::minimized; // the application shows an icon instead
        for (int i = 0; i < 3; ++i) {
            f.run(move(0, 0), body);
            CHECK(kept == nullptr);
        }
        state.show = show_state::normal;
        f.run(move(0, 0), body);
        REQUIRE(kept != nullptr);
        CHECK(*kept == 7);
    }

    TEST_CASE("maximize fills the viewport; a double click on the caption restores") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.options.buttons = caption_buttons::close | caption_buttons::maximize;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 max = center(layout_of(f, w.state.bounds, w.options).maximize);
        f.run(press_at(max), std::ref(w));
        f.run(release_at(max), std::ref(w));
        CHECK(w.state.show == show_state::maximized);
        f.run(move(0, 0), std::ref(w));
        const struct nk_window* win = nk_window_find(&f.ctx, "W");
        CHECK(win->bounds.w == doctest::Approx(640));
        CHECK(win->bounds.h == doctest::Approx(480));

        const struct nk_vec2 cap = center(layout_of(f, nk_rect(0, 0, 640, 480), w.options, true).title);
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(cap.x), static_cast<int>(cap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
        }, std::ref(w));
        f.run(release_at(cap), std::ref(w));
        CHECK(w.state.show == show_state::normal);
        CHECK(w.state.bounds.w == doctest::Approx(200)); // the restored bounds were kept
    }

    TEST_CASE("the caption stays reachable: a move keeps it in the viewport") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        drag(f, grab, nk_vec2(grab.x - 600, grab.y - 300), w);
        CHECK(w.state.bounds.x == doctest::Approx(24 - 200)); // keep_visible: 24 pixels
        CHECK(w.state.bounds.y == doctest::Approx(0));
    }

    TEST_CASE("snapping to the viewport's edges") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.options.snap = 8;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        drag(f, grab, nk_vec2(grab.x - 94, grab.y), w); // to x = 6: snaps to 0
        CHECK(w.state.bounds.x == doctest::Approx(0));
    }

    TEST_CASE("a press activates a window and brings it forward; a covered caption doesn't drag") {
        menu_frames f;
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        b.bounds = nk_rect(100, 0, 200, 150); // over A's caption's right half
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_window(ui, "B", b) {}
        };
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "B")); // the last one opened
        const struct nk_vec2 covered{150, 10};
        drag(f, covered, nk_vec2(covered.x, covered.y + 50), body);
        CHECK(a.bounds.y == doctest::Approx(0));
        CHECK(b.bounds.y == doctest::Approx(50)); // B's caption was under the mouse

        const struct nk_vec2 own{20, 60}; // A's client area, uncovered
        f.run(at(own), body);
        f.run(press_at(own), body);
        CHECK(a.activated);
        f.run(release_at(own), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK_FALSE(nkx::ui::is_window_active(*f.ui, "B"));
    }

    TEST_CASE("Alt+F4 closes the active window; the client area's widgets get the mouse") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 go = center(w.button_bounds);
        f.run(at(go), std::ref(w));
        f.run(press_at(go), std::ref(w));
        f.run(release_at(go), std::ref(w));
        CHECK(w.clicked);
        f.ui->key_event(nkx::ui::key::f4, true, {.alt = true});
        f.ui->key_event(nkx::ui::key::f4, false, {.alt = true});
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.closed);
    }

    TEST_CASE("Alt+F4 in the frame a press activates a window closes that window (§27 step 1 review)") {
        menu_frames f;
        nkx::ui::window_state a, b;
        b.bounds = nk_rect(0, 0, 200, 150);
        a.bounds = nk_rect(300, 0, 200, 150);
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "B", b) {} // built before the active one
            nkx_ui_window(ui, "A", a) {}
        };
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "A"));
        const struct nk_vec2 caption = center(layout_of(f, b.bounds).title);
        f.run(at(caption), body);
        f.ui->key_event(nkx::ui::key::f4, true, {.alt = true});
        f.ui->key_event(nkx::ui::key::f4, false, {.alt = true});
        f.run(press_at(caption), body);
        CHECK(b.closed);
        CHECK_FALSE(a.closed);
    }

    TEST_CASE("a modal during a caption drag cancels it: the window goes back (§27.9)") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 30, grab.y)), body);
        REQUIRE(w.state.bounds.x == doctest::Approx(130));
        open = true;
        f.run(at(nk_vec2(grab.x + 40, grab.y)), body);
        f.run(at(nk_vec2(grab.x + 50, grab.y)), body);
        CHECK(w.state.bounds.x == doctest::Approx(100));
    }

    TEST_CASE("moving a collapsed window keeps its height for when it is restored") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.state.show = show_state::minimized; // collapsed to its caption
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        drag(f, grab, nk_vec2(grab.x + 30, grab.y + 20), w);
        CHECK(w.state.bounds.x == doctest::Approx(130));
        CHECK(w.state.bounds.h == doctest::Approx(150));
    }

    TEST_CASE("a double click on the caption maximizes; the body moved under the mouse doesn't take that press") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state state;
        state.bounds = nk_rect(100, 150, 200, 150);
        bool clicked = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "W", state, {.buttons = caption_buttons::maximize}) {
                nkx_row(ui, 400, 1) {
                    clicked = nk_button_label(ui.native(), "Big") != 0 || clicked;
                }
            }
        };
        f.run(move(0, 0), body);
        const struct nk_vec2 cap = center(layout_of(f, state.bounds, {.buttons = caption_buttons::maximize}).title);
        f.run(at(cap), body);
        f.run(press_at(cap), body);
        f.run(release_at(cap), body);
        const auto double_press = [&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(cap.x), static_cast<int>(cap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
        };
        f.run(double_press, body);
        f.run(release_at(cap), body);
        f.run(at(cap), body);
        CHECK(state.show == show_state::maximized);
        CHECK_FALSE(clicked);
    }

    TEST_CASE("a top-level frame takes no press outside its bounds, wherever its painter puts a button") {
        menu_frames f;
        struct outside final : nkx::ui::window_painter {
            [[nodiscard]] nkx::ui::frame_layout lay_out(const nkx::ui::frame_view& v,
                                                         const nkx::ui::resolved_theme& t) const override {
                nkx::ui::frame_layout l = nkx::ui::window_painter::lay_out(v, t);
                l.close = nkx::rect(v.bounds.x + v.bounds.w + 2, v.bounds.y, 16, 16); // (beside it)
                return l;
            }
        } painter;
        f.ui->set_window_painter(&painter);
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 p = nk_vec2(50 + 200 + 8, 58);
        f.run(at(p), std::ref(w));
        f.run(press_at(p), std::ref(w));
        f.run(release_at(p), std::ref(w));
        CHECK_FALSE(w.state.closed);
        f.ui->set_window_painter(nullptr);
    }

    TEST_CASE("outer_size is the painter's frame around a client size") {
        menu_frames f;
        f.run(move(0, 0), [](nkx::ui::context&) {});
        const nkx::ui::window_options o{.buttons = caption_buttons::close};
        const struct nk_vec2 outer = nkx::ui::outer_size(*f.ui, nk_vec2(100, 60), o);
        const nkx::ui::frame_layout l = layout_of(f, nk_rect(0, 0, outer.x, outer.y), o);
        CHECK(l.client.w == doctest::Approx(100));
        CHECK(l.client.h == doctest::Approx(60));
    }

    TEST_CASE("the system menu: Maximize, then Restore") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.options.buttons = caption_buttons::close | caption_buttons::maximize;
        w.options.system_box = true;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 box = center(layout_of(f, w.state.bounds, w.options).system_box);
        f.run(at(box), std::ref(w));
        f.run(press_at(box), std::ref(w));
        f.run(release_at(box), std::ref(w));
        f.run(move(box.x, box.y), std::ref(w));
        const auto item = f.where("Maximize");
        REQUIRE(item.has_value());
        f.run(at(*item), std::ref(w));
        f.run(press_at(*item), std::ref(w));
        f.run(release_at(*item), std::ref(w));
        CHECK(w.state.show == show_state::maximized);
    }
}

TEST_SUITE("ui::window") {
    TEST_CASE("a modal moves by its caption, by an outline") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        bool open = true;
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {200, 100}, .title = "D", .closable = true, .movable = true,
                                          .system_box = true, .move = nkx::ui::move_mode::outline,
                                          .position = nk_vec2(100, 100)}) {}
        };
        f.run(move(0, 0), body);
        const struct nk_window* w = nk_window_find(&f.ctx, "D");
        REQUIRE(w != nullptr);
        CHECK(w->bounds.x == doctest::Approx(100));
        const struct nk_vec2 grab{200, 108};
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 40, grab.y - 50)), body);
        CHECK(nk_window_find(&f.ctx, "D")->bounds.x == doctest::Approx(100));
        f.run(release_at(nk_vec2(grab.x + 40, grab.y - 50)), body);
        f.run(move(0, 0), body);
        CHECK(nk_window_find(&f.ctx, "D")->bounds.x == doctest::Approx(140));
        CHECK(nk_window_find(&f.ctx, "D")->bounds.y == doctest::Approx(50));
        CHECK(open);
    }

    TEST_CASE("a bar stays above framed windows; pressing it leaves the active window active") {
        menu_frames f;
        nkx::ui::window_state a;
        a.bounds = nk_rect(0, 0, 200, 150);
        bool bar_clicked = false;
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_bar(ui, "Bar", nk_rect(0, 170, 300, 30)) {
                nkx_row(ui, 20, 1) { bar_clicked = nk_button_label(ui.native(), "B") != 0 || bar_clicked; }
            }
        };
        const auto bar_on_top = [&] { return f.ctx.end == nk_window_find(&f.ctx, "Bar"); };
        f.run(move(0, 0), body);
        CHECK(bar_on_top());
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        // A dragged over the bar stays under it
        drag(f, nk_vec2(100, 8), nk_vec2(100, 108), body);
        CHECK(a.bounds.y == doctest::Approx(100));
        CHECK(bar_on_top());
        // The bar's button works; A stays active, Nuklear's input focus too
        const struct nk_vec2 b{20, 185};
        f.run(at(b), body);
        f.run(press_at(b), body);
        f.run(release_at(b), body);
        f.run(move(0, 0), body);
        CHECK(bar_clicked);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK(f.ctx.active == nk_window_find(&f.ctx, "A"));
        CHECK(bar_on_top());
    }

    TEST_CASE("the active window under a bar takes the mouse; an activating bar takes activation") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(0, 0, 200, 150);
        nkx::ui::bar_options o{};
        auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_bar(ui, "Bar", nk_rect(150, 0, 100, 150), o) {} // over the window's right part
        };
        f.run(move(0, 0), body);
        const struct nk_vec2 go = center(w.button_bounds);
        REQUIRE(go.x < 150);
        f.run(at(go), body);
        f.run(press_at(go), body);
        f.run(release_at(go), body);
        CHECK(w.clicked);

        o.activates = true;
        f.run(move(0, 0), body);
        f.run(at(nk_vec2(200, 100)), body);
        f.run(press_at(nk_vec2(200, 100)), body);
        f.run(release_at(nk_vec2(200, 100)), body);
        CHECK_FALSE(nkx::ui::is_window_active(*f.ui, "W"));
    }

    TEST_CASE("an on-top framed window stays above a window activated later; on-top windows keep their order") {
        menu_frames f;
        nkx::ui::window_state a, palette, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        palette.bounds = nk_rect(150, 0, 100, 100);
        b.bounds = nk_rect(300, 0, 100, 100);
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "Palette", palette, {.on_top = true}) {}
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_bar(ui, "Bar", nk_rect(0, 170, 300, 30)) {}
            nkx_ui_window(ui, "B", b) {}
        };
        f.run(move(0, 0), body);
        f.run(at(nk_vec2(20, 60)), body);
        f.run(press_at(nk_vec2(20, 60)), body); // A's client area
        f.run(release_at(nk_vec2(20, 60)), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        // Bottom to top: B, A (normal), then the palette and the bar, in the order shown
        CHECK(f.ctx.end == nk_window_find(&f.ctx, "Bar"));
        CHECK(f.ctx.end->prev == nk_window_find(&f.ctx, "Palette"));
        CHECK(f.ctx.end->prev->prev == nk_window_find(&f.ctx, "A"));
    }

    TEST_CASE("modals and popups go above bars") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        bool open = true;
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_bar(ui, "Bar", nk_rect(0, 0, 640, 480)) {}
            nkx_ui_popup(ui, "pop", nk_vec2(50, 50)) {}
            nkx_ui_dialog(ui, "D", open, {.size = {200, 100}, .title = "D", .position = nk_vec2(100, 100)}) {}
        };
        f.run(move(0, 0), body);
        nkx::ui::open_popup(*f.ui, "pop", nk_rect(20, 20, 50, 20));
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.ctx.end == nk_window_find(&f.ctx, "##nkx.popup.pop"));
        CHECK(f.ctx.end->prev == nk_window_find(&f.ctx, "D"));
        CHECK(f.ctx.end->prev->prev == nk_window_find(&f.ctx, "Bar"));
    }

    TEST_CASE("hiding the active window under a bar keeps Nuklear's window list whole") {
        for (const bool another_after : {true, false}) {
            CAPTURE(another_after);
            menu_frames f;
            nkx::ui::window_state a, b;
            a.bounds = nk_rect(0, 0, 200, 150);
            b.bounds = nk_rect(250, 0, 200, 150);
            auto body = [&](nkx::ui::context& ui) {
                if (!another_after) {
                    nkx_ui_window(ui, "B", b) {}
                }
                nkx_ui_window(ui, "A", a, {.minimize = nkx::ui::on_minimize::hide}) {}
                if (another_after) {
                    nkx_ui_window(ui, "B", b) {}
                }
                nkx_ui_bar(ui, "Bar", nk_rect(0, 170, 500, 30)) {}
            };
            f.run(move(0, 0), body);
            nkx::ui::activate_window(*f.ui, "A");
            f.run(move(0, 0), body);
            REQUIRE(nkx::ui::is_window_active(*f.ui, "A"));
            a.show = show_state::hidden; // as a taskbar's button minimizes it
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
            // Every window still listed, linked both ways, ending at the bar
            int n = 0;
            const struct nk_window* last = nullptr;
            for (const struct nk_window* w = f.ctx.begin; w != nullptr; w = w->next) {
                CHECK(w->prev == last);
                last = w;
                ++n;
            }
            CHECK(n == static_cast<int>(f.ctx.count));
            CHECK(f.ctx.end == last);
            CHECK(last == nk_window_find(&f.ctx, "Bar"));
            REQUIRE(nk_window_find(&f.ctx, "A") != nullptr); // kept, hidden, with its state
            CHECK(f.ctx.active != nk_window_find(&f.ctx, "A"));
            a.show = show_state::normal;
            f.run(move(0, 0), body); // shown, then activated (as a taskbar restores a window)
            nkx::ui::activate_window(*f.ui, "A");
            f.run(move(0, 0), body);
            CHECK(nkx::ui::is_window_active(*f.ui, "A"));
            CHECK(f.ctx.end == nk_window_find(&f.ctx, "Bar"));
        }
    }

    TEST_CASE("a click on a bar doesn't reach the active window's widgets under it") {
        menu_frames f;
        nkx::ui::window_state a;
        a.bounds = nk_rect(0, 0, 200, 150);
        bool under = false, bar = false;
        struct nk_rect button{};
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {
                nkx_row(ui, 24, 1) {
                    button = nk_widget_bounds(ui.native());
                    under = nk_button_label(ui.native(), "Under") != 0 || under;
                }
            }
            nkx_ui_bar(ui, "Bar", nk_rect(150, 0, 100, 150)) { // over the button's right end
                nkx_row(ui, 140, 1) { bar = nk_button_label(ui.native(), "Bar") != 0 || bar; }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 p = nk_vec2(170, button.y + button.h / 2);
        REQUIRE(button.x + button.w > 170);
        f.run(at(p), body);
        f.run(press_at(p), body);
        f.run(release_at(p), body);
        CHECK(bar);
        CHECK_FALSE(under);
        // Its uncovered part still works
        const struct nk_vec2 q = nk_vec2(button.x + 10, p.y);
        f.run(at(q), body);
        f.run(press_at(q), body);
        f.run(release_at(q), body);
        CHECK(under);
    }

    TEST_CASE("a bar not kept on top, pressed, leaves the active window taking input") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(0, 0, 200, 150);
        auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_bar(ui, "Strip", nk_rect(0, 170, 300, 30), {.on_top = false, .activates = false, .input = true}) {}
        };
        f.run(move(0, 0), body);
        f.run(at(nk_vec2(250, 185)), body);
        f.run(press_at(nk_vec2(250, 185)), body);
        f.run(release_at(nk_vec2(250, 185)), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "W"));
        f.run(at(center(w.button_bounds)), body);
        CHECK((nk_window_find(&f.ctx, "W")->flags & NK_WINDOW_ROM) == 0); // not read-only before it's clicked
        const struct nk_vec2 go = center(w.button_bounds);
        f.run(at(go), body);
        f.run(press_at(go), body);
        f.run(release_at(go), body);
        CHECK(w.clicked);
    }

    TEST_CASE("the toolkit leaves Nuklear's style stacks to the caller: nearly full stacks keep their entries (§19.1)") {
        ui_test::menu_frames f;
        nkx::ui::window_state state;
        std::string text = "x";
        const std::vector<std::string> items{"a", "b"};
        bool open = false; // a dialog last (it is modal)
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", state, {.title = "F", .move = nkx::ui::move_mode::outline}) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
                nkx_ui_toolbar(ui) { (void)nkx::ui::tool_button(ui, "Bold", {.checked = true}); }
                nkx_row(ui, 28, 1) { nkx::ui::edit_combo(ui, "open", text, items); }
            }
            nkx_ui_dialog(ui, "D", open, {.size = {120, 80}, .position = nk_vec2(400, 300)}) {}
        };
        // The caller's own pushes fill each of Nuklear's stacks: any toolkit push would overflow them
        const int vectors = NK_VECTOR_STACK_SIZE, item_slots = NK_STYLE_ITEM_STACK_SIZE;
        const int floats = NK_FLOAT_STACK_SIZE;
        for (int i = 0; i < vectors; ++i) {
            REQUIRE(nk_style_push_vec2(&f.ctx, &f.ctx.style.window.spacing, nk_vec2(1, 0)) != 0);
        }
        for (int i = 0; i < item_slots; ++i) {
            REQUIRE(nk_style_push_style_item(&f.ctx, &f.ctx.style.window.fixed_background,
                                             f.ctx.style.window.fixed_background) != 0);
        }
        for (int i = 0; i < floats; ++i) {
            REQUIRE(nk_style_push_float(&f.ctx, &f.ctx.style.window.border, 1.0f) != 0);
        }
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const auto title = f.where("File");
        REQUIRE(title.has_value());
        f.run(ui_test::press(title->x, title->y), body); // the menu open: the popup layer's windows too
        f.run(ui_test::release(title->x, title->y), body);
        f.run(ui_test::move(title->x, title->y + 30), body);
        CHECK(f.where("Open").has_value());
        f.ui->key_escape(); // the menu closed, the window's caption dragged by an outline
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        const struct nk_rect before = state.bounds;
        const struct nk_vec2 caption = nk_vec2(state.bounds.x + 60, state.bounds.y + 8);
        f.run(ui_test::at(caption), body);
        f.run(ui_test::press_at(caption), body);
        f.run(ui_test::at(nk_vec2(caption.x + 40, caption.y + 30)), body);
        f.run(ui_test::release_at(nk_vec2(caption.x + 40, caption.y + 30)), body);
        CHECK(state.bounds.x == doctest::Approx(before.x + 40)); // the outline move ran
        CHECK(state.bounds.y == doctest::Approx(before.y + 30));
        open = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.ui->wants_escape()); // the dialog is up
        CHECK(f.ctx.stacks.vectors.head == vectors);
        CHECK(f.ctx.stacks.style_items.head == item_slots);
        CHECK(f.ctx.stacks.floats.head == floats);
        for (int i = 0; i < vectors; ++i) nk_style_pop_vec2(&f.ctx);
        for (int i = 0; i < item_slots; ++i) nk_style_pop_style_item(&f.ctx);
        for (int i = 0; i < floats; ++i) nk_style_pop_float(&f.ctx);
    }

    TEST_CASE("a keyboard move is cancelled when a modal comes up over its window (§21.5)") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        nkx::ui::begin_keyboard_move(*f.ui, "W");
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), body);
        REQUIRE(w.state.bounds.x == doctest::Approx(108)); // moving
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), body);
        CHECK(w.state.bounds.x == doctest::Approx(100)); // cancelled: back where it started
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), body);
        CHECK(w.state.bounds.x == doctest::Approx(100)); // and stays ended
    }

    TEST_CASE("Escape goes to a modal that came up over a keyboard move, not to the move (§21.5)") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        bool open = false;
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        nkx::ui::begin_keyboard_move(*f.ui, "W");
        f.run(move(0, 0), body);
        open = true;
        f.run(move(0, 0), body); // the modal's first frame
        f.ui->key_event(nkx::ui::key::escape, true); // the next, with no idle frame between
        f.ui->key_event(nkx::ui::key::escape, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(open); // Escape closed the modal
    }
}

TEST_SUITE("ui::window") {
    TEST_CASE("activate_window on a hidden window: applied when it is shown; Nuklear's window list stays whole (§28.1)") {
        menu_frames f;
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        b.bounds = nk_rect(300, 0, 200, 150);
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_window(ui, "B", b) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        a.show = show_state::hidden;
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "A"); // hidden
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nk_window_find(&f.ctx, "B") != nullptr); // (the list wasn't cut at A)
        CHECK(nkx::ui::is_window_active(*f.ui, "B"));
        a.show = show_state::normal;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK(f.ctx.end != nullptr);
        CHECK(std::string(f.ctx.end->name_string) == "A"); // in front
    }

    TEST_CASE("a newer activate_window supersedes a hidden window's waiting one (§28 review)") {
        menu_frames f;
        nkx::ui::window_state a, b, c;
        a.bounds = nk_rect(0, 0, 150, 100);
        b.bounds = nk_rect(200, 0, 150, 100);
        c.bounds = nk_rect(400, 0, 150, 100);
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_window(ui, "B", b) {}
            nkx_ui_window(ui, "C", c) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "C"));
        a.show = show_state::hidden;
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "A"); // hidden: waits
        nkx::ui::activate_window(*f.ui, "B"); // the newer request
        a.show = show_state::normal;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "B"));
    }

    TEST_CASE("a window's activated: from activate_window, and when the active one goes (§28.2)") {
        menu_frames f;
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        b.bounds = nk_rect(300, 0, 200, 150);
        bool show_b = true;
        auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            if (show_b) {
                nkx_ui_window(ui, "B", b) {}
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "B"));
        nkx::ui::activate_window(*f.ui, "A");
        f.run(move(0, 0), body);
        CHECK(a.activated);
        f.run(move(0, 0), body);
        CHECK_FALSE(a.activated); // (once)
        nkx::ui::activate_window(*f.ui, "B");
        f.run(move(0, 0), body);
        CHECK(b.activated);
        show_b = false; // the active one goes: A becomes active
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK(a.activated);
    }

    TEST_CASE("begin_keyboard_move does nothing where the system menu grays Move: maximized, not movable (§28.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.options.buttons = caption_buttons::close | caption_buttons::maximize;
        w.state.show = show_state::maximized;
        f.run(move(0, 0), std::ref(w));
        f.run(move(0, 0), std::ref(w));
        nkx::ui::begin_keyboard_move(*f.ui, "W");
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), std::ref(w));
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.bounds.x == doctest::Approx(100)); // the restored bounds untouched
        w.state.show = show_state::normal;
        w.options.movable = false;
        f.run(move(0, 0), std::ref(w));
        f.run(move(0, 0), std::ref(w));
        nkx::ui::begin_keyboard_move(*f.ui, "W");
        f.ui->key_event(nkx::ui::key::right, true);
        f.ui->key_event(nkx::ui::key::right, false);
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.bounds.x == doctest::Approx(100));
    }
}

TEST_SUITE("ui::window") {
    TEST_CASE("activated again after no window was active (§28.2)") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(0, 0, 200, 150);
        const auto body = [&](nkx::ui::context& ui) {
            w(ui);
            nkx_window(ui, "Core", nk_rect(300, 0, 200, 150), nkx::window_flags::no_scrollbar) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "W"));
        f.run(at(nk_vec2(400, 80)), body); // a press on the core window: no framed window is active
        f.run(press_at(nk_vec2(400, 80)), body);
        f.run(release_at(nk_vec2(400, 80)), body);
        REQUIRE_FALSE(nkx::ui::is_window_active(*f.ui, "W"));
        nkx::ui::activate_window(*f.ui, "W"); // (not a press: the tracker's report)
        f.run(move(0, 0), body);
        CHECK(w.state.activated);
    }
}

TEST_SUITE("ui::window") {
    TEST_CASE("begin_keyboard_size sizes, begin_keyboard_move moves: no boolean between them (§29.5)") {
        menu_frames f;
        one_window w;
        w.options.sizable = true;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        f.run(move(0, 0), std::ref(w));
        nkx::ui::begin_keyboard_size(*f.ui, "W");
        for (int i = 0; i < 2; ++i) { // the first picks the right border, the second widens
            f.ui->key_event(nkx::ui::key::right, true);
            f.ui->key_event(nkx::ui::key::right, false);
            f.run(move(0, 0), std::ref(w));
        }
        f.ui->key_event("Enter");
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.bounds.x == doctest::Approx(100)); // not moved
        CHECK(w.state.bounds.w > 200);                   // sized
    }
}
