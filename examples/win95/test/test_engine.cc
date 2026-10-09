/**
 * @file test_engine.cc
 * @brief The engine, on the installation NKX_WIN95_DIR names (skipped without one), on SDL's software renderer
 */

#include <doctest/doctest.h>

#include "engine/engine.hh"
#include "res/installation.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/surface.hh>

#include <cstdlib>
#include <memory>

TEST_SUITE("win95::engine") {
    TEST_CASE("apply installs the engine's painters on the toolkit; remove puts the defaults back") {
        const char* dir = std::getenv("NKX_WIN95_DIR");
        if (dir == nullptr) {
            MESSAGE("NKX_WIN95_DIR isn't set: skipped");
            return;
        }
        const auto inst = win95::res::installation::open(dir);
        REQUIRE_MESSAGE(inst.has_value(), (inst ? "" : inst.error()));
        auto surface = ::sdlpp::surface::create_rgb(800, 600, ::sdlpp::pixel_format_enum::RGBA8888);
        REQUIRE(surface.has_value());
        auto renderer = ::sdlpp::renderer::create_software(surface->get());
        REQUIRE(renderer.has_value());
        auto ui = nkx::sdlpp::context::create(*renderer);
        REQUIRE(ui.has_value());
        nkx::ui::context toolkit((*ui)->ref());

        auto engine = win95::engine::load(*inst, **ui);
        REQUIRE_MESSAGE(engine.has_value(), (engine ? "" : engine.error()));
        const win95::engine& e = **engine;
        e.apply(toolkit);
        CHECK(&toolkit.current_menu_painter() == &e.menu_painter());
        CHECK(&toolkit.current_window_painter() == &e.window_painter());
        CHECK(&toolkit.current_control_painter() == &e.control_painter());
        CHECK(&toolkit.current_widget_painter() == &e.widget_painter());
        CHECK(&toolkit.current_scrollbar_painter() == &e.scrollbar_painter());

        win95::engine::remove(toolkit);
        CHECK(&toolkit.current_menu_painter() == &nkx::ui::default_menu_painter());
        CHECK(&toolkit.current_window_painter() == &nkx::ui::default_window_painter());
        CHECK(&toolkit.current_control_painter() == &nkx::ui::default_control_painter());
        CHECK(&toolkit.current_widget_painter() == &nkx::ui::default_widget_painter());
        CHECK(&toolkit.current_scrollbar_painter() == &nkx::ui::default_scrollbar_painter());
    }

    TEST_CASE("an MDI child's frame: minimized, a 160 x 24 bar with its buttons; maximized, its parts in the menu bar") {
        const char* dir = std::getenv("NKX_WIN95_DIR");
        if (dir == nullptr) {
            MESSAGE("NKX_WIN95_DIR isn't set: skipped");
            return;
        }
        const auto inst = win95::res::installation::open(dir);
        REQUIRE_MESSAGE(inst.has_value(), (inst ? "" : inst.error()));
        auto surface = ::sdlpp::surface::create_rgb(800, 600, ::sdlpp::pixel_format_enum::RGBA8888);
        REQUIRE(surface.has_value());
        auto renderer = ::sdlpp::renderer::create_software(surface->get());
        REQUIRE(renderer.has_value());
        auto ui = nkx::sdlpp::context::create(*renderer);
        REQUIRE(ui.has_value());
        auto engine = win95::engine::load(*inst, **ui);
        REQUIRE_MESSAGE(engine.has_value(), (engine ? "" : engine.error()));
        const nkx::ui::window_painter& look = (*engine)->window_painter();
        const nkx::ui::resolved_theme theme{};
        using nkx::ui::caption_buttons;
        const caption_buttons all = caption_buttons::minimize | caption_buttons::maximize | caption_buttons::close;

        const nkx::ui::icon_slot_metrics im = look.icon_slots(theme);
        CHECK(im.icon.w == 160);
        CHECK(im.icon.h == 24);
        nkx::ui::frame_view icon{.bounds = nkx::rect(0, 376, 160, 24), .title = "Document", .buttons = all,
                                  .system_box = true, .iconic = true};
        const nkx::ui::frame_layout li = look.lay_out_icon(icon, theme);
        CHECK(li.close == nkx::rect(139, 381, 16, 14)); // 2 from the caption's right, as a frame's
        CHECK(li.maximize == nkx::rect(121, 381, 16, 14));
        CHECK(li.minimize == nkx::rect(105, 381, 16, 14)); // restores it
        CHECK(li.system_box == nkx::rect(0, 376, 105, 24)); // the rest takes the mouse
        CHECK(li.title.x == 3 + 2 + 16 + 2);
        CHECK(li.client.w * li.client.h == 0);
        CHECK(nkx::ui::hit_test(icon, li, nkx::point(140, 385)) == nkx::ui::frame_part::close);
        CHECK(nkx::ui::hit_test(icon, li, nkx::point(50, 385)) == nkx::ui::frame_part::system_box);

        nkx::ui::frame_view max{.bounds = nkx::rect(0, 40, 640, 400), .title = "Document", .buttons = all,
                                 .system_box = true, .maximized = true, .menu_bar = nkx::rect(0, 20, 640, 18)};
        const nkx::ui::frame_layout lm = look.lay_out_bar_controls(max, theme);
        CHECK(lm.client == nkx::rect(0, 40, 640, 400)); // no frame
        CHECK(lm.system_box == nkx::rect(2, 21, 16, 16));
        CHECK(lm.close == nkx::rect(622, 22, 16, 14));
        CHECK(lm.maximize == nkx::rect(604, 22, 16, 14));
        CHECK(lm.minimize == nkx::rect(588, 22, 16, 14));
        CHECK(nkx::ui::hit_test(max, lm, nkx::point(625, 25)) == nkx::ui::frame_part::close);
    }
}
