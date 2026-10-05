#pragma once

/**
 * @file start_menu.hh
 * @brief The Start menu: EXPLORER.EXE's template (menu 204) with the Start Menu folder's tree under Programs,
 * Favorites and Recent under Favorites and Documents, SHELL32's and the registry's Find items, built as a toolkit
 * menu on the Start button
 */

#include "look/paint.hh"
#include "look/theme.hh"
#include "res/installation.hh"
#include "res/shell.hh"

#include <nuklearpp/ui/ui.hh>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace win95::shell {
    /// What the Start menu's commands are (EXPLORER.EXE's IDs)
    enum class start_command : std::uint16_t {
        none = 0,
        run = 401,
        help = 503,
        shut_down = 506,
        control_panel = 505,
        printers = 510,
        taskbar = 413,
        open_item = 1, ///< a shortcut or a file of a folder's
    };

    struct start_choice {
        start_command command{start_command::none};
        std::optional<res::menu_entry> entry; ///< open_item's
    };

    class start_menu {
        public:
            start_menu(const res::installation& inst, const look::theme& t);

            /// The toolkit menu title of the Start button
            static constexpr const char* title = "##win95.start";

            /// Declares the menu on the Start button `button`; what was chosen this frame
            [[nodiscard]] start_choice build(nkx::ui::context& ui, look::irect button) const;

            /// The Start button's text ("Пуск")
            [[nodiscard]] const std::string& button_text() const noexcept { return m_button_text; }

        private:
            struct item {
                std::string text;                     ///< with `&` marks
                std::optional<res::icon_ref> icon;
                std::uint16_t command{0};
                bool separator{false};
                bool submenu{false};
                bool grayed{false};
                std::vector<item> children;
                std::optional<res::menu_entry> entry;
            };

            void build_items(nkx::ui::context& ui, const std::vector<item>& items, int icon_size,
                             start_choice& choice) const;
            /// A folder's entries as items ("(Empty)" when it has none)
            [[nodiscard]] std::vector<item> folder_items(const res::menu_entry& folder) const;

            const res::installation* m_installation;
            const look::theme* m_theme;
            std::vector<item> m_items;
            std::string m_button_text;
            std::string m_empty; ///< "(пусто)"
    };
}
