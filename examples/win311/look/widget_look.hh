#pragma once

/**
 * @file widget_look.hh
 * @brief Windows 3.1's containers and lists, as the toolkit's widget painter: so far icon views (the desktop's
 * minimized windows, Program Manager's groups): titles in the icon title font, wrapped as USER wraps them (a line
 * broken at a space keeps it), highlighted 2 pixels wider than the text on each side and 2 taller when selected in
 * the active view; no focus rectangle
 */

#include "look/theme.hh"

#include <nuklearpp/ui/widgets.hh>

namespace win311::look {
    class widget_look final : public nkx::ui::widget_painter {
        public:
            explicit widget_look(const theme& t)
                : m_theme(&t) {
            }

            [[nodiscard]] nkx::ui::icon_view_metrics icon_metrics(const nkx::ui::resolved_theme& theme,
                                                               const struct nk_user_font* font) const override;
            [[nodiscard]] std::vector<std::string> icon_title_lines(const struct nk_user_font* font,
                                                                    std::string_view title, float width,
                                                                    bool wrap) const override;
            void icon_item(const nkx::canvas& c, const nkx::ui::icon_item_view& item,
                           const nkx::ui::resolved_theme& theme) const override;

        private:
            const theme* m_theme;
    };
}
