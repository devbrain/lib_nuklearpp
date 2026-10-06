#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, as Windows 95 shows it: the shared runner (wincommon::ui::dialog_box) with
 * Windows 95's dialog look: MS Sans Serif 8, etched lines and group boxes, sunken placeholders, and an editable combo
 * box (Run's)
 */

#include "look/paint.hh"
#include "look/theme.hh"
#include "res/installation.hh"

#include "wincommon/ui/dialog_box.hh"

#include <optional>
#include <string>

namespace win95::ui {
    using look::irect;
    using wincommon::ui::id_cancel;
    using wincommon::ui::id_ok;

    /// Windows 95's template dialogs
    class dialog_look final : public wincommon::ui::dialog_look {
        public:
            explicit dialog_look(const look::theme& t) noexcept : m_theme(&t) {}

            [[nodiscard]] const nkx::sdlpp::font& font(const wincommon::res::dialog_template& tmpl) const override;
            [[nodiscard]] struct nk_vec2 frame_size() const override;
            [[nodiscard]] irect screen() const override;
            [[nodiscard]] bool system_box() const override { return false; }
            [[nodiscard]] struct nk_color static_color(int shade) const override;
            /// Shadow, highlight a pixel in
            void etched(const nkx::canvas& c, irect r) const override;
            void group_box(const nkx::canvas& c, irect r, std::string_view text, const nkx::sdlpp::font& font,
                           int base_x) const override;
            /// A sunken white box
            void placeholder(const nkx::canvas& c, irect r) const override;
            /// An editable combo box (CBS_DROPDOWN): its text field, and its button opening the history
            wincommon::ui::control_outcome control(nkx::ui::context& ui, std::string_view name,
                                                   const wincommon::res::dialog_control& ctl,
                                                   wincommon::ui::control_state& state, irect r) const override;

        private:
            const look::theme* m_theme;
    };

    class dialog_box : public wincommon::ui::dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs)
            dialog_box(wincommon::res::dialog_template tmpl, std::string name);

            /// Shows it: centered on the screen (DS_CENTER, or a template at 0, 0), else at the template's position
            /// from `owner` (a screen point: the owner's client area; the screen's corner without one), kept on the
            /// screen
            void open(const look::theme& t, std::optional<look::irect> owner = std::nullopt);

            /**
             * Builds the dialog for this frame (at the frame's top level, after the windows): the ID of the button
             * pressed (IDOK on Enter with no other default, IDCANCEL on Escape or Close), or nullopt
             */
            std::optional<std::uint16_t> run(nkx::ui::context& ui, const look::theme& t);
    };
}
