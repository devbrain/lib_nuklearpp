#pragma once

/**
 * @file taskbar.hh
 * @brief The taskbar: a raised bar along the screen's bottom with the Start button at its left and the
 * notification area's clock at its right (task buttons come with windows, step 4)
 */

#include "look/paint.hh"
#include "look/theme.hh"

#include <nuklearpp/nuklearpp.hh>

#include <optional>
#include <string>
#include <vector>

namespace win95::shell {
    class taskbar {
        public:
            /// `am`, `pm`: what the format's "tt" shows (WIN.INI's s1159, s2359)
            taskbar(const look::theme& t, std::string start_text, std::string time_format, std::string am,
                    std::string pm);

            /// The taskbar's Nuklear window
            static constexpr const char* window_name = "##win95.taskbar";

            /// The bar, as the registry places it (it reaches past the screen by its edge). Its buttons are laid out
            /// for a bar along the top or the bottom
            [[nodiscard]] look::irect bounds() const noexcept;
            /// The part of the screen it leaves to the desktop and windows
            [[nodiscard]] look::irect work_area() const noexcept;
            [[nodiscard]] look::irect start_button() const noexcept;
            [[nodiscard]] look::irect tray() const noexcept;

            /// A window's button
            struct task {
                std::string title;
                const nkx::sdlpp::texture* icon{nullptr}; ///< 16 x 16
                bool active{false};                         ///< pressed, its text bold
            };
            /// Button `i` of `count`: after the Start button, 160 pixels wide or the room divided among them (they
            /// narrow without limit: Windows' second row isn't done)
            [[nodiscard]] look::irect task_button(std::size_t i, std::size_t count) const noexcept;
            /// The button under `p`, of `count`
            [[nodiscard]] std::optional<std::size_t> task_at(struct nk_vec2 p, std::size_t count) const noexcept;

            /// The current time as the clock shows it
            [[nodiscard]] std::string clock_text() const;

            /// Paints it; `start_open`: the Start menu is open (its button is pressed)
            void paint(nkx::context_ref ctx, bool start_open, const std::vector<task>& tasks = {}) const;

        private:
            const look::theme* m_theme;
            std::string m_start_text;
            std::string m_time_format; ///< "H:mm": H or HH (24 hours), h or hh (12), mm, tt
            std::string m_am;
            std::string m_pm;
    };

    /// WIN.INI [intl]'s time format, without seconds, as the clock shows it ("H:mm" for iTime=1, iTLZero=0)
    [[nodiscard]] std::string clock_format(int i_time, int i_tlzero, std::string_view separator, std::string_view am,
                                           std::string_view pm);

    /// `format` applied to hours and minutes (0-23, 0-59); "tt" is `am` or `pm`
    [[nodiscard]] std::string format_time(std::string_view format, int hours, int minutes, std::string_view am = "AM",
                                          std::string_view pm = "PM");
}
