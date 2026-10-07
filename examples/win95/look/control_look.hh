#pragma once

/**
 * @file control_look.hh
 * @brief Windows 95's dialog controls as a toolkit painter (nkx::ui::control_painter), measured on Windows 95
 * (docs/design/win95_shell.md §6)
 *
 * Push buttons: raised (highlight and 3D light; dark shadow and shadow), the default one inside a black frame, a
 * dotted focus rectangle 4 pixels in. Check boxes: a 13-pixel sunken white box with Marlett's check, the label 18
 * pixels right of the box. Radio buttons: Marlett's circle parts. Text fields and combo boxes: sunken and white, a
 * combo box's button raised with Marlett's arrow. Everything in MS Sans Serif 8.
 */

#include "look/theme.hh"

#include <nuklearpp/ui/keyboard.hh>

namespace win95::look {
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
            /// An editable combo box: one sunken white box, the text field in it up to the button
            [[nodiscard]] struct nk_rect edit_combo_field(struct nk_rect box) const override;
            void edit_combo(const nkx::canvas& c, const nkx::ui::control_view& v,
                            const struct nk_style& style, const nkx::ui::resolved_theme&) const override;

            /// A combo box's drop button, at the right of `box`
            void drop_button(const nkx::canvas& c, struct nk_rect box, bool pressed) const;

        private:
            /// The label of a check box or radio button, its focus rectangle around it
            void toggle_label(const nkx::canvas& c, const nkx::ui::control_view& v, int box_size) const;

            const theme* m_theme;
    };
}
