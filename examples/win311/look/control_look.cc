/**
 * @file control_look.cc
 * @brief Windows 3.1's dialog controls
 */

#include "look/control_look.hh"

#include "look/paint.hh"

#include <nuklearpp/ui/dialog.hh>

namespace win311::look {
    using res::sys_color;

    namespace {
        [[nodiscard]] irect pixels(struct nk_rect r) {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }
    }

    const nkx::sdlpp::font& control_look::font_of(const nkx::ui::control_view& v) const {
        return v.font == &m_theme->system_font().native() ? m_theme->system_font() : m_theme->dialog_font();
    }

    void control_look::button(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        const struct nk_color frame = t.color(sys_color::window_frame);
        // The border, its corners cut; a default button's is two pixels (the inner one whole)
        fill(c, {r.x + 1, r.y, r.w - 2, 1}, frame);
        fill(c, {r.x + 1, r.bottom() - 1, r.w - 2, 1}, frame);
        fill(c, {r.x, r.y + 1, 1, r.h - 2}, frame);
        fill(c, {r.right() - 1, r.y + 1, 1, r.h - 2}, frame);
        if (v.is_default) {
            outline(c, r.inset(1), frame);
        }
        const irect b = r.inset(v.is_default ? 2 : 1);
        fill(c, b, t.color(sys_color::btn_face));
        if (v.pressed) {
            // Pushed: a shadow line along the top and the left, the label a pixel down and right
            fill(c, {b.x, b.y, b.w, 1}, t.color(sys_color::btn_shadow));
            fill(c, {b.x, b.y, 1, b.h}, t.color(sys_color::btn_shadow));
        } else {
            const struct nk_color light = t.color(sys_color::btn_highlight);
            const struct nk_color dark = t.color(sys_color::btn_shadow);
            fill(c, {b.x, b.y, b.w - 1, 1}, light);
            fill(c, {b.x, b.y + 1, b.w - 2, 1}, light);
            fill(c, {b.x, b.y, 1, b.h - 1}, light);
            fill(c, {b.x + 1, b.y, 1, b.h - 2}, light);
            fill(c, {b.right() - 1, b.y, 1, b.h}, dark);
            fill(c, {b.right() - 2, b.y + 1, 1, b.h - 1}, dark);
            fill(c, {b.x, b.bottom() - 1, b.w, 1}, dark);
            fill(c, {b.x + 1, b.bottom() - 2, b.w - 1, 1}, dark);
        }
        const nkx::sdlpp::font& font = font_of(v);
        const int fh = static_cast<int>(font.height());
        const int tw = text_width(font, v.text);
        const int shift = v.pressed ? 1 : 0;
        // Centered as Windows does it (measured: as if the text were 3 pixels wider)
        const int tx = r.x + (r.w - 3 - tw) / 2 + shift;
        const int ty = r.y + (r.h - fh) / 2 + shift;
        text(c, font, v.text, tx, ty, t.color(v.disabled ? sys_color::gray_text : sys_color::btn_text));
        if (v.focused) {
            focus_rect(c, {tx - 2, ty - 1, tw + 5, fh + 2}, inverse(t.color(sys_color::btn_face)));
        }
    }

    void control_look::toggle(const nkx::canvas& c, const nkx::ui::control_view& v, int row) const {
        const theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        // OBM_CHECKBOXES: 14-pixel columns (off, on, pushed off, pushed on), 13-pixel rows (check box, radio)
        const int column = (v.checked ? 1 : 0) + (v.pressed ? 2 : 0);
        constexpr int box = 13;
        bitmap_part(c, t, obm::checkboxes, {column * 14, row * 13, box, box}, r.x, r.y + (r.h - box) / 2);
        const nkx::sdlpp::font& font = font_of(v);
        const int fh = static_cast<int>(font.height());
        const int tx = r.x + 18;
        const int ty = r.y + (r.h - fh + 1) / 2; // centered, rounding down the line (VGA: Run Minimized)
        text(c, font, v.text, tx, ty, t.color(v.disabled ? sys_color::gray_text : sys_color::window_text));
        if (v.focused) {
            focus_rect(c, {tx - 2, ty, text_width(font, v.text) + 4, fh}, inverse(t.color(sys_color::window)));
        }
    }

    void control_look::checkbox(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        toggle(c, v, 0);
    }

    void control_look::radio(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        toggle(c, v, 1);
    }

    void control_look::label(const nkx::canvas& c, const nkx::ui::control_view& v,
                             const nkx::ui::label_options& options, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const nkx::sdlpp::font& font = font_of(v);
        const irect r = pixels(v.bounds);
        const int fh = static_cast<int>(font.height());
        const struct nk_color ink = t.color(v.disabled ? sys_color::gray_text : sys_color::window_text);
        // Static text: word-wrapped (DT_WORDBREAK) unless asked not to, each line aligned in the control
        const std::vector<std::string_view> lines = options.wrap ? nkx::ui::wrap_text(&font.native(), v.text,
                                                                                        static_cast<float>(r.w))
                                                                 : std::vector<std::string_view>{v.text};
        int y = r.y;
        for (const std::string_view line : lines) {
            const int w = text_width(font, line);
            const int x = (options.align & NK_TEXT_ALIGN_RIGHT) != 0    ? r.right() - w
                          : (options.align & NK_TEXT_ALIGN_CENTERED) != 0 ? r.x + (r.w - w) / 2
                                                                         : r.x;
            text(c, font, line, x, y, ink);
            y += fh;
        }
    }

