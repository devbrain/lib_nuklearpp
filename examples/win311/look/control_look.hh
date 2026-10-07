#pragma once

/**
 * @file control_look.hh
 * @brief Windows 3.1's dialog controls as a toolkit painter (nkx::ui::control_painter), measured from Windows 3.1
 * at VGA (docs/design/win311_progman.md §12)
 *
 * Push buttons: a black border with its corners cut (two pixels for the default button), a two-pixel bevel, the
 * label centered, a dotted focus rectangle around it. Check boxes and radio buttons: the display driver's
 * OBM_CHECKBOXES, the label 18 pixels right of the box. Text fields: a black border round white. Static text: the
 * dialog font, word-wrapped. Everything in the dialog font (bold Helv 8).
 */

#include "look/theme.hh"

#include <nuklearpp/ui/keyboard.hh>

namespace win311::look {
    class control_look final : public nkx::ui::control_painter {
        public:
            explicit control_look(const theme& t)
                : m_theme(&t) {
            }

            [[nodiscard]] bool draws_controls() const override { return true; }
            void button(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override;
            void checkbox(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override;
            void radio(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override;
            void label(const nkx::canvas& c, const nkx::ui::control_view& v,
                       const nkx::ui::label_options& options, const nkx::ui::resolved_theme&) const override;
            void edit_style(struct nk_style_edit& style) const override;
            void edit_frame(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const override;
            [[nodiscard]] float combo_height(const struct nk_user_font* font) const override;
            [[nodiscard]] float drop_row_height(const struct nk_user_font* font) const override;
            void combo_box(const nkx::canvas& c, const nkx::ui::control_view& v,
                           const struct nk_style& style, const nkx::ui::resolved_theme&) const override;
            void drop_list(const nkx::canvas& c, const nkx::ui::drop_list_view& v,
                           const struct nk_style& style, const nkx::ui::resolved_theme&) const override;

        private:
            void toggle(const nkx::canvas& c, const nkx::ui::control_view& v, int row) const;
            /// The font of the view: the system font (message boxes), else the dialog font
            [[nodiscard]] const nkx::sdlpp::font& font_of(const nkx::ui::control_view& v) const;

            const theme* m_theme;
    };
}
