#pragma once

/**
 * @file menu_look.hh
 * @brief Windows 95's menus, as a toolkit menu painter: the raised frame, navy highlight, embossed grayed text,
 * the submenu arrow; popups with icons (the Start menu's) and the Start menu's banner in their band
 */

#include "look/theme.hh"

#include <nuklearpp/ui/menu.hh>

namespace win95::shell {
    class menu_look final : public nkx::ui::menu_painter {
        public:
            explicit menu_look(const look::theme& t)
                : m_theme(&t) {
            }

            /// The Start menu's style: 32-pixel items with large icons beside the banner
            [[nodiscard]] static nkx::ui::popup_style start_menu_style();
            /// Its submenus': small icons
            [[nodiscard]] static nkx::ui::popup_style submenu_style();

            [[nodiscard]] nkx::ui::menu_metrics metrics(const nkx::ui::resolved_theme& theme,
                                                        const struct nk_user_font* font) const override;
            [[nodiscard]] nkx::ui::menu_metrics popup_metrics(const nkx::ui::menu_metrics& m,
                                                              const nkx::ui::popup_style& style) const override;
            void popup(const nkx::canvas& c, const nkx::ui::menu_popup_view& view, const nkx::ui::menu_metrics& m,
                       const nkx::ui::resolved_theme& theme) const override;
            void bar_title(const nkx::canvas& c, const nkx::ui::menu_title_view& view, const nkx::ui::menu_metrics& m,
                           const nkx::ui::resolved_theme& theme) const override;
            void bar(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::menu_metrics& m,
                     const nkx::ui::resolved_theme& theme) const override;

        private:
            const look::theme* m_theme;
    };
}
