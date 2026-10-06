#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, as Windows 3.1 shows it: the shared runner (wincommon::ui::dialog_box) with
 * Windows 3.1's dialog look: Helv 8 (the system font without a template font), black frames, and its own list
 * boxes, icon list and Program Manager's shortcut key field (docs/design/win311_progman.md §12)
 *
 * The toolkit makes it modal (the windows under it get no input), focuses its first control, and gives it Enter and
 * Escape: Enter presses the focused button, else the default one; Escape is Cancel (IDCANCEL). It runs the frame too
 * (a framed window of kind dialog, painted by wm::window_look): the caption drags a halftone outline, the system
 * menu has Move and Close, Alt+F4 closes.
 */

#include "look/theme.hh"
#include "res/ne_module.hh"
#include "wm/window.hh"

#include "wincommon/ui/dialog_box.hh"

#include <optional>
#include <string>

namespace win311::ui {
    using look::irect;
    using wincommon::ui::id_cancel;
    using wincommon::ui::id_ok;
    using wincommon::ui::list_row;

    /// Windows 3.1's template dialogs
    class dialog_look final : public wincommon::ui::dialog_look {
        public:
            explicit dialog_look(const look::theme& t) noexcept : m_theme(&t) {}

            [[nodiscard]] const nkx::sdlpp::font& font(const res::dialog_template& tmpl) const override;
            [[nodiscard]] struct nk_vec2 frame_size() const override;
            [[nodiscard]] irect screen() const override;
            [[nodiscard]] bool system_box() const override { return true; }
            [[nodiscard]] struct nk_color static_color(int shade) const override;
            void etched(const nkx::canvas& c, irect r) const override;
            void group_box(const nkx::canvas& c, irect r, std::string_view text, const nkx::sdlpp::font& font,
                           int base_x) const override;
            void placeholder(const nkx::canvas& c, irect r) const override;
            /// List boxes (rows, or a multicolumn icon list) and Program Manager's shortcut key field ("pmhotkey")
            wincommon::ui::control_outcome control(nkx::ui::context& ui, std::string_view name,
                                                   const res::dialog_control& ctl, wincommon::ui::control_state& state,
                                                   irect r) const override;

        private:
            const look::theme* m_theme;
    };

    class dialog_box : public wincommon::ui::dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs). `in_pixels`: the
            /// template's rectangles are pixels already (a layout made in code: message boxes)
            dialog_box(res::dialog_template tmpl, std::string name, bool in_pixels = false);

            /// Shows it: where its template puts it, relative to `owner_client` (the owner's client area's top-left on
            /// the screen), kept on the screen; centered on the screen without an owner, or a template at 0, 0, with
            /// DS_CENTER or in pixels
            void open(const look::theme& t, std::optional<wm::ipoint> owner_client = std::nullopt);

            /**
             * Builds the dialog for this frame (at the frame's top level, after the windows): the ID of the button
             * pressed (IDOK on Enter with no other default, IDCANCEL on Escape or Close; a list box's ID when one is
             * double-clicked or Enter is pressed on it), or nullopt
             */
            std::optional<std::uint16_t> run(nkx::ui::context& ui, const look::theme& t);
    };
}
