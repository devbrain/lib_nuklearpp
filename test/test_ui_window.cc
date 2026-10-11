/**
 * @file test_ui_window.cc
 * @brief Unit tests for framed windows: moving, sizing, caption buttons, minimize and maximize, activation
 */

#include <doctest/doctest.h>

#include <array>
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
    TEST_CASE("the default painter wraps an icon's title under it, on two lines at most, the second cut with dots") {
        const nk_user_font font = test_support::make_font(); // (8 pixels a byte)
        const nkx::ui::window_painter& p = nkx::ui::default_window_painter();
        nkx::ui::frame_view v{};
        v.bounds = nk_rect(100, 100, 32, 32);
        v.iconic = true;
        v.font = &font;
        const nkx::ui::resolved_theme t{};
        v.title = "Notes";
        const float one = p.lay_out_icon(v, t).title.h;
        v.title = "Untitled 1"; // (80 pixels: wider than the slot)
        CHECK(p.lay_out_icon(v, t).title.h == doctest::Approx(one + font.height));
        v.title = "A very long title for an icon indeed";
        CHECK(p.lay_out_icon(v, t).title.h == doctest::Approx(one + font.height)); // (two lines, no more)
    }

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

    TEST_CASE("the caption stays reachable with a menu bar row: the row isn't the caption (§30.1)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.options.menu_bar = true;
        f.run(move(0, 0), std::ref(w));
        const nkx::ui::frame_layout l = layout_of(f, w.state.bounds, w.options); // (the painter's: no row)
        const float caption_h = l.client.y - w.state.bounds.y;
        const struct nk_vec2 grab = center(l.title);
        drag(f, grab, nk_vec2(grab.x, grab.y + 1000), w);
        CHECK(w.state.bounds.y == doctest::Approx(480 - caption_h));
    }

    TEST_CASE("a window without a menu bar row after one with it: its bar is Nuklear's, at its own top (§30.1)") {
        menu_frames f;
        nkx::ui::window_state first, second;
        first.bounds = nk_rect(10, 10, 200, 150);
        second.bounds = nk_rect(300, 200, 200, 150);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "W", first, {.menu_bar = true}) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") {}
                }
            }
            nkx_ui_window(ui, "V", second) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&Edit") {}
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto edit = f.where("Edit");
        REQUIRE(edit.has_value());
        CHECK(edit->y >= layout_of(f, second.bounds).client.y);
        CHECK(edit->y < second.bounds.y + second.bounds.h);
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

    TEST_CASE("a menu bar row under the caption: the client below it, nkx_ui_menubar at it (§30.1)") {
        menu_frames f;
        nkx::ui::window_state state;
        state.bounds = nk_rect(50, 50, 300, 200);
        nkx::ui::window_options options{.buttons = caption_buttons::close};
        nkx::rect region{};
        bool chosen = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "W", state, options) {
                region = nkx::content_region(ui);
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") {
                        chosen = nkx::ui::menu_item(ui, "E&xit") || chosen;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        const nkx::rect without = region;
        options.menu_bar = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const float h = nkx::ui::menu_bar_height(*f.ui);
        REQUIRE(h > 0);
        CHECK(region.y == doctest::Approx(without.y + h));
        CHECK(region.h == doctest::Approx(without.h - h));
        // The bar's titles in the row
        const nkx::ui::frame_layout l = layout_of(f, state.bounds, options);
        const auto file = f.where("File");
        REQUIRE(file.has_value());
        CHECK(file->y >= l.client.y);
        CHECK(file->y < l.client.y + h);
        // A press on a title is the body's (the row isn't the frame's): its menu opens on the press
        f.run(at(*file), body);
        f.run(press_at(*file), body);
        f.run(at(*file), body);
        CHECK(f.where("Exit").has_value());
        f.run(release_at(*file), body);
        f.run(at(*file), body);
        const auto exit = f.where("Exit");
        REQUIRE(exit.has_value());
        f.run(at(*exit), body);
        f.run(press_at(*exit), body);
        f.run(release_at(*exit), body);
        CHECK(chosen);
        CHECK(state.bounds.y == doctest::Approx(50));
    }

    TEST_CASE("hit_test: a menu bar row is the client's (§30.1)") {
        menu_frames f;
        nkx::ui::frame_view v{};
        v.bounds = nk_rect(0, 0, 200, 150);
        v.buttons = caption_buttons::close;
        v.font = f.ctx.style.font;
        nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
        l.menu_bar = nk_rect(l.client.x, l.client.y, l.client.w, 18);
        l.client.y += 18;
        l.client.h -= 18;
        CHECK(nkx::ui::hit_test(v, l, nkx::point(100, l.menu_bar.y + 9)) == nkx::ui::frame_part::client);
    }

    TEST_CASE("hit_test: a line between the caption and the client is the caption's (Windows 3.1's, §30.8)") {
        menu_frames f;
        nkx::ui::frame_view v{};
        v.bounds = nk_rect(0, 0, 200, 150);
        v.font = f.ctx.style.font;
        nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out(v, f.ui->current_theme());
        const float line = l.caption.y + l.caption.h;
        l.client.y += 1; // (a painter's one-pixel line under the caption)
        l.client.h -= 1;
        CHECK(nkx::ui::hit_test(v, l, nkx::point(100, line)) == nkx::ui::frame_part::caption);
        CHECK(nkx::ui::hit_test(v, l, nkx::point(100, line + 1)) == nkx::ui::frame_part::client);
        CHECK(nkx::ui::hit_test(v, l, nkx::point(0, line)) == nkx::ui::frame_part::frame); // (the border beside it)
    }

    TEST_CASE("outer_size counts a menu bar row (§30.1)") {
        menu_frames f;
        f.run(move(0, 0), [](nkx::ui::context&) {});
        const struct nk_vec2 plain = nkx::ui::outer_size(*f.ui, nk_vec2(100, 60), {.buttons = caption_buttons::close});
        const struct nk_vec2 barred = nkx::ui::outer_size(*f.ui, nk_vec2(100, 60),
                                                          {.buttons = caption_buttons::close, .menu_bar = true});
        CHECK(barred.x == doctest::Approx(plain.x));
        CHECK(barred.y == doctest::Approx(plain.y + nkx::ui::menu_bar_height(*f.ui)));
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
    TEST_CASE("activate_window on a window not built yet: it is the active one when first built, under a modal too "
              "(active when the modal closes: §31.7)") {
        menu_frames f;
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 300, 300);
        b.bounds = nk_rect(100, 100, 300, 300);
        bool with_b = false, modal = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            if (with_b) {
                nkx_ui_window(ui, "B", b) {}
            }
            nkx_ui_modal(ui, "M", modal, {.size = {100, 60}}) {}
        };
        modal = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "A"));
        modal = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "B");
        f.run(move(0, 0), body); // (not built: nothing yet)
        with_b = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        modal = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "B"));
        CHECK(f.ctx.end == nk_window_find(&f.ctx, "B"));
    }

    TEST_CASE("activate_window on a new window: it stays the active one though another new one comes up after it; "
              "on a shown one, a new one doesn't take activation from it that frame (§31.7)") {
        for (const bool b_new : {true, false}) {
            CAPTURE(b_new);
            menu_frames f;
            nkx::ui::window_state a, b, c;
            a.bounds = nk_rect(0, 0, 300, 300);
            b.bounds = nk_rect(100, 100, 300, 300);
            c.bounds = nk_rect(200, 200, 300, 300);
            nkx::ui::window_state d{.bounds = nk_rect(50, 50, 100, 100)};
            bool with_b = !b_new, with_c = false, with_d = false;
            const auto body = [&](nkx::ui::context& ui) {
                if (with_d) {
                    nkx_ui_window(ui, "D", d) {}
                }
                nkx_ui_window(ui, "A", a) {}
                if (with_b) {
                    nkx_ui_window(ui, "B", b) {}
                }
                if (with_c) {
                    nkx_ui_window(ui, "C", c) {}
                }
            };
            f.run(move(0, 0), body);
            nkx::ui::activate_window(*f.ui, "A");
            f.run(move(0, 0), body);
            nkx::ui::activate_window(*f.ui, "B");
            with_b = with_c = true;
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            CHECK(nkx::ui::is_window_active(*f.ui, "B"));
            CHECK(nkx::ui::active_window(*f.ui) == "B");
            CHECK(f.ctx.end == nk_window_find(&f.ctx, "B"));
            // In a later frame, a new window comes up active again
            with_d = true;
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            CHECK(nkx::ui::is_window_active(*f.ui, "D"));
        }
    }

    TEST_CASE("menu bars' default groups: a framed window's whole name; a second bar beside the frame's row is its "
              "own (§31.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        const std::string name(70, 'W'); // (longer than Nuklear keeps)
        nkx::ui::window_state state{.bounds = nk_rect(0, 0, 500, 400)};
        bool row = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, name, state, {.menu_bar = row}) {
                if (row) {
                    nkx_ui_menubar(ui) {
                        nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                    }
                }
                nkx_row(ui, 200, 1) {
                    nkx_group(ui.ref(), "pane") {
                        nkx_ui_menubar(ui) {
                            nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Pane item"); }
                        }
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_menu(*f.ui, "&File", name); // the row's, by the whole name
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("Open").has_value());
        CHECK_FALSE(f.where("Pane item").has_value());
        int titles = 0;
        for (const auto& t : f.texts) {
            titles += t.s == "File" ? 1 : 0;
        }
        CHECK(titles == 2); // (both bars shown)
        f.ui->key_event(nkx::ui::key::escape);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // Without a row, the pane's bar is the window's: its name reaches it
        row = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_menu(*f.ui, "&File", name);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("Pane item").has_value());
    }

    TEST_CASE("nkx_ui_window with the caller's open flag: hidden while false, its close clears it; initial_focus "
              "takes the keyboard when first shown and shown again (§33.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state st{.bounds = nk_rect(50, 50, 300, 200)};
        bool open = false, built = false;
        std::string one, two;
        bool two_focused = false, focus_one = false;
        const auto body = [&](nkx::ui::context& ui) {
            built = false;
            nkx_ui_window(ui, "N", open, st, {.buttons = caption_buttons::close, .initial_focus = "two"}) {
                built = true;
                if (focus_one) {
                    nkx::ui::set_focus(ui, "one");
                    focus_one = false;
                }
                nkx_row(ui, 24, 1) { (void)nkx::ui::edit(ui, "one", one); }
                nkx_row(ui, 24, 1) { two_focused = nkx::ui::edit(ui, "two", two).focused; }
            }
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(built);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(built);
        CHECK(two_focused);
        focus_one = true; // (the keyboard moves on: shown again, it is back on the initial control)
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(two_focused);
        // Its close: the flag cleared, hidden from the next frame, its bounds kept
        const struct nk_vec2 close = center(layout_of(f, st.bounds, {.buttons = caption_buttons::close}).close);
        f.run(at(close), body);
        f.run(press_at(close), body);
        f.run(release_at(close), body);
        CHECK_FALSE(open);
        f.run(move(0, 0), body);
        CHECK_FALSE(built);
        CHECK(st.bounds.x == doctest::Approx(50));
        CHECK(st.show == show_state::normal);
        // Shown again: the initial focus again
        two_focused = false;
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(built);
        CHECK(two_focused);
    }

    TEST_CASE("the work area: a maximized window fills it, the cascade starts at its corner, desktop icons go at its "
              "bottom, a modal is centered in it (§33.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        f.ui->set_work_area(nkx::rect(0, 0, 640, 440)); // (a taskbar below)
        nkx::ui::window_state big{.bounds = nk_rect(50, 50, 300, 200), .show = show_state::maximized};
        nkx::ui::window_state icon{.bounds = nk_rect(50, 50, 300, 200), .show = show_state::minimized};
        bool modal = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "Big", big, {.buttons = caption_buttons::maximize}) {}
            nkx_ui_window(ui, "Icon", icon, {.minimize = nkx::ui::on_minimize::icon}) {}
            nkx_ui_modal(ui, "M", modal, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto l = nkx::ui::window_frame_layout(*f.ui, "Big");
        REQUIRE(l.has_value());
        CHECK(l->client.y + l->client.h <= 440);
        REQUIRE(icon.icon_at.has_value());
        CHECK(icon.icon_at->y < 440 - 40);
        CHECK(icon.icon_at->y > 300);
        CHECK(nkx::ui::modal_state_of(*f.ui, "M").bounds.y == doctest::Approx((440 - 60) / 2));
        // An icon dragged below it stays in it
        modal = false;
        f.run(move(0, 0), body);
        const struct nk_vec2 grab = nk_vec2(icon.icon_at->x + 16, icon.icon_at->y + 16);
        drag(f, grab, nk_vec2(grab.x, 478), body);
        CHECK(icon.icon_at->y + 32 <= 440.5f);
        f.ui->set_work_area(nkx::rect(40, 30, 600, 400));
        CHECK(nkx::ui::next_cascade_position(*f.ui).x >= 40);
        CHECK(f.ui->work_area().y == doctest::Approx(30));
        f.ui->set_work_area(std::nullopt);
        CHECK(f.ui->work_area().h == doctest::Approx(480));
    }

    TEST_CASE("window_list: the application's framed windows in the order first built, hidden ones too, the active "
              "one marked; dialogs aren't listed; a window no longer built drops out (§33.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a{.bounds = nk_rect(0, 0, 200, 150)}, b{.bounds = nk_rect(250, 0, 200, 150)};
        bool with_a = true, dialog = true;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "B", b, {.title = "Bee"}) {}
            if (with_a) {
                nkx_ui_window(ui, "A", a) {}
            }
            nkx_ui_dialog(ui, "D", dialog, {.size = {100, 60}}) {}
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "A");
        f.run(move(0, 0), body);
        auto list = nkx::ui::window_list(*f.ui);
        REQUIRE(list.size() == 2);
        CHECK(list[0].name == "B");
        CHECK(list[0].title == "Bee");
        CHECK(list[1].title == "A"); // (no title: the name)
        CHECK(list[1].active);
        CHECK_FALSE(list[0].active);
        a.show = show_state::hidden;
        f.run(move(0, 0), body);
        list = nkx::ui::window_list(*f.ui);
        REQUIRE(list.size() == 2);
        CHECK(list[1].show == show_state::hidden);
        CHECK_FALSE(list[1].active); // (hidden: no button pressed for it)
        with_a = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        list = nkx::ui::window_list(*f.ui);
        REQUIRE(list.size() == 1);
        CHECK(list[0].name == "B");
    }

    TEST_CASE("the open form: a window its flag hides isn't listed; shown again by it, it comes up active, on top, "
              "its initial focus taken; restored from minimized, the keyboard stays where it was (§33.3, §33.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a{.bounds = nk_rect(0, 0, 300, 200)}, b{.bounds = nk_rect(100, 50, 300, 200)};
        bool open = true, focus_one = false, two_focused = false;
        std::string one, two;
        std::size_t listed = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", open, a,
                          {.buttons = caption_buttons::close | caption_buttons::minimize,
                           .minimize = nkx::ui::on_minimize::hide, .initial_focus = "two"}) {
                if (focus_one) {
                    nkx::ui::set_focus(ui, "one");
                    focus_one = false;
                }
                nkx_row(ui, 24, 1) { (void)nkx::ui::edit(ui, "one", one); }
                nkx_row(ui, 24, 1) { two_focused = nkx::ui::edit(ui, "two", two).focused; }
            }
            nkx_ui_window(ui, "B", b) {}
            listed = nkx::ui::window_list(ui).size();
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(two_focused);
        // Minimized (hidden) and restored: the keyboard where it was
        focus_one = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(two_focused);
        a.show = show_state::minimized;
        f.run(move(0, 0), body);
        CHECK(listed == 2); // (minimized: listed, hidden)
        nkx::ui::restore(a);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(two_focused);
        // Closed by its flag: not listed; B active
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(listed == 1);
        nkx::ui::activate_window(*f.ui, "B");
        f.run(move(0, 0), body);
        REQUIRE(nkx::ui::is_window_active(*f.ui, "B"));
        // Shown again: active, on top, the initial focus
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(listed == 2);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK(two_focused);
        REQUIRE(f.ctx.end != nullptr);
        CHECK(std::string_view(f.ctx.end->name_string) == "A"); // (Nuklear's topmost window)
    }

    TEST_CASE("initial_focus: a window that comes up inactive keeps it for when it has the keyboard; the keyboard "
              "stays with the active one (§33.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a{.bounds = nk_rect(0, 0, 300, 200)}, b{.bounds = nk_rect(320, 0, 300, 200)};
        bool with_b = false, two_focused = false, a_keys = false, b_keys = false;
        std::string one, two;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {
                nkx_row(ui, 24, 1) { (void)nkx::ui::edit(ui, "one", one); }
            }
            two_focused = false;
            if (with_b) {
                nkx_ui_window(ui, "B", b, {.initial_focus = "two"}) {
                    nkx_row(ui, 24, 1) { two_focused = nkx::ui::edit(ui, "two", two).focused; }
                }
            }
            a_keys = nkx::ui::has_keyboard(ui, "A");
            b_keys = with_b && nkx::ui::has_keyboard(ui, "B");
        };
        f.run(move(0, 0), body);
        with_b = true;
        nkx::ui::activate_window(*f.ui, "A"); // (B, new this frame, comes up under it)
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        CHECK_FALSE(two_focused);
        CHECK(a_keys);
        CHECK_FALSE(b_keys);
        nkx::ui::activate_window(*f.ui, "B");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(b_keys);
        CHECK(two_focused); // (what it was to give the focus to)
    }

    TEST_CASE("a window with a menu bar row: its system menu in the bar's group, Left from the first title reaches "
              "it (§33.1)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state st{.bounds = nk_rect(50, 50, 300, 200)};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "W", st, {.system_box = true, .menu_bar = true}) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::open_menu(*f.ui, "&File", "W");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(f.where("Open").has_value());
        f.ui->key_event(nkx::ui::key::left);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.where("Open").has_value());
        CHECK(f.where("Close").has_value()); // (the system menu)
    }

    TEST_CASE("window_list: a window its frame closes leaves the list in that frame, for a taskbar built after it "
              "(§33.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a{.bounds = nk_rect(0, 0, 200, 150)}, b{.bounds = nk_rect(250, 0, 200, 150)};
        std::size_t listed = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a, {.buttons = caption_buttons::close}) {}
            if (!b.closed) {
                nkx_ui_window(ui, "B", b, {.buttons = caption_buttons::close}) {}
            }
            listed = nkx::ui::window_list(ui).size(); // (the taskbar: after the windows)
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "B");
        f.run(move(0, 0), body);
        REQUIRE(listed == 2);
        f.ui->key_event(nkx::ui::key::f4, true, {.alt = true});
        f.ui->key_event(nkx::ui::key::f4, false, {.alt = true});
        f.run(move(0, 0), body);
        REQUIRE(b.closed);
        CHECK(listed == 1);
    }

    TEST_CASE("window_frame_layout: the frame as laid out, on the screen; none for a window not shown (§33.2)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 60, 300, 200);
        w.options.system_box = true;
        w.options.menu_bar = true;
        CHECK_FALSE(nkx::ui::window_frame_layout(*f.ui, "W").has_value());
        f.run(move(0, 0), std::ref(w));
        const auto l = nkx::ui::window_frame_layout(*f.ui, "W");
        REQUIRE(l.has_value());
        const nkx::ui::frame_layout expected = layout_of(f, w.state.bounds, w.options);
        CHECK(l->system_box.x == doctest::Approx(expected.system_box.x));
        CHECK(l->caption.y == doctest::Approx(expected.caption.y));
        CHECK(l->menu_bar.h > 0); // (the row: the toolkit's own, under the caption)
        CHECK(l->client.y >= l->menu_bar.y + l->menu_bar.h);
        CHECK(l->client.y == doctest::Approx(w.button_bounds.y - f.ctx.style.window.padding.y));
        w.state.show = show_state::hidden;
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(nkx::ui::window_frame_layout(*f.ui, "W").has_value()); // (in the frame it is hidden)
    }

    TEST_CASE("a system menu of the application's items: its texts, the toolkit's graying and commands, its own "
              "items reported (§33.1)") {
        using nkx::ui::system_command;
        const std::array<nkx::ui::system_menu_item, 6> items{{
            {.text = "&Restore\tF5", .command = system_command::restore},
            {.text = "Mi&nimize\tF9", .command = system_command::minimize},
            {.text = "Ma&ximize\tF10", .command = system_command::maximize},
            {.separator = true},
            {.text = "S&witch To...", .id = 42},
            {.text = "&Later", .id = 43, .disabled = true},
        }};
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 300, 200);
        w.options.buttons = caption_buttons::minimize | caption_buttons::maximize;
        w.options.system_box = true;
        w.options.system_menu_items = items;
        const auto click = [&](struct nk_vec2 p) {
            f.run(at(p), std::ref(w));
            f.run(press_at(p), std::ref(w));
            f.run(release_at(p), std::ref(w));
            f.run(at(p), std::ref(w));
        };
        f.run(move(0, 0), std::ref(w));
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 box = center(layout_of(f, w.state.bounds, w.options).system_box);
        click(box);
        REQUIRE(f.where("Switch To...").has_value());
        CHECK_FALSE(f.where("Close").has_value()); // (the application's items only)
        const struct nk_vec2 sw = *f.where("Switch To...");
        f.run(at(sw), std::ref(w));
        f.run(press_at(sw), std::ref(w));
        f.run(release_at(sw), std::ref(w));
        CHECK(w.state.menu_command == 42);
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.state.menu_command.has_value()); // (an event: until the next build)
        click(box);
        click(*f.where("Later")); // grayed: nothing
        CHECK_FALSE(w.state.menu_command.has_value());
        f.ui->key_event(nkx::ui::key::escape);
        f.run(move(0, 0), std::ref(w));
        click(box);
        click(*f.where("Restore")); // grayed while normal: nothing
        CHECK(w.state.show == show_state::normal);
        f.ui->key_event(nkx::ui::key::escape);
        f.run(move(0, 0), std::ref(w));
        click(box);
        click(*f.where("Maximize"));
        CHECK(w.state.show == show_state::maximized);
        CHECK(nkx::ui::system_command_enabled(w.state, w.options, system_command::restore));
        CHECK_FALSE(nkx::ui::system_command_enabled(w.state, w.options, system_command::maximize));
        CHECK_FALSE(nkx::ui::system_command_enabled(w.state, w.options, system_command::close));
        CHECK_FALSE(nkx::ui::system_command_enabled(w.state, w.options, system_command::next));
        CHECK_FALSE(nkx::ui::system_command_enabled(w.state, w.options, system_command::move)); // (maximized)
        nkx::ui::window_state icon{.show = show_state::minimized};
        CHECK(nkx::ui::system_command_enabled(icon, w.options, system_command::move)); // (an icon moves)
        CHECK_FALSE(nkx::ui::system_command_enabled(icon, w.options, system_command::size));
        // Each command's rule (§33.1)
        const nkx::ui::window_options o{.buttons = caption_buttons::minimize | caption_buttons::maximize,
                                        .sizable = true};
        const nkx::ui::window_state normal{};
        CHECK_FALSE(nkx::ui::system_command_enabled(normal, o, system_command::restore));
        CHECK(nkx::ui::system_command_enabled(normal, o, system_command::size));
        CHECK(nkx::ui::system_command_enabled(normal, o, system_command::minimize));
        CHECK(nkx::ui::system_command_enabled(normal, o, system_command::maximize));
        CHECK_FALSE(nkx::ui::system_command_enabled(normal, o, system_command::next));
        CHECK(nkx::ui::system_command_enabled(normal, o, system_command::next, true));
        CHECK(nkx::ui::system_command_enabled(normal, o, system_command::none));
        CHECK_FALSE(nkx::ui::system_command_enabled(icon, o, system_command::minimize));
        CHECK(nkx::ui::system_command_enabled(icon, o, system_command::restore));
        const nkx::ui::window_state big{.show = show_state::maximized};
        CHECK_FALSE(nkx::ui::system_command_enabled(big, o, system_command::size));
    }

    TEST_CASE("a double click on a collapsed window's caption restores it, though it has a maximize button (§31.7)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.state.show = show_state::minimized;
        w.options.buttons = caption_buttons::minimize | caption_buttons::maximize;
        w.options.minimize = nkx::ui::on_minimize::collapse;
        f.run(move(0, 0), std::ref(w));
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 cap = center(layout_of(f, w.state.bounds, w.options).title);
        f.run(at(cap), std::ref(w));
        f.run(press_at(cap), std::ref(w));
        f.run(release_at(cap), std::ref(w));
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(cap.x), static_cast<int>(cap.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(cap.x), static_cast<int>(cap.y), nk_true);
        }, std::ref(w));
        f.run(release_at(cap), std::ref(w));
        f.run(at(cap), std::ref(w));
        CHECK(w.state.show == show_state::normal);
    }

    TEST_CASE("a window maximized when it was minimized is restored maximized: its button, its system menu (§30.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(50, 50, 200, 150);
        w.state.show = show_state::maximized;
        w.options.buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
        w.options.system_box = true;
        w.options.minimize = nkx::ui::on_minimize::collapse;
        const auto click = [&](struct nk_vec2 p) {
            f.run(at(p), std::ref(w));
            f.run(press_at(p), std::ref(w));
            f.run(release_at(p), std::ref(w));
            f.run(at(p), std::ref(w));
        };
        f.run(move(0, 0), std::ref(w));
        f.run(move(0, 0), std::ref(w));
        CHECK(w.state.restore_maximized);
        click(center(layout_of(f, nk_rect(0, 0, 640, 480), w.options, true).minimize));
        REQUIRE(w.state.show == show_state::minimized);
        CHECK(w.state.restore_maximized);
        // Collapsed to its caption (at its restored place): the button again restores it, maximized
        const nkx::ui::frame_layout collapsed = layout_of(f, w.state.bounds, w.options);
        click(center(collapsed.minimize));
        CHECK(w.state.show == show_state::maximized);
        // Again, by the system menu's Restore
        click(center(layout_of(f, nk_rect(0, 0, 640, 480), w.options, true).minimize));
        REQUIRE(w.state.show == show_state::minimized);
        click(center(collapsed.system_box));
        const auto restore = f.where("Restore");
        REQUIRE(restore.has_value());
        click(*restore);
        CHECK(w.state.show == show_state::maximized);
        // Restored to normal, then minimized: restored normal
        click(center(layout_of(f, nk_rect(0, 0, 640, 480), w.options, true).maximize));
        REQUIRE(w.state.show == show_state::normal);
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.state.restore_maximized);
        click(center(layout_of(f, w.state.bounds, w.options).minimize));
        REQUIRE(w.state.show == show_state::minimized);
        click(center(collapsed.minimize));
        CHECK(w.state.show == show_state::normal);
    }

    TEST_CASE("restore(): a hidden window comes back as it was shown last (§30.4)") {
        menu_frames f;
        one_window w;
        w.state.show = show_state::maximized;
        f.run(move(0, 0), std::ref(w));
        w.state.show = show_state::hidden;
        f.run(move(0, 0), std::ref(w));
        nkx::ui::restore(w.state);
        CHECK(w.state.show == show_state::maximized);
        nkx::ui::restore(w.state); // (maximized: to normal)
        CHECK(w.state.show == show_state::normal);
        f.run(move(0, 0), std::ref(w));
        w.state.show = show_state::hidden;
        f.run(move(0, 0), std::ref(w));
        nkx::ui::restore(w.state);
        CHECK(w.state.show == show_state::normal);
    }

    TEST_CASE("active_window: the active framed window's name; none hidden (§30.4)") {
        menu_frames f;
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(10, 10, 100, 100);
        b.bounds = nk_rect(200, 10, 100, 100);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a) {}
            nkx_ui_window(ui, "B", b) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(nkx::ui::active_window(*f.ui) == "B");
        nkx::ui::activate_window(*f.ui, "A");
        f.run(move(0, 0), body);
        CHECK(nkx::ui::active_window(*f.ui) == "A");
        CHECK(nkx::ui::is_window_active(*f.ui, "A"));
        a.show = show_state::hidden;
        f.run(move(0, 0), body);
        CHECK(nkx::ui::active_window(*f.ui) != "A");
        // Under a modal: the modal
        bool open = true;
        const auto with_modal = [&](nkx::ui::context& ui) {
            body(ui);
            nkx_ui_dialog(ui, "M", open, {.size = {100, 60}, .title = "M"}) {}
        };
        f.run(move(0, 0), with_modal);
        f.run(move(0, 0), with_modal);
        CHECK(nkx::ui::active_window(*f.ui) == "M");
        nkx::ui::activate_window(*f.ui, "B"); // (the modal stays the one with the keyboard)
        f.run(move(0, 0), with_modal);
        CHECK(nkx::ui::active_window(*f.ui) == "M");
        CHECK(nkx::ui::is_window_active(*f.ui, "M"));
    }

    TEST_CASE("next_cascade_position: each call a frame's top inset further, from the top left past a quarter (§30.4)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        f.run(move(0, 0), [](nkx::ui::context&) {});
        const nkx::point first = nkx::ui::next_cascade_position(*f.ui);
        const nkx::point second = nkx::ui::next_cascade_position(*f.ui);
        CHECK(first.x == doctest::Approx(0));
        CHECK(first.y == doctest::Approx(0));
        nkx::ui::window_options o{.buttons = caption_buttons::close, .sizable = true};
        const float step = layout_of(f, nk_rect(0, 0, 400, 300), o).client.y;
        REQUIRE(step > 0);
        CHECK(second.x == doctest::Approx(step));
        CHECK(second.y == doctest::Approx(step));
        // In an area: from its top left, wrapping past a quarter of it
        const nkx::rect area(40, 30, 4 * step, 400);
        nkx::point p = nkx::ui::next_cascade_position(*f.ui, area);
        CHECK(p.x == doctest::Approx(40));  // (the third call: wrapped, a quarter of 4 steps is one)
        p = nkx::ui::next_cascade_position(*f.ui, area);
        CHECK(p.x == doctest::Approx(40 + step));
        CHECK(p.y == doctest::Approx(30 + step));
        p = nkx::ui::next_cascade_position(*f.ui, area);
        CHECK(p.x == doctest::Approx(40));
    }

    TEST_CASE("a window minimized to an icon on the desktop: its slot, no body, a click's menu, a drag (§30.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        one_window w;
        w.state.bounds = nk_rect(100, 100, 200, 150);
        w.options.buttons = caption_buttons::close | caption_buttons::minimize;
        w.options.system_box = true;
        w.options.minimize = nkx::ui::on_minimize::icon;
        w.options.icon = nk_image_id(7); // (an image: the painter draws no fill there)
        f.run(move(0, 0), std::ref(w));
        const struct nk_vec2 min = center(layout_of(f, w.state.bounds, w.options).minimize);
        f.run(at(min), std::ref(w));
        f.run(press_at(min), std::ref(w));
        f.run(release_at(min), std::ref(w));
        REQUIRE(w.state.show == show_state::minimized);
        CHECK(nkx::ui::window_system_box(*f.ui, "W").x == doctest::Approx(24)); // (in its slot at once)
        f.run(move(0, 0), std::ref(w));
        CHECK_FALSE(w.built); // (an icon has no body)
        CHECK(nkx::ui::is_window_active(*f.ui, "W"));
        CHECK_FALSE(nkx::ui::has_keyboard(*f.ui, "W")); // (an icon has no keys of its own)
        // The first slot from the viewport's bottom left (the default painter's: 80 by 64 cells, 32-pixel icons)
        REQUIRE(w.state.icon_at.has_value());
        CHECK(w.state.icon_at->x == doctest::Approx(24));
        CHECK(w.state.icon_at->y == doctest::Approx(480 - 72));
        const nkx::rect icon = nkx::ui::window_system_box(*f.ui, "W");
        CHECK(icon.x == doctest::Approx(24));
        CHECK(icon.w == doctest::Approx(32));
        for (const struct nk_rect& r : f.fills) { // (Nuklear's window background isn't drawn under it)
            CHECK_FALSE((r.x <= icon.x && r.y <= icon.y && r.x + r.w >= icon.x + icon.w && r.y + r.h >= icon.y + icon.h));
        }
        CHECK(f.where("W").has_value()); // its title, below it
        // A click opens its system menu
        const struct nk_vec2 c = center(icon);
        f.run(at(c), std::ref(w));
        f.run(press_at(c), std::ref(w));
        f.run(release_at(c), std::ref(w));
        CHECK(w.state.icon_clicked);
        f.run(at(c), std::ref(w));
        CHECK(f.where("Restore").has_value());
        f.ui->key_event(nkx::ui::key::escape, true, {});
        f.ui->key_event(nkx::ui::key::escape, false, {});
        f.run(move(0, 0), std::ref(w));
        // A drag moves it
        drag(f, c, nk_vec2(c.x + 100, c.y - 50), w);
        CHECK(w.state.icon_at->x == doctest::Approx(124));
        CHECK(w.state.icon_at->y == doctest::Approx(480 - 72 - 50));
        // A double click restores it
        const struct nk_vec2 moved = center(nkx::ui::window_system_box(*f.ui, "W"));
        f.run(at(moved), std::ref(w));
        f.run([&](nk_context* ctx) {
            nk_input_motion(ctx, static_cast<int>(moved.x), static_cast<int>(moved.y));
            nk_input_button(ctx, NK_BUTTON_LEFT, static_cast<int>(moved.x), static_cast<int>(moved.y), nk_true);
            nk_input_button(ctx, NK_BUTTON_DOUBLE, static_cast<int>(moved.x), static_cast<int>(moved.y), nk_true);
        }, std::ref(w));
        f.run(release_at(moved), std::ref(w));
        CHECK(w.state.show == show_state::normal);
        f.run(move(0, 0), std::ref(w));
        CHECK(w.built);
    }

    TEST_CASE("desktop icons take free slots; arrange_window_icons puts them back in order (§30.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a, b;
        a.show = b.show = show_state::minimized;
        const nkx::ui::window_options o{.minimize = nkx::ui::on_minimize::icon};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a, o) {}
            nkx_ui_window(ui, "B", b, o) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(a.icon_at.has_value());
        REQUIRE(b.icon_at.has_value());
        CHECK(a.icon_at->x == doctest::Approx(24));
        CHECK(b.icon_at->x == doctest::Approx(80 + 24));
        CHECK(b.icon_at->y == doctest::Approx(480 - 72));
        // One placed on another's slot moves to the first free one; one placed elsewhere stays
        b.icon_at = nkx::point(24, 480 - 72); // (A's)
        f.run(move(0, 0), body);
        CHECK(a.icon_at->x == doctest::Approx(24));
        CHECK(b.icon_at->x == doctest::Approx(80 + 24));
        // A slot left this frame is free to a window built after it
        a.icon_at = nkx::point(300, 200);
        b.icon_at = nkx::point(24, 480 - 72);
        f.run(move(0, 0), body);
        CHECK(a.icon_at->x == doctest::Approx(300));
        CHECK(b.icon_at->x == doctest::Approx(24));
        // One placed elsewhere keeps its place
        b.icon_at = nkx::point(160, 300);
        f.run(move(0, 0), body);
        CHECK(b.icon_at->x == doctest::Approx(160));
        nkx::ui::arrange_window_icons(*f.ui);
        f.run(move(0, 0), body);
        CHECK(a.icon_at->x == doctest::Approx(24));
        CHECK(a.icon_at->y == doctest::Approx(480 - 72));
        CHECK(b.icon_at->x == doctest::Approx(80 + 24));
        a.icon_at = nkx::point(300, 200); // (arranged once: a move afterwards stays)
        f.run(move(0, 0), body);
        CHECK(a.icon_at->x == doctest::Approx(300));
    }

    TEST_CASE("a window doesn't snap to a desktop icon (§30.3 review)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state icon;
        icon.show = show_state::minimized;
        icon.icon_at = nkx::point(300, 300);
        one_window w;
        w.state.bounds = nk_rect(100, 50, 150, 100);
        w.options.snap = 8;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "I", icon, {.minimize = nkx::ui::on_minimize::icon}) {}
            w(ui);
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // Its right edge 4 pixels left of the icon's left edge (300): no snap
        const struct nk_vec2 grab = center(layout_of(f, w.state.bounds, w.options).title);
        f.run(at(grab), body);
        f.run(press_at(grab), body);
        f.run(at(nk_vec2(grab.x + 46, grab.y + 200)), body);
        f.run(release_at(nk_vec2(grab.x + 46, grab.y + 200)), body);
        CHECK(w.state.bounds.x == doctest::Approx(146));
    }

    TEST_CASE("a window after an icon has Nuklear's background again (§30.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a, b;
        a.show = show_state::minimized;
        b.bounds = nk_rect(200, 100, 200, 150);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "A", a, {.minimize = nkx::ui::on_minimize::icon}) {}
            nkx_ui_window(ui, "B", b) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const nkx::ui::frame_layout l = layout_of(f, b.bounds);
        const struct nk_vec2 c = center(l.client);
        CHECK(std::ranges::any_of(f.fills, [&](const struct nk_rect& r) {
            return r.x <= c.x && r.y <= c.y && r.x + r.w >= c.x && r.y + r.h >= c.y;
        }));
    }

    TEST_CASE("an icon's own minimize button (a painter's) restores a window, asking no minimizing (§30.3)") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        struct bar_icons final : nkx::ui::window_painter {
            [[nodiscard]] nkx::ui::frame_layout lay_out_icon(const nkx::ui::frame_view& v,
                                                             const nkx::ui::resolved_theme& t) const override {
                nkx::ui::frame_layout l = nkx::ui::default_window_painter().lay_out_icon(v, t);
                l.minimize = nk_rect(v.bounds.x + v.bounds.w, v.bounds.y, 10, 10); // (beside the icon)
                return l;
            }
        } painter;
        f.ui->set_window_painter(&painter);
        one_window w;
        w.state.show = show_state::minimized;
        w.options.buttons = caption_buttons::minimize;
        w.options.minimize = nkx::ui::on_minimize::icon;
        // A window under it: the icon's button is the icon window's, covering it there
        nkx::ui::window_state under;
        under.bounds = nk_rect(0, 0, 640, 480);
        struct nk_vec2 b{-100, -100};
        bool covered = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "Under", under) {}
            w(ui);
            covered = nkx::ui::covered(ui, "Under", b);
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(w.state.icon_at.has_value());
        b = nk_vec2(w.state.icon_at->x + 32 + 5, w.state.icon_at->y + 5);
        f.run(at(b), body);
        CHECK(covered);
        f.run(press_at(b), body);
        f.run(release_at(b), body);
        CHECK(w.state.show == show_state::normal);
        CHECK_FALSE(w.state.minimize_requested);
        f.ui->set_window_painter(nullptr);
    }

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
    TEST_CASE("the press that activates a window acts on what it lands on: Nuklear's and the toolkit's widgets, in "
              "framed and plain windows, built before or after the active one (§31.6)") {
        for (int mode = 0; mode < 4; ++mode) {
            for (int which = 0; which < 5; ++which) {
                CAPTURE(mode);
                CAPTURE(which);
                const bool framed = mode < 2, a_first = mode % 2 == 0;
                menu_frames f;
                nkx::ui::window_state a, b;
                a.bounds = nk_rect(0, 0, 300, 300);
                b.bounds = nk_rect(200, 150, 300, 300); // over A's bottom right
                bool hit = false;
                std::string text;
                struct nk_rect r{};
                nk_size value = 0;
                const auto content = [&](nkx::ui::context& ui) {
                    nkx_row(ui, 28, 1) {
                        r = nkx::next_widget_bounds(ui);
                        switch (which) {
                            case 0: hit = nk_button_label(ui.native(), "nk") != 0 || hit; break;
                            case 1: hit = nkx::ui::button(ui, "ui") || hit; break;
                            case 2: hit = nkx::ui::edit(ui, "e", text).focused || hit; break;
                            case 3: nk_progress(ui.native(), &value, 100, nk_true); hit = value > 0 || hit; break;
                            default: hit = nk_option_label(ui.native(), "opt", nk_false) != 0 || hit; break;
                        }
                    }
                };
                const auto body = [&](nkx::ui::context& ui) {
                    const auto build_a = [&] {
                        if (framed) {
                            nkx_ui_window(ui, "A", a) { content(ui); }
                        } else {
                            nkx_window(ui, "A", nk_rect(0, 0, 300, 300), nkx::window_flags::title) { content(ui); }
                        }
                    };
                    const auto build_b = [&] {
                        if (framed) {
                            nkx_ui_window(ui, "B", b) {}
                        } else {
                            nkx_window(ui, "B", nk_rect(200, 150, 300, 300), nkx::window_flags::title) {}
                        }
                    };
                    if (a_first) {
                        build_a();
                        build_b();
                    } else {
                        build_b();
                        build_a();
                    }
                };
                f.run(move(0, 0), body);
                if (framed) {
                    nkx::ui::activate_window(*f.ui, "B");
                } else {
                    nk_window_set_focus(&f.ctx, "B");
                }
                f.run(move(0, 0), body);
                f.run(move(0, 0), body);
                REQUIRE(f.ctx.end == nk_window_find(&f.ctx, "B"));
                const struct nk_vec2 p = nk_vec2(r.x + r.w / 2, r.y + r.h / 2);
                f.run(at(p), body);
                f.run(press_at(p), body);
                f.run(release_at(p), body);
                f.run(at(p), body);
                CHECK(hit);
                CHECK(f.ctx.end == nk_window_find(&f.ctx, "A"));
            }
        }
    }
}
