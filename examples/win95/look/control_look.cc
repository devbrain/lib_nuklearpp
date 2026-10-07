/**
 * @file control_look.cc
 * @brief Windows 95's dialog controls
 */

#include "look/control_look.hh"

#include "look/paint.hh"

#include <nuklearpp/ui/ui.hh>

#include <algorithm>
#include <string>
#include <vector>

namespace win95::look {
    using res::sys_color;

    namespace {
        constexpr int box = 13;        // a check box's and a radio button's
        constexpr int label_gap = 18;  // from the box's left to its label
        constexpr int drop_w = 16;     // a combo box's button
    }

    void control_look::button(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        irect r = irect::of(v.bounds);
        fill(c, r, t.color(sys_color::button_face));
        if (v.is_default || v.focused) {
            frame(c, r, t.color(sys_color::window_frame), t.color(sys_color::window_frame));
            r = r.inset(1);
        }
        if (v.pressed) {
            // Pressed: flat, a shadow line inside the black
            frame(c, r, t.color(sys_color::button_shadow), t.color(sys_color::button_shadow));
        } else {
            draw_edge(c, t, r, edge::button);
        }
        const nkx::sdlpp::font& font = t.font();
        const irect outer = irect::of(v.bounds);
        const int fh = static_cast<int>(font.native().height);
        const int tw = text_width(font, v.text);
        const int shift = v.pressed ? 1 : 0;
        const int x = outer.x + (outer.w - tw) / 2 + shift;
        const int y = outer.y + (outer.h - fh - 1) / 2 + shift;
        if (v.disabled) {
            text(c, font, v.text, x + 1, y + 1, t.color(sys_color::button_highlight));
            text(c, font, v.text, x, y, t.color(sys_color::gray_text));
        } else {
            text(c, font, v.text, x, y, t.color(sys_color::button_text));
        }
        if (v.focused) {
            focus_rect(c, outer.inset(4), t.color(sys_color::window_frame));
        }
    }

    void control_look::toggle_label(const nkx::canvas& c, const nkx::ui::control_view& v, int box_size) const {
        (void)box_size;
        const theme& t = *m_theme;
        const nkx::sdlpp::font& font = t.font();
        const irect r = irect::of(v.bounds);
        const int fh = static_cast<int>(font.native().height);
        const int x = r.x + label_gap;
        const int y = r.y + (r.h - fh) / 2;
        if (v.disabled) {
            text(c, font, v.text, x + 1, y + 1, t.color(sys_color::button_highlight));
            text(c, font, v.text, x, y, t.color(sys_color::gray_text));
        } else {
            text(c, font, v.text, x, y, t.color(sys_color::button_text));
        }
        if (v.focused) {
            const int tw = text_width(font, v.text);
            focus_rect(c, {x - 1, y, tw + 2, fh + 1}, t.color(sys_color::window_frame));
        }
    }

    void control_look::checkbox(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const irect r = irect::of(v.bounds);
        const irect b{r.x, r.y + (r.h - box) / 2, box, box};
        fill(c, b, t.color(v.disabled || v.pressed ? sys_color::button_face : sys_color::window));
        draw_edge(c, t, b, edge::sunken);
        if (v.checked) {
            glyph(c, t, 13, 'b', b, t.color(v.disabled ? sys_color::gray_text : sys_color::window_text));
        }
        toggle_label(c, v, box);
    }

    void control_look::radio(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        // DrawFrameControl's radio button: Marlett's circle, its fill and its four arcs, and the dot
        const theme& t = *m_theme;
        const irect r = irect::of(v.bounds);
        const irect b{r.x, r.y + (r.h - box) / 2, box, box};
        glyph(c, t, 13, 'n', b, t.color(v.disabled || v.pressed ? sys_color::button_face : sys_color::window));
        glyph(c, t, 13, 'j', b, t.color(sys_color::button_shadow));
        glyph(c, t, 13, 'k', b, t.color(sys_color::button_highlight));
        glyph(c, t, 13, 'l', b, t.color(sys_color::dark_shadow_3d));
        glyph(c, t, 13, 'm', b, t.color(sys_color::light_3d));
        if (v.checked) {
            glyph(c, t, 13, 'i', b, t.color(v.disabled ? sys_color::gray_text : sys_color::window_text));
        }
        toggle_label(c, v, box);
    }