    void control_look::edit_style(struct nk_style_edit& s) const {
        const theme& t = *m_theme;
        // White, the text three pixels in; the black border is edit_frame's (Nuklear's stroke falls outside the
        // field on its right and bottom at whole pixels)
        s.normal = s.hover = s.active = nk_style_item_color(t.color(sys_color::window));
        s.border_color = t.color(sys_color::window_frame);
        s.border = 0;
        s.rounding = 0;
        s.padding = nk_vec2(3, 3);
        s.row_padding = 0;
        s.text_normal = s.text_hover = s.text_active = t.color(sys_color::window_text);
        s.cursor_normal = s.cursor_hover = t.color(sys_color::window_text);
        s.cursor_text_normal = s.cursor_text_hover = t.color(sys_color::window);
        s.selected_normal = s.selected_hover = t.color(sys_color::highlight);
        s.selected_text_normal = s.selected_text_hover = t.color(sys_color::highlight_text);
        s.cursor_size = 1;
    }

    void control_look::edit_frame(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        outline(c, {static_cast<int>(v.bounds.x), static_cast<int>(v.bounds.y), static_cast<int>(v.bounds.w),
                    static_cast<int>(v.bounds.h)},
                m_theme->color(sys_color::window_frame));
    }

    float control_look::combo_height(const struct nk_user_font* font) const {
        return (font != nullptr ? font->height : 13.0f) + 7; // VGA: 20 in Helv 8
    }

    float control_look::drop_row_height(const struct nk_user_font* font) const {
        return font != nullptr ? font->height : 13.0f;
    }

    void control_look::combo_box(const nkx::canvas& c, const nkx::ui::control_view& v, const struct nk_style&, const nkx::ui::resolved_theme&) const {
        // Measured at VGA (COMMDLG's List Files of Type): a black outline; the button behind a black line, 15 pixels
        // inside: white on its top and left, a staggered 2-pixel shadow on its right and bottom, OBM_COMBO centered
        const theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        const struct nk_color black = t.color(sys_color::window_frame);
        const struct nk_color white = t.color(sys_color::btn_highlight);
        const struct nk_color shadow = t.color(sys_color::btn_shadow);
        outline(c, r, black);
        const int sep = r.right() - 17;
        fill(c, {r.x + 1, r.y + 1, sep - r.x - 1, r.h - 2}, t.color(sys_color::window));
        fill(c, {sep, r.y + 1, 1, r.h - 2}, black);
        const irect b{sep + 1, r.y + 1, r.right() - 1 - (sep + 1), r.h - 2};
        fill(c, b, t.color(sys_color::btn_face));
        fill(c, {b.x, b.y, b.w - 1, 1}, white);
        fill(c, {b.x, b.y, 1, b.h - 1}, white);
        fill(c, {b.right() - 1, b.y, 1, b.h}, shadow);
        fill(c, {b.right() - 2, b.y + 1, 1, b.h - 1}, shadow);
        fill(c, {b.x, b.bottom() - 1, b.w, 1}, shadow);
        fill(c, {b.x + 1, b.bottom() - 2, b.w - 1, 1}, shadow);
        const nkx::sdlpp::texture& arrow = t.combo_mask();
        c.image(nk_rect(static_cast<float>(b.x + 4), static_cast<float>(b.y + (b.h - 9) / 2), 7, 9), arrow.image(),
                t.color(sys_color::btn_text));
        // The chosen item; focused, highlighted (not measured)
        const nkx::sdlpp::font& font = font_of(v);
        const int fh = static_cast<int>(font.height());
        const irect field{r.x + 1, r.y + 1, sep - r.x - 1, r.h - 2};
        if (v.focused) {
            fill(c, field.inset(1), t.color(sys_color::highlight));
        }
        const auto clip = c.clip(field);
        text(c, font, std::string(v.text), r.x + 3, r.y + (r.h - fh) / 2,
             t.color(v.focused ? sys_color::highlight_text : sys_color::window_text));
    }

    void control_look::drop_list(const nkx::canvas& c, const nkx::ui::drop_list_view& v, const struct nk_style&, const nkx::ui::resolved_theme&) const {
        // A black outline round white rows; the highlighted one in the highlight colors (not measured)
        const theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        fill(c, r, t.color(sys_color::window));
        outline(c, r, t.color(sys_color::window_frame));
        const nkx::sdlpp::font& font = v.font == &m_theme->system_font().native() ? m_theme->system_font()
                                                                                  : m_theme->dialog_font();
        const int rh = static_cast<int>(v.row_height);
        for (int row = 0; row < v.rows; ++row) {
            const int i = v.first + row;
            if (i >= static_cast<int>(v.items.size())) {
                break;
            }
            const irect line{r.x + 1, r.y + 1 + row * rh, r.w - 2, rh};
            const bool lit = i == v.highlighted;
            if (lit) {
                fill(c, line, t.color(sys_color::highlight));
            }
            text(c, font, v.items[static_cast<std::size_t>(i)], line.x + 2, line.y,
                 t.color(lit ? sys_color::highlight_text : sys_color::window_text));
        }
    }
}
