/**
 * @file test_ui_window.cc
 * @brief Unit tests for framed windows: moving, sizing, caption buttons, minimize and maximize, activation
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using nkx::ui::caption;
using nkx::ui::show_state;

namespace {
    /// Where the default painter puts a frame's parts
    nkx::ui::window_layout layout_of(menu_frames& f, struct nk_rect bounds, const nkx::ui::window_options& o = {},
                                     bool maximized = false) {
        nkx::ui::window_view v{};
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
            mutable std::vector<nkx::ui::window_view> views;
            void frame(const nkx::canvas& c, const nkx::ui::window_view& v, const nkx::ui::window_layout& l,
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
        nkx::ui::set_window_painter(*f.ui, &painter);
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
        nkx::ui::set_window_painter(*f.ui, nullptr);
    }

    TEST_CASE("the caption drags the window; the content is laid out in the client area") {
        menu_frames f;
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        f.run(move(0, 0), std::ref(w));
        CHECK(w.built);
        const nkx::ui::window_layout l = layout_of(f, w.state.bounds, w.options);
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
        w.options.buttons = caption::close | caption::minimize;
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 min = center(layout_of(f, w.state.bounds, w.options).minimize);
        f.run(press_at(min), std::ref(w));
        f.run(release_at(min), std::ref(w));
        CHECK(w.state.minimize_pressed);
        CHECK(w.state.show == show_state::minimized);
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.built);
        CHECK(nk_window_find(&f.ctx, "W")->bounds.h < 40);
        f.run(press_at(min), std::ref(w));
        f.run(release_at(min), std::ref(w));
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
            nkx_ui_window(ui, "W", state, {.buttons = caption::minimize, .minimize = nkx::ui::on_minimize::report}) {
                kept = &ui.state<int>("n");
            }
        };
        f.run(move(0, 0), body);
        REQUIRE(kept != nullptr);
        *kept = 7;
        const struct nk_vec2 min = center(layout_of(f, state.bounds, {.buttons = caption::minimize}).minimize);
        f.run(press_at(min), body);
        f.run(release_at(min), body);
        CHECK(state.minimize_pressed);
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
        w.options.buttons = caption::close | caption::maximize;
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
        CHECK(nkx::ui::is_active(*f.ui, "B")); // the last one opened
        const struct nk_vec2 covered{150, 10};
        drag(f, covered, nk_vec2(covered.x, covered.y + 50), body);
        CHECK(a.bounds.y == doctest::Approx(0));
        CHECK(b.bounds.y == doctest::Approx(50)); // B's caption was under the mouse

        const struct nk_vec2 own{20, 60}; // A's client area, uncovered
        f.run(at(own), body);
        f.run(press_at(own), body);
        CHECK(a.activated);
        f.run(release_at(own), body);
        CHECK(nkx::ui::is_active(*f.ui, "A"));
        CHECK_FALSE(nkx::ui::is_active(*f.ui, "B"));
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

    TEST_CASE("outer_size is the painter's frame around a client size") {
        menu_frames f;
        f.run(move(0, 0), [](nkx::ui::context&) {});
        const nkx::ui::window_options o{.buttons = caption::close};
        const struct nk_vec2 outer = nkx::ui::outer_size(*f.ui, nk_vec2(100, 60), o);
        const nkx::ui::window_layout l = layout_of(f, nk_rect(0, 0, outer.x, outer.y), o);
        CHECK(l.client.w == doctest::Approx(100));
        CHECK(l.client.h == doctest::Approx(60));
    }

    TEST_CASE("the system menu: Maximize, then Restore") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.options.buttons = caption::close | caption::maximize;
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
            nkx_ui_dialog(ui, open, "D", {.size = {200, 100}, .title = "D", .closable = true, .movable = true,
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
}
