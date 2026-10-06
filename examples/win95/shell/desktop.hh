#pragma once

/**
 * @file desktop.hh
 * @brief The desktop: its color, and its objects' icons in columns from the top left (IconSpacing x
 * IconVerticalSpacing apart), each titled under its icon: the toolkit's icon view, painted by look::widget_look; a
 * click selects one, a double click opens it
 */

#include "look/paint.hh"
#include "look/theme.hh"
#include "res/shell.hh"

#include <nuklearpp/ui/ui.hh>

#include <optional>
#include <vector>

namespace win95::shell {
    class desktop {
        public:
            desktop(const look::theme& t, std::vector<res::desktop_object> objects, look::irect work_area);

            /// The desktop's Nuklear window (a background window, under every other)
            static constexpr const char* window_name = "##win95.desktop";

            /// The mouse on the icons (before the windows are built); the object double-clicked, if any
            [[nodiscard]] std::optional<std::size_t> update(nkx::ui::context& ui);
            /// Paints the desktop and its icons (in the desktop's window)
            void paint(const nkx::ui::context& ui) const;

            [[nodiscard]] const std::vector<res::desktop_object>& objects() const noexcept { return m_objects; }
            [[nodiscard]] std::optional<std::size_t> selected() const noexcept;

        private:
            const look::theme* m_theme;
            std::vector<res::desktop_object> m_objects;
            look::irect m_area;
            nkx::ui::icon_view_state m_view;
    };
}