    void control_look::label(const nkx::canvas& c, const nkx::ui::control_view& v,
                             const nkx::ui::label_options& options, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const nkx::sdlpp::font& font = t.font();
        const irect r = irect::of(v.bounds);
        const int fh = static_cast<int>(font.native().height);
        // Static text: word-wrapped (DT_WORDBREAK) unless asked not to, each line aligned in the control
        const std::vector<std::string_view> lines = options.wrap ? nkx::ui::wrap_text(&font.native(), v.text,
                                                                                        static_cast<float>(r.w))
                                                                 : std::vector<std::string_view>{v.text};
        int y = r.y;
        for (const std::string_view line : lines) {
            const int w = text_width(font, line);
            const int x = (options.align & NK_TEXT_ALIGN_RIGHT) != 0      ? r.right() - w
                          : (options.align & NK_TEXT_ALIGN_CENTERED) != 0 ? r.x + (r.w - w) / 2
                                                                         : r.x;
            if (v.disabled) {
                text(c, font, line, x + 1, y + 1, t.color(sys_color::button_highlight));
                text(c, font, line, x, y, t.color(sys_color::gray_text));
            } else {
                text(c, font, line, x, y, t.color(sys_color::window_text));
            }
            y += fh;
        }
    }

    void control_look::edit_style(struct nk_style_edit& s) const {
        const theme& t = *m_theme;
        // White inside the sunken edge (edit_frame's), the text 2 pixels in from it
        s.normal = s.hover = s.active = nk_style_item_color(t.color(sys_color::window));
        s.border_color = t.color(sys_color::window_frame);
        s.border = 0;
        s.rounding = 0;
        s.padding = nk_vec2(4, 3);
        s.row_padding = 0;
        s.text_normal = s.text_hover = s.text_active = t.color(sys_color::window_text);
        s.cursor_normal = s.cursor_hover = t.color(sys_color::window_text);
        s.cursor_text_normal = s.cursor_text_hover = t.color(sys_color::window);
        s.selected_normal = s.selected_hover = t.color(sys_color::highlight);
        s.selected_text_normal = s.selected_text_hover = t.color(sys_color::highlight_text);
        s.cursor_size = 1;
    }

    void control_look::edit_frame(const nkx::canvas& c, const nkx::ui::control_view& v, const nkx::ui::resolved_theme&) const {
        draw_edge(c, *m_theme, irect::of(v.bounds), edge::sunken);
    }

    float control_look::combo_height(const struct nk_user_font* font) const {
        return (font != nullptr ? font->height : 13.0f) + 8;
    }

    float control_look::drop_row_height(const struct nk_user_font* font) const {
        return font != nullptr ? font->height : 13.0f;
    }

    void control_look::drop_button(const nkx::canvas& c, struct nk_rect box_rect, bool pressed) const {
        const theme& t = *m_theme;
        const irect r = irect::of(box_rect);
        const irect b{r.right() - 2 - drop_w, r.y + 2, drop_w, r.h - 4};
        fill(c, b, t.color(sys_color::button_face));
        if (pressed) {
            frame(c, b, t.color(sys_color::button_shadow), t.color(sys_color::button_shadow));
        } else {
            draw_edge(c, t, b, edge::button);
        }
        const int shift = pressed ? 1 : 0;
        glyph(c, t, std::min(b.w, b.h) - 4, '6', {b.x + 2 + shift, b.y + 2 + shift, b.w - 4, b.h - 4},
              t.color(sys_color::button_text));
    }

    void control_look::combo_box(const nkx::canvas& c, const nkx::ui::control_view& v, const struct nk_style&, const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const irect r = irect::of(v.bounds);
        fill(c, r, t.color(sys_color::window));
        draw_edge(c, t, r, edge::sunken);
        drop_button(c, v.bounds, v.pressed);
        // The chosen item; focused, highlighted
        const nkx::sdlpp::font& font = t.font();
        const int fh = static_cast<int>(font.native().height);
        const irect field{r.x + 3, r.y + 3, r.w - 6 - drop_w - 1, r.h - 6};
        if (v.focused) {
            fill(c, field, t.color(sys_color::highlight));
            focus_rect(c, field, inverse_of(t.color(sys_color::highlight)));
        }
        const auto clip = c.clip(field);
        text(c, font, std::string(v.text), field.x + 1, r.y + (r.h - fh) / 2,
             t.color(v.focused ? sys_color::highlight_text : sys_color::window_text));
    }

    struct nk_rect control_look::edit_combo_field(struct nk_rect box) const {
        // The button (16) and the edge after it take 18; the field's own sunken edge ends under the box's
        return nk_rect(box.x, box.y, box.w - 16, box.h);
    }

    void control_look::edit_combo(const nkx::canvas& c, const nkx::ui::control_view& v, const struct nk_style&, const nkx::ui::resolved_theme&) const {
        draw_edge(c, *m_theme, irect::of(v.bounds), edge::sunken);
        drop_button(c, v.bounds, v.pressed);
    }

    void control_look::drop_list(const nkx::canvas& c, const nkx::ui::drop_list_view& v, const struct nk_style&, const nkx::ui::resolved_theme&) const {
        // A black line round white rows; the highlighted one in the highlight colors
        const theme& t = *m_theme;
        const irect r = irect::of(v.bounds);
        fill(c, r, t.color(sys_color::window));
        frame(c, r, t.color(sys_color::window_frame), t.color(sys_color::window_frame));
        const nkx::sdlpp::font& font = t.font();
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
