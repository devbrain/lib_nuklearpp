#pragma once

/**
 * @file desktop.hh
 * @brief The desktop's icons: minimized top-level windows (Program Manager, Calculator), as Windows 3.1 shows them
 *
 * Each frame, every program whose window is minimized adds its icon; the desktop places it (where it was last, else
 * in the first free slot of the grid along the screen's bottom, IconSpacing apart, rows upward), handles the mouse
 * and paints the icons with their titles. A click on an icon is reported (the program opens its system menu there,
 * as a toolkit menu that opens on a click); a double click restores; a drag moves the icon. The icon pressed last
 * is the selected one: its title is highlighted.
 */

#include "look/theme.hh"
#include "wm/window.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace win311::wm {
    class desktop {
        public:
            explicit desktop(const look::theme& t)
                : m_theme(&t) {
            }

            /// The desktop's Nuklear window (a background window, under every other)
            static constexpr const char* window_name = "##desktop";

            struct icon {
                std::string id;     ///< the program's (stable across frames)
                std::string title;
                const nkx::sdlpp::texture* image{nullptr};
            };

            /// What the mouse did to an icon this frame
            struct events {
                bool clicked{false};  ///< pressed and released without moving: open its system menu
                bool restore{false};  ///< double-clicked
            };

            /// Starts the frame's icons
            void begin_frame();
            /// A minimized window's icon, this frame (before update)
            void add(icon i);
            /// The mouse on the icons (after the icons are added, before the windows are built)
            void update(nkx::ui::context& ui);
            [[nodiscard]] events events_of(std::string_view id) const;
            /// Where icon `id` is (empty if it wasn't added this frame)
            [[nodiscard]] look::irect rect_of(std::string_view id) const;
            /// Paints the icons and their titles (in the desktop's window)
            void paint(nkx::context_ref ctx) const;

            /// Arranges the icons in the grid, in the order added
            void arrange();
            /// The grid's slot `n` (0: bottom left)
            [[nodiscard]] look::irect slot(int n) const;

        private:
            [[nodiscard]] bool taken(const ipoint& at, std::string_view except) const;

            const look::theme* m_theme;
            std::vector<icon> m_icons;                ///< this frame's, in the order added
            std::vector<std::string> m_prev;          ///< last frame's icons' IDs
            std::map<std::string, ipoint, std::less<>> m_at; ///< where each program's icon is (kept while it's restored)
            std::map<std::string, events, std::less<>> m_events;
            std::string m_selected;
            // The icon pressed, waiting for its release (a click) or being dragged
            std::string m_pressed;
            struct nk_vec2 m_press{};
            ipoint m_press_at;
            bool m_moved{false};
    };
}
