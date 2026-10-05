/**
 * @file button_demo.cc
 * @brief "Button Demo" (extended.c's button_demo)
 */

#include "extended.hh"

#include <utility>

namespace gallery {
    void button_demo_window::draw(nkx::context_ref ctx, bool& open, const media& m) {
        auto win = nkx::window(ctx, open, "Button Demo", nk_rect(640, 270, 255, 610), extended::window_flags);
        if (!win || media_missing(ctx, m)) {
            return;
        }

        // A toolbar: an image menu and three image buttons
        nkx_menubar(ctx) {
            nkx_row(ctx, 40, 4, 40.0f) {
                nkx_menu(ctx, nkx::menu_id{"Music"}, m.play.image(), {110, 120}) {
                    nkx_grid(ctx, 25, 1) {
                        const std::pair<const nkx::sdlpp::texture*, const char*> items[] = {
                            {&m.play, "Play"}, {&m.stop, "Stop"}, {&m.pause, "Pause"},
                            {&m.next, "Next"}, {&m.prev, "Prev"}};
                        for (const auto& [icon, name] : items) {
                            if (nkx::menu_item(ctx, icon->image(), name)) {
                                m_last_action = name;
                            }
                        }
                    }
                }
                if (nkx::button(ctx, m.tools.image())) m_last_action = "Tools";
                if (nkx::button(ctx, m.cloud.image())) m_last_action = "Cloud";
                if (nkx::button(ctx, m.pen.image())) m_last_action = "Pen";
            }
        }

        extended::header(ctx, "Push buttons");
        extended::indented(ctx, 35, [&] { if (nkx::button(ctx, "Push me")) m_last_action = "Pushed"; });
        extended::indented(ctx, 35, [&] { if (nkx::button(ctx, m.rocket.image(), "Styled")) m_last_action = "Rocket"; });

        extended::header(ctx, "Repeater");
        extended::indented(ctx, 35, [&] {
            if (nkx::button(ctx, {.repeat = true}, "Press me")) m_last_action = "Repeating";
        });

        extended::header(ctx, "Toggle buttons");
        for (bool& toggle : m_toggles) {
            extended::indented(ctx, 35, [&] {
                if (nkx::button(ctx, "Toggle", toggle ? m.checked.image() : m.unchecked.image())) {
                    toggle = !toggle;
                }
            });
        }

        extended::header(ctx, "Radio buttons");
        for (int i = 0; i < 3; ++i) {
            extended::indented(ctx, 35, [&] {
                // extended.c's quirk kept: the selected option shows the outline
                if (nkx::button(ctx, "Select", m_option == i ? nkx::symbol::circle_outline : nkx::symbol::circle_solid)) {
                    m_option = i;
                }
            });
        }

        nkx_row(ctx, 20, 1) { nkx::label(ctx, "Last: ", m_last_action); }

        // Right-click anywhere in the window
        nkx_context_menu(ctx, win.bounds(), nk_vec2(150, 300)) {
            nkx_grid(ctx, 30, 1) {
                const std::pair<const nkx::sdlpp::texture*, const char*> items[] = {
                    {&m.copy, "Clone"}, {&m.del, "Delete"}, {&m.convert, "Convert"}, {&m.edit, "Edit"}};
                for (const auto& [icon, name] : items) {
                    if (nkx::menu_item(ctx, icon->image(), name)) {
                        m_last_action = name;
                    }
                }
            }
        }
    }
}
