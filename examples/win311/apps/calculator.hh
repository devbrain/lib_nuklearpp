#pragma once

/**
 * @file calculator.hh
 * @brief Calculator (CALC.EXE), standard mode, in a toolkit framed window: its menu from CALC.EXE, its keypad as
 * measured from Windows 3.1 at VGA (docs/design/win311_progman.md §13), the keys of the keyboard, the memory, Copy
 * and Paste, About Calculator
 */

#include "apps/calc_engine.hh"
#include "look/theme.hh"
#include "res/installation.hh"
#include "res/ne_module.hh"
#include "ui/dialog_box.hh"
#include "wm/desktop.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace win311::apps {
    using look::irect;

    class calculator {
        public:
            [[nodiscard]] static nkx::expected<std::unique_ptr<calculator>, std::string>
            create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer);

            /// Starts it (or brings it forward, restored, if it runs)
            void open(nkx::ui::context& ui);
            [[nodiscard]] bool is_open() const noexcept { return m_open; }

            /// Builds its window and its dialogs: at the frame's top level
            void build(nkx::ui::context& ui);

            /// Its icon on the desktop while it is minimized (each frame, before the desktop's update)
            void add_icon(wm::desktop& d) const;
            /// What the mouse did to its icon, and the icon's system menu (after the desktop's update, at the frame's
            /// top level)
            void icon_events(nkx::ui::context& ui, const wm::desktop& d);

            /// The window's outer rectangle at a client area's top-left (for tests and placement)
            [[nodiscard]] const nkx::ui::window_state& window() const noexcept { return m_state; }
            void move_to(int x, int y) noexcept;

        private:
            enum class action : std::uint8_t {
                d0, d1, d2, d3, d4, d5, d6, d7, d8, d9, point, add, subtract, multiply, divide, equals, sqrt,
                percent, reciprocal, negate, clear, clear_entry, back, mc, mr, ms, mplus,
            };
            struct key_def {
                const char* label;
                irect r;               ///< in the body (under the menu bar)
                struct nk_color frame; ///< the outline
                struct nk_color text;
                action what;
            };

            void press(action a);
            void command(std::uint16_t id, nkx::ui::context& ui);
            void keyboard(nkx::ui::context& ui);

            const look::theme* m_theme{nullptr};
            calc_engine m_engine;
            nkx::ui::window_state m_state;
            bool m_open{false};
            std::vector<key_def> m_keys;
            std::vector<res::menu_item> m_menu;
            std::vector<std::string> m_errors; ///< CALC.EXE's strings 67 to 70
            nkx::sdlpp::texture m_icon;
            std::optional<ui::dialog_box> m_about;
            std::optional<ui::dialog_box> m_message;
            int m_pressed{-1};        ///< the key held down with the mouse
            bool m_pressed_inside{false};
    };
}
