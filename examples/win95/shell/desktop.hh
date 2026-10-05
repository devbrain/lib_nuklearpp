#pragma once

/**
 * @file desktop.hh
 * @brief The desktop: its color, and its objects' icons in columns from the top left (IconSpacing x
 * IconVerticalSpacing apart), each titled under its icon; a click selects one, a double click opens it
 */

#include "look/paint.hh"
#include "look/theme.hh"
#include "res/shell.hh"

#include <nuklearpp/ui/ui.hh>

#include <optional>
#include <string>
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
            void paint(nkx::context_ref ctx) const;

            [[nodiscard]] const std::vector<res::desktop_object>& objects() const noexcept { return m_objects; }
            /// Object `i`'s icon and its title's rectangle
            [[nodiscard]] look::irect icon_rect(std::size_t i) const;
            [[nodiscard]] look::irect title_rect(std::size_t i) const;
            [[nodiscard]] std::optional<std::size_t> selected() const noexcept { return m_selected; }

        private:
            /// Object `i`'s title, wrapped to the grid's width
            [[nodiscard]] const std::vector<std::string>& lines(std::size_t i) const { return m_lines[i]; }

            const look::theme* m_theme;
            std::vector<res::desktop_object> m_objects;
            std::vector<std::vector<std::string>> m_lines;
            look::irect m_area;
            std::optional<std::size_t> m_selected;
    };

    /// `title`'s lines at most `width` pixels wide in `font`, broken at spaces (a word wider than that alone)
    [[nodiscard]] std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title, int width);
}
