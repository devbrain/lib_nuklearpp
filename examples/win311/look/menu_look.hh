#pragma once

/**
 * @file menu_look.hh
 * @brief Windows 3.1's menus as a toolkit painter (nkx::ui::menu_painter): VGA metrics and painting, measured from
 * Windows 3.1 (docs/design/win311_progman.md §11)
 *
 * A popup has a 1-pixel WindowFrame border; items are as tall as the menu bar (18), separators 7 with their line
 * on the 4th row; labels start one check mark (14) and a pixel in; shortcut text is left-aligned one average
 * character (8) after the widest label; one check mark's width ends the item. A grayed item under the highlight
 * is drawn halftoned (USER's GrayString).
 */

#include "look/theme.hh"

#include <nuklearpp/ui/menu.hh>

namespace win311::look {
    class menu_look final : public nkx::ui::menu_painter {
        public:
            /// `bar_height`: the menu bar's height without its line
            menu_look(const theme& t, int bar_height)
                : m_theme(&t),
                  m_bar_height(bar_height) {
            }

            [[nodiscard]] nkx::ui::menu_metrics metrics(const nkx::ui::resolved_theme& theme,
                                                        const struct nk_user_font* font) const override;
            void popup(const nkx::canvas& c, const nkx::ui::popup_view& view, const nkx::ui::menu_metrics& m,
                       const nkx::ui::resolved_theme& theme) const override;
            void bar_title(const nkx::canvas& c, const nkx::ui::title_view& view, const nkx::ui::menu_metrics& m,
                           const nkx::ui::resolved_theme& theme) const override;

        private:
            const theme* m_theme;
            int m_bar_height;
    };
}
