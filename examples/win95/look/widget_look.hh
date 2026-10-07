#pragma once

/**
 * @file widget_look.hh
 * @brief Windows 95's containers and lists, as the toolkit's widget painter: so far icon views (the desktop, folder
 * windows): MS Sans Serif titles 3 pixels wider than their text each side, highlighted when selected in the active
 * view (the face color in an inactive one), the focus rectangle around them
 */

#include "look/theme.hh"

#include <nuklearpp/ui/widgets.hh>

namespace win95::look {
    class widget_look final : public nkx::ui::widget_painter {
        public:
            explicit widget_look(const theme& t)
                : m_theme(&t) {
            }

            [[nodiscard]] nkx::ui::icon_view_metrics icon_metrics(const nkx::ui::resolved_theme& theme,
                                                               const struct nk_user_font* font) const override;
            void icon_item(const nkx::canvas& c, const nkx::ui::icon_item_view& item,
                           const nkx::ui::resolved_theme& theme) const override;

        private:
            const theme* m_theme;
    };
}
