/**
 * @file test_engine.cc
 * @brief The engine, on the installation NKX_WIN311_DIR names (skipped without one), on SDL's software renderer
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

TEST_SUITE("win311::engine") {
    TEST_CASE("apply installs the engine's painters on the toolkit; remove puts the defaults back") {
        const char* dir = std::getenv("NKX_WIN311_DIR");
        if (dir == nullptr) {
            MESSAGE("NKX_WIN311_DIR isn't set: skipped");
            return;
        }
        const auto inst = win311::res::installation::open(dir);
        REQUIRE_MESSAGE(inst.has_value(), (inst ? "" : inst.error()));
        auto surface = ::sdlpp::surface::create_rgb(640, 480, ::sdlpp::pixel_format_enum::RGBA8888);
        REQUIRE(surface.has_value());
        auto renderer = ::sdlpp::renderer::create_software(surface->get());
        REQUIRE(renderer.has_value());
        auto ui = nkx::sdlpp::context::create(*renderer);
        REQUIRE(ui.has_value());
        nkx::ui::context toolkit((*ui)->ref());

        auto engine = win311::engine::load(*inst, **ui);
        REQUIRE_MESSAGE(engine.has_value(), (engine ? "" : engine.error()));
        const win311::engine& e = **engine;
        e.apply(toolkit);
        CHECK(&toolkit.current_menu_painter() == &e.menu_painter());
        CHECK(&toolkit.current_window_painter() == &e.window_painter());
        CHECK(&toolkit.current_control_painter() == &e.control_painter());
        CHECK(&toolkit.current_widget_painter() == &e.widget_painter());
        CHECK(&toolkit.current_scrollbar_painter() == &e.scrollbar_painter());

        win311::engine::remove(toolkit);
        CHECK(&toolkit.current_menu_painter() == &nkx::ui::default_menu_painter());
        CHECK(&toolkit.current_window_painter() == &nkx::ui::default_window_painter());
        CHECK(&toolkit.current_control_painter() == &nkx::ui::default_control_painter());
        CHECK(&toolkit.current_widget_painter() == &nkx::ui::default_widget_painter());
        CHECK(&toolkit.current_scrollbar_painter() == &nkx::ui::default_scrollbar_painter());
    }
}
