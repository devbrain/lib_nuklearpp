/**
 * @file theme.cc
 * @brief The toolkit theme's derivation from nk_style
 */

#include <nuklearpp/ui/theme.hh>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace nkx::ui {
    namespace {
        /// A style item's color, or `fallback` for an image or nine-slice
        [[nodiscard]] struct nk_color item_color(const struct nk_style_item& item, struct nk_color fallback) {
            return item.type == NK_STYLE_ITEM_COLOR && item.data.color.a != 0 ? item.data.color : fallback;
        }

        /// The colors are hard to tell apart (Nuklear's default style puts its hover and selection colors within a
        /// few levels of the backgrounds they sit on)
        [[nodiscard]] bool faint(struct nk_color a, struct nk_color b) {
            const auto d = [](unsigned char x, unsigned char y) { return std::abs(static_cast<int>(x) - y); };
            return std::max({d(a.r, b.r), d(a.g, b.g), d(a.b, b.b)}) < 24;
        }

        /// `back` moved `amount` of the way toward `toward`: a highlight in the theme's own palette
        [[nodiscard]] struct nk_color blend(struct nk_color back, struct nk_color toward, float amount) {
            const auto mix = [&](unsigned char x, unsigned char y) {
                return static_cast<nk_byte>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - x) * amount));
            };
            return nk_rgba(mix(back.r, toward.r), mix(back.g, toward.g), mix(back.b, toward.b), 255);
        }

        template<typename T>
        void take(std::optional<T>& slot, const std::optional<T>& over) {
            if (over) {
                slot = over;
            }
        }
    }

    theme theme::merged(const theme& over) const {
        theme t = *this;
        take(t.menu_background, over.menu_background);
        take(t.menu_text, over.menu_text);
        take(t.menu_highlight, over.menu_highlight);
        take(t.menu_highlight_text, over.menu_highlight_text);
        take(t.disabled_text, over.disabled_text);
        take(t.separator, over.separator);
        take(t.popup_border, over.popup_border);
        take(t.tab_active, over.tab_active);
        take(t.tab_inactive, over.tab_inactive);
        take(t.tab_text, over.tab_text);
        take(t.selection, over.selection);
        take(t.selection_text, over.selection_text);
        take(t.list_text, over.list_text);
        take(t.header_background, over.header_background);
        take(t.header_text, over.header_text);
        take(t.divider, over.divider);
        take(t.focus_ring, over.focus_ring);
        take(t.scrollbar_track, over.scrollbar_track);
        take(t.scrollbar_thumb, over.scrollbar_thumb);
        take(t.scrollbar_arrow, over.scrollbar_arrow);
        take(t.caption_active, over.caption_active);
        take(t.caption_inactive, over.caption_inactive);
        take(t.caption_text_active, over.caption_text_active);
        take(t.caption_text_inactive, over.caption_text_inactive);
        take(t.frame, over.frame);
        take(t.message_info, over.message_info);
        take(t.message_warning, over.message_warning);
        take(t.message_error, over.message_error);
        take(t.menu_item_height, over.menu_item_height);
        take(t.menu_item_padding, over.menu_item_padding);
        take(t.separator_height, over.separator_height);
        take(t.popup_border_width, over.popup_border_width);
        return t;
    }

    resolved_theme resolve(const theme& o, context_ref ctx) {
        return resolve_style(o, ctx->style);
    }

    resolved_theme resolve_style(const theme& o, const struct nk_style& s) {
        const struct nk_style_button& item = s.contextual_button;
        const float font_height = s.font != nullptr ? s.font->height : 0.0f;

        resolved_theme r{};
        r.menu_background = o.menu_background.value_or(item_color(item.normal, s.window.background));
        r.menu_text = o.menu_text.value_or(item.text_normal);
        r.menu_highlight = o.menu_highlight.value_or(item_color(item.hover, r.menu_text));
        if (!o.menu_highlight && faint(r.menu_highlight, r.menu_background)) {
            r.menu_highlight = blend(r.menu_background, r.menu_text, 0.35f); // (visible on the menu)
        }
        r.menu_highlight_text = o.menu_highlight_text.value_or(item.text_hover);
        r.disabled_text = o.disabled_text.value_or(nk_rgb_factor(r.menu_text, item.disabled_factor));
        r.separator = o.separator.value_or(s.window.border_color);
        r.popup_border = o.popup_border.value_or(s.window.menu_border_color);
        const struct nk_color window_bg = item_color(s.window.fixed_background, s.window.background);
        r.tab_active = o.tab_active.value_or(window_bg);
        r.tab_inactive = o.tab_inactive.value_or(item_color(s.tab.background, item_color(s.button.normal, window_bg)));
        r.tab_text = o.tab_text.value_or(s.tab.text);
        r.selection = o.selection.value_or(item_color(s.selectable.normal_active, r.menu_highlight));
        if (!o.selection && faint(r.selection, window_bg)) {
            r.selection = blend(window_bg, s.text.color, 0.35f); // (visible on the window)
        }
        r.selection_text = o.selection_text.value_or(s.selectable.text_normal_active);
        r.list_text = o.list_text.value_or(s.text.color);
        r.header_background = o.header_background.value_or(item_color(s.button.normal, window_bg));
        r.header_text = o.header_text.value_or(s.button.text_normal);
        r.divider = o.divider.value_or(s.window.border_color);
        r.focus_ring = o.focus_ring.value_or(s.text.color);
        r.scrollbar_track = o.scrollbar_track.value_or(r.divider);
        r.scrollbar_thumb = o.scrollbar_thumb.value_or(r.header_background);
        r.scrollbar_arrow = o.scrollbar_arrow.value_or(r.header_text);
        r.caption_inactive = o.caption_inactive.value_or(item_color(s.window.header.normal, window_bg));
        r.caption_active = o.caption_active.value_or(item_color(s.window.header.active, r.caption_inactive));
        r.caption_text_active = o.caption_text_active.value_or(s.window.header.label_active);
        r.caption_text_inactive = o.caption_text_inactive.value_or(s.window.header.label_normal);
        if (!o.caption_active && faint(r.caption_active, r.caption_inactive)) {
            r.caption_active = blend(r.caption_inactive, r.caption_text_active, 0.25f); // (the active one stands out)
        }
        r.frame = o.frame.value_or(s.window.border_color);
        r.message_info = o.message_info.value_or(nk_rgb(40, 110, 220));
        r.message_warning = o.message_warning.value_or(nk_rgb(230, 160, 20));
        r.message_error = o.message_error.value_or(nk_rgb(210, 40, 40));
        r.menu_item_height = o.menu_item_height.value_or(font_height + item.padding.y * 2.0f);
        r.menu_item_padding = o.menu_item_padding.value_or(item.padding.x);
        r.separator_height = o.separator_height.value_or(std::max(3.0f, font_height / 2.0f));
        r.popup_border_width = o.popup_border_width.value_or(s.window.menu_border);
        return r;
    }
}
