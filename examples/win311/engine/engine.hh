#pragma once

/**
 * @file engine.hh
 * @brief The Windows 3.11 engine: its theme (read from an installation) and the toolkit painters that draw with it
 * (docs/design/engines.md §3)
 *
 * Applied to a toolkit context, the toolkit's framed windows, menus, dialog controls, scroll bars and icon views
 * look like Windows 3.1's; removed, they are the toolkit's default again. The application draws its own parts with
 * the engine's theme and painters.
 */

#include "look/control_look.hh"
#include "look/menu_look.hh"
#include "look/theme.hh"
#include "look/widget_look.hh"
#include "res/installation.hh"
#include "wm/frame.hh"
#include "wm/scrollbar.hh"
#include "wm/window_look.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/context.hh>

#include <memory>
#include <string>

namespace win311 {
    class engine {
        public:
            /// Reads the theme from `inst` (its textures on `ui`'s renderer) and makes the painters
            [[nodiscard]] static nkx::expected<std::unique_ptr<engine>, std::string> load(const res::installation& inst,
                                                                                      nkx::sdlpp::context& ui);

            /// Sets the toolkit's painters to this engine's (it must outlive their use: remove() first)
            void apply(nkx::ui::context& toolkit) const;
            /// Sets the toolkit's painters back to the defaults
            static void remove(nkx::ui::context& toolkit);

            [[nodiscard]] const look::theme& theme() const noexcept { return *m_theme; }
            /// The frames' metrics (from the border width)
            [[nodiscard]] const wm::metrics& metrics() const noexcept { return m_metrics; }
            [[nodiscard]] const look::menu_look& menu_painter() const noexcept { return *m_menu; }
            [[nodiscard]] const wm::window_look& window_painter() const noexcept { return *m_window; }
            [[nodiscard]] const look::control_look& control_painter() const noexcept { return *m_control; }
            [[nodiscard]] const look::widget_look& widget_painter() const noexcept { return *m_widget; }
            [[nodiscard]] const wm::scrollbar_look& scrollbar_painter() const noexcept { return *m_scrollbar; }

        private:
            engine() = default;

            std::unique_ptr<look::theme> m_theme;
            wm::metrics m_metrics;
            std::unique_ptr<look::menu_look> m_menu;
            std::unique_ptr<wm::window_look> m_window;
            std::unique_ptr<look::control_look> m_control;
            std::unique_ptr<look::widget_look> m_widget;
            std::unique_ptr<wm::scrollbar_look> m_scrollbar;
    };
}
