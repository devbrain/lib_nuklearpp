/**
 * @file menu.cc
 * @brief The toolkit's menus: titles, items, scopes, the default painter, text with mnemonic marks
 */

#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/popup.hh>

#include "internals.hh"
#include "keyboard_state.hh"
#include "mnemonic.hh"
#include "common.hh"
#include "identity.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <climits>
#include <string>

namespace nkx::ui {
    namespace {
        [[nodiscard]] menu_metrics metrics_of(const context& ui) {
            return ui.current_menu_painter().metrics(ui.current_theme(), ui->style.font);
        }

        /// Declared in a Nuklear popup (a core combo's list, nk_popup_begin's): its window has a parent
        [[nodiscard]] bool in_nuklear_popup(const nk_context* ctx) noexcept {
            return ctx->current != nullptr && ctx->current->parent != nullptr;
        }

        [[nodiscard]] std::uint64_t label_id(std::string_view text) {
            return identity::hash(text.substr(0, text.find('\t')));
        }
    }

    float menu_bar_height(const context& ui) {
        const menu_metrics m = metrics_of(ui);
        return (m.bar_height > 0 ? m.bar_height : m.item_height) + m.bar_line;
    }

    // ---------------------------------------------------------------------------------------------------- text

    float mnemonic_text_width(const struct nk_user_font* font, std::string_view text) {
        return text_width(font, parse_mnemonic(text).plain);
    }

    void draw_mnemonic_text(const nkx::canvas& c, const struct nk_user_font* font, std::string_view text,
                            nkx::point at, struct nk_color color) {
        if (font == nullptr) {
            return;
        }
        const parsed_mnemonic marks = parse_mnemonic(text);
        if (marks.plain.empty()) {
            return;
        }
        const float w = text_width(font, marks.plain);
        c.text({.font = font}, nk_rect(at.x, at.y, w + 1, font->height), color, marks.plain);
        if (const mnemonic_span span = span_of(font, marks); span.any) {
            // The marked letter underlined on the text's last row
            c.fill_rect(nk_rect(at.x + span.before, at.y + font->height - 1, span.width, 1), color);
        }
    }

    // ------------------------------------------------------------------------------------------------ painters

    menu_painter::~menu_painter() = default;

    float menu_painter::title_width(const menu_metrics& m, std::string_view text) const {
        return mnemonic_text_width(m.font, text) + 2 * m.title_padding;
    }

    void menu_painter::bar(const nkx::canvas&, struct nk_rect, const menu_metrics&, const resolved_theme&) const {}

    menu_metrics menu_painter::popup_metrics(const menu_metrics& m, const popup_style& style) const {
        // What the style doesn't set stays the look's
        menu_metrics r = m;
        if (style.band > 0) {
            r.band = style.band;
        }
        if (style.icon_size > 0) {
            r.icon_size = style.icon_size;
            r.label_left = m.label_left + style.icon_size + 4; // the icon after the check mark's column
        }
        r.item_height = style.item_height > 0 ? style.item_height : std::max(m.item_height, style.icon_size + 4);
        return r;
    }

    menu_metrics menu_painter::metrics(const resolved_theme& t, const struct nk_user_font* font) const {
        const float fh = font != nullptr ? font->height : 13.0f;
        const float pad = t.menu_item_padding;
        return {.font = font,
                .border = t.popup_border_width,
                .item_height = t.menu_item_height,
                .separator_height = t.separator_height,
                .label_left = pad + fh,     // the check mark's column
                .shortcut_gap = fh * 1.5f,
                .right_margin = pad + fh,   // the submenu arrow's column
                .title_padding = std::max(pad, fh / 2),
                .submenu_overlap = t.popup_border_width};
    }

    void menu_painter::popup(const nkx::canvas& c, const menu_popup_view& v, const menu_metrics& m,
                             const resolved_theme& t) const {
        c.fill_rect(v.bounds, t.menu_background);
        if (m.border > 0) {
            c.stroke_rect(v.bounds, t.popup_border, {.thickness = m.border});
        }
        const float fh = m.font != nullptr ? m.font->height : 0;
        for (const menu_item_view& it : v.items) {
            const struct nk_rect r = it.bounds;
            if (it.kind == menu_item_kind::separator) {
                c.fill_rect(nk_rect(r.x + m.border, r.y + std::floor(r.h / 2), r.w - 2 * m.border, 1),
                            t.separator);
                continue;
            }
            if (it.highlighted) {
                c.fill_rect(r, t.menu_highlight);
            }
            if (it.icon != nullptr && m.icon_size > 0) {
                c.image(nk_rect(v.label_x - m.icon_size - 4, r.y + std::floor((r.h - m.icon_size) / 2),
                                m.icon_size, m.icon_size),
                        *it.icon);
            }
            const struct nk_color ink = it.grayed        ? t.disabled_text
                                        : it.highlighted ? t.menu_highlight_text
                                                         : t.menu_text;
            const float ty = r.y + std::floor((r.h - fh) / 2);
            draw_mnemonic_text(c, m.font, it.label, nk_vec2(v.label_x, ty), ink);
            if (!it.shortcut.empty()) {
                draw_mnemonic_text(c, m.font, it.shortcut, nk_vec2(v.shortcut_x, ty), ink);
            }
            // The mark's column: left of the label; the submenu arrow's: at the right
            const float s = std::max(4.0f, std::floor(fh * 0.4f));
            const float cx = v.label_x - m.label_left / 2 - s / 2;
            const float cy = r.y + r.h / 2;
            if (it.checked && it.radio) {
                c.fill_circle(nk_vec2(cx + s / 2, cy), s / 2, ink);
            } else if (it.checked) {
                c.line(nk_vec2(cx, cy), nk_vec2(cx + s / 3, cy + s / 2), ink, {.thickness = 1.5f});
                c.line(nk_vec2(cx + s / 3, cy + s / 2), nk_vec2(cx + s, cy - s / 2), ink, {.thickness = 1.5f});
            }
            if (it.kind == menu_item_kind::submenu) {
                const float ax = r.x + r.w - m.right_margin / 2 - s / 4;
                c.fill_triangle(nk_vec2(ax, cy - s / 2), nk_vec2(ax, cy + s / 2), nk_vec2(ax + s / 2, cy), ink);
            }
        }
    }

    void menu_painter::bar_title(const nkx::canvas& c, const menu_title_view& v, const menu_metrics& m,
                                 const resolved_theme& t) const {
        if (v.open) {
            c.fill_rect(v.bounds, t.menu_highlight);
        }
        const float fh = m.font != nullptr ? m.font->height : 0;
        draw_mnemonic_text(c, m.font, v.text,
                           nk_vec2(v.bounds.x + m.title_padding, v.bounds.y + std::floor((v.bounds.h - fh) / 2)),
                           v.open ? t.menu_highlight_text : t.menu_text);
    }

    const menu_painter& default_menu_painter() {
        static const menu_painter painter;
        return painter;
    }


    // -------------------------------------------------------------------------------------------------- layout

    popup_geometry lay_out_popup(std::span<const popup_item_desc> items, const menu_metrics& m, nkx::point at) {
        float widest_label = 0, widest_shortcut = 0;
        float inner_h = 0;
        for (const popup_item_desc& it : items) {
            inner_h += it.kind == menu_item_kind::separator ? m.separator_height : m.item_height;
            if (it.kind == menu_item_kind::separator) {
                continue;
            }
            widest_label = std::max(widest_label, mnemonic_text_width(m.font, it.label));
            if (!it.shortcut.empty()) {
                widest_shortcut = std::max(widest_shortcut, mnemonic_text_width(m.font, it.shortcut));
            }
        }
        const float inner_w = m.label_left + widest_label +
                              (widest_shortcut > 0 ? m.shortcut_gap + widest_shortcut : 0) + m.right_margin;
        popup_geometry g;
        g.bounds = nk_rect(at.x, at.y, m.band + inner_w + 2 * m.border, inner_h + 2 * m.border);
        g.label_x = at.x + m.border + m.band + m.label_left;
        g.shortcut_x = g.label_x + widest_label + m.shortcut_gap;
        float y = at.y + m.border;
        for (const popup_item_desc& it : items) {
            const float ih = it.kind == menu_item_kind::separator ? m.separator_height : m.item_height;
            g.items.push_back(nk_rect(at.x + m.border + m.band, y, inner_w, ih));
            y += ih;
        }
        return g;
    }

    bool any_menu_open(const context& ui) {
        return internal::layer(ui).menu_active();
    }

    // --------------------------------------------------------------------------------------------------- items

    mnemonic_text parse_mnemonics(std::string_view text) {
        parsed_mnemonic p = parse_mnemonic(text);
        return {.plain = std::move(p.plain), .mark = p.mark};
    }

    std::string escape_mnemonics(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (const char c : text) {
            out.push_back(c);
            if (c == '&') {
                out.push_back('&');
            }
        }
        return out;
    }

    namespace {
        /// An item's identity in its menu: its label's, or the one given (never equal to a label's)
        [[nodiscard]] std::uint64_t item_id(std::string_view label, id identity) noexcept {
            return identity.empty() ? label_id(label) : identity::mix(identity::hash("##id"), identity.value);
        }
    }

    bool menu_item(context& ui, std::string_view text, const menu_item_options& options) {
        return internal::layer(ui).add_item(item_id(text, options.identity), text, menu_item_kind::command, options);
    }

    bool menu_check(context& ui, std::string_view text, bool& value, const menu_item_options& options_in) {
        menu_item_options options = options_in;
        options.checked = value;
        options.radio = false;
        const bool chosen = menu_item(ui, text, options);
        if (chosen) {
            value = !value;
        }
        return chosen;
    }

    bool menu_radio(context& ui, std::string_view text, int& selected, int value, const menu_item_options& options_in) {
        menu_item_options options = options_in;
        options.checked = selected == value;
        options.radio = true;
        const bool chosen = menu_item(ui, text, options);
        if (chosen) {
            selected = value;
        }
        return chosen;
    }

    void menu_separator(context& ui) {
        (void)internal::layer(ui).add_item(0, {}, menu_item_kind::separator, {});
    }

    // -------------------------------------------------------------------------------------------------- titles

    bool is_menu_open(const context& ui, std::string_view title, std::string_view group) {
        return internal::layer(ui).is_open(popup_layer::title_id(group, title));
    }

    bool is_menu_lit(const context& ui, std::string_view title, std::string_view group) {
        return internal::layer(ui).is_lit(popup_layer::title_id(group, title));
    }

    void open_menu(context& ui, std::string_view title, std::string_view group) {
        internal::layer(ui).open_clicked(popup_layer::title_id(group, title), group.empty() ? 0 : identity::hash(group));
    }

    bool menu_double_clicked(const context& ui, std::string_view title, std::string_view group) {
        return internal::layer(ui).double_clicked(popup_layer::title_id(group, title));
    }

    // -------------------------------------------------------------------------------------------------- scopes

    menubar::menubar(context& ui, const menubar_options& options)
        : m_ui(ui) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_menubar must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        // Default: the frame's row, declared in the window's own body (not a child's, nor a group's: §30.1)
        const building_scopes& b = internal::building(ui);
        const bool frame_row = !options.bounds && b.frame_menu_bar && b.child_window == 0 &&
                               ctx->current->layout != nullptr && ctx->current->layout->type == NK_PANEL_WINDOW;
        m_placed = options.bounds.has_value() || frame_row;
        const menu_painter& painter = ui.current_menu_painter();
        const menu_metrics m = metrics_of(ui);
        const float title_h = m.bar_height > 0 ? m.bar_height : m.item_height;
        struct nk_rect bar{};
        if (m_placed) {
            bar = options.bounds ? *options.bounds : *b.frame_menu_bar;
            if (frame_row) {
                // (above the body's clip: Nuklear's header holds the row)
                struct nk_command_buffer* out = &ctx->current->buffer;
                m_outer_clip = out->clip;
                nk_push_scissor(out, nkx::rect(bar).intersection(nkx::rect(ctx->current->bounds)));
            }
        } else {
            nk_menubar_begin(ctx);
            nk_layout_space_begin(ctx, NK_STATIC, title_h + m.bar_line, INT_MAX);
            bar = nk_layout_space_bounds(ctx);
        }
        painter.bar(nkx::canvas(ui.ref()), bar, m, ui.current_theme());
        // Default: the frame row's group; else the window's name (a framed window's whole, a core window's as Nuklear
        // keeps it); in a child, or beside the frame's row, a group of its own, unnamed (§31.4)
        const std::string_view window_name = !b.frame_name.empty() ? std::string_view(b.frame_name)
                                                                   : std::string_view(building_window(ctx)->name_string);
        std::uint64_t group = 0;
        if (!options.group.empty()) {
            group = identity::hash(options.group);
        } else if (frame_row) {
            group = identity::hash(b.frame_menu_group);
        } else if (b.child_window != 0) {
            group = identity::mix(identity::hash(window_name), b.child_window);
        } else if (b.frame_menu_bar) {
            group = identity::mix(identity::hash(window_name), identity::hash("##nkx.menubar")); // (the row has the name)
        } else {
            group = identity::hash(window_name);
        }
        // Titles from the inset (or the application's indent); placed: in screen coordinates, else the layout's
        const float first = std::max(m.bar_inset, options.indent);
        internal::layer(ui).begin_bar({.group = group,
                              .x = m_placed ? bar.x + first : first,
                              .y = m_placed ? bar.y : 0,
                              .height = title_h,
                              .line = m.bar_line - m.bar_overlap,
                              .bottom = bar.y + title_h + m.bar_line - m.bar_overlap,
                              .placed = m_placed});
    }

    menubar::~menubar() {
        nk_context* ctx = m_ui.native();
        if (ctx->current == nullptr) {
            return;
        }
        internal::layer(m_ui).end_bar();
        if (m_outer_clip) {
            nk_push_scissor(&ctx->current->buffer, *m_outer_clip);
        }
        if (!m_placed) {
            nk_layout_space_end(ctx);
            nk_menubar_end(ctx);
        }
    }

    menu::menu(in_bar_tag, context& ui, std::string_view title)
        : m_ui(ui) {
        popup_layer& layer = internal::layer(ui);
        auto& bar = layer.bar();
        DEBUG_ENFORCE(bar.has_value() && "nkx_ui_menu must be used inside nkx_ui_menubar");
        if (!bar) {
            return;
        }
        nk_context* ctx = ui.native();
        const menu_metrics m = metrics_of(ui);
        const float w = ui.current_menu_painter().title_width(m, title);
        struct nk_rect bounds{};
        enum nk_widget_layout_states state = NK_WIDGET_VALID;
        if (bar->placed) {
            bounds = nk_rect(bar->x, bar->y, w, bar->height);
        } else {
            nk_layout_space_push(ctx, nk_rect(bar->x, 0, w, bar->height));
            state = nk_widget(&bounds, ctx);
        }
        // The press area: the part that shows (a title past the window's edge takes no press)
        struct nk_rect hot = bounds;
        if (!bar->placed && ctx->current != nullptr && ctx->current->layout != nullptr) {
            const struct nk_rect clip = ctx->current->layout->clip;
            const float x0 = std::max(hot.x, clip.x), y0 = std::max(hot.y, clip.y);
            const float x1 = std::min(hot.x + hot.w, clip.x + clip.w), y1 = std::min(hot.y + hot.h, clip.y + clip.h);
            hot = nk_rect(x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0));
        }
        bar->x += w;
        // Its menu drops below the bar (and its line)
        const float bottom = bar->placed ? bar->bottom : bounds.y + bar->height + bar->line;
        const std::uint64_t id = identity::mix(bar->group, identity::hash(title));
        layer.add_title(id, bar->group, hot, nk_vec2(bounds.x, bottom), bounds.y, true, title, root_window(ctx),
                        false, in_nuklear_popup(ctx), logical_window(ui));
        if (state != NK_WIDGET_INVALID) {
            ui.current_menu_painter().bar_title(nkx::canvas(ui.ref()),
                                                {.bounds = bounds,
                                                 .text = title,
                                                 .open = layer.is_lit(id),
                                                 .hovered = inside(hot, ctx->input.mouse.pos) &&
                                                            window_at(ctx, ctx->input.mouse.pos) ==
                                                                building_window(ctx)},
                                                m, ui.current_theme());
        }
        m_open = layer.push_menu(id, 0);
    }

    menu::menu(at_tag, context& ui, std::string_view title, nkx::rect hot_arg, const title_options& options)
        : m_ui(ui) {
        const struct nk_rect hot = hot_arg;
        popup_layer& layer = internal::layer(ui);
        const std::uint64_t id = popup_layer::title_id(options.group, title);
        const std::uint64_t group = options.group.empty() ? 0 : identity::hash(options.group);
        layer.add_title(id, group, hot, options.below.value_or(nk_vec2(hot.x, hot.y + hot.h)),
                        options.above_y.value_or(hot.y), options.opens_on_press, title, root_window(ui.native()),
                        options.system_box, in_nuklear_popup(ui.native()), logical_window(ui));
        m_open = layer.push_menu(id, 0, options.popup);
    }

    menu::menu(submenu_tag, context& ui, std::string_view label, const submenu_options& options)
        : m_ui(ui) {
        popup_layer& layer = internal::layer(ui);
        const auto parent = layer.current();
        if (!parent) {
            return; // the parent menu is closed: nothing to build
        }
        const std::uint64_t item = item_id(label, options.identity);
        const std::uint64_t path = identity::mix(parent->path, item);
        (void)layer.add_item(item, label, menu_item_kind::submenu, {.disabled = options.disabled, .icon = options.icon},
                             path);
        m_open = !options.disabled && layer.push_menu(path, parent->level + 1, options.popup);
    }

    namespace {
        /// A context menu's identity: the window's, within the identity scopes (§24.1): two windows' menus of one
        /// name are two menus
        [[nodiscard]] std::uint64_t context_menu_id(const context& ui, id name) {
            return identity::mix(identity::mix(identity::hash("##nkx.context"), logical_window(ui)),
                                 ui.scoped(name.value));
        }
    }

    void open_context_menu(context& ui, id name, nkx::point at) {
        DEBUG_ENFORCE(ui.native()->current != nullptr &&
                      "nkx::ui::open_context_menu must be used inside the window that builds the menu");
        internal::layer(ui).open_context(context_menu_id(ui, name), at);
    }

    menu::menu(context_tag, context& ui, id name, nkx::rect trigger_arg)
        : m_ui(ui) {
        const struct nk_rect trigger = trigger_arg;
        popup_layer& layer = internal::layer(ui);
        const std::uint64_t id = context_menu_id(ui, name);
        // Clipped to the part of the panel that shows (a trigger scrolled out of a group takes no click)
        const nk_context* ctx = ui.native();
        struct nk_rect r = trigger;
        if (ctx->current != nullptr && ctx->current->layout != nullptr) {
            const struct nk_rect clip = ctx->current->layout->clip;
            const float x0 = std::max(r.x, clip.x), y0 = std::max(r.y, clip.y);
            const float x1 = std::min(r.x + r.w, clip.x + clip.w), y1 = std::min(r.y + r.h, clip.y + clip.h);
            r = nk_rect(x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0));
        }
        // Shift+F10: the focused control in the trigger opens it, under that control (§30.7, §25.10)
        if (r.w > 0 && r.h > 0 && has_keyboard(ui)) {
            if (const auto fb = internal::keyboard_of(ui).focused_bounds(logical_window(ui));
                fb && inside(r, nk_vec2(fb->x + fb->w / 2, fb->y + fb->h / 2)) &&
                take_own_key(ui, {key::f10, {.shift = true}})) {
                layer.open_context(id, nkx::point(fb->x + 4, fb->y + fb->h));
            }
        }
        layer.add_trigger(id, r, root_window(ctx), in_nuklear_popup(ctx), logical_window(ui));
        m_open = layer.push_menu(id, 0);
    }

    menu::~menu() {
        if (m_open) {
            internal::layer(m_ui).pop_menu();
        }
    }

    // ------------------------------------------------------------------------------------- application popups

    void open_popup(context& ui, std::string_view name, nkx::rect anchor_arg) {
        const struct nk_rect anchor = anchor_arg;
        internal::layer(ui).open_popup(identity::hash(name), anchor);
    }

    void close_popup(context& ui, std::string_view name) {
        internal::layer(ui).close_popup(identity::hash(name));
    }

    bool is_popup_open(const context& ui, std::string_view name) {
        return internal::layer(ui).popup_open(identity::hash(name));
    }

    popup::popup(context& ui, std::string_view name, nkx::size size_arg)
        : m_ui(ui) {
        const struct nk_vec2 size = size_arg;
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current == nullptr && "nkx_ui_popup belongs at the frame's top level, after the windows");
        popup_layer& layer = internal::layer(ui);
        const std::uint64_t id = identity::hash(name);
        if (ctx->current != nullptr || !layer.popup_open(id)) {
            return;
        }
        const struct nk_rect r = layer.place_popup(id, size, ui.viewport());
        const std::string window = "##nkx.popup." + std::string(name);
        nk_window_set_bounds(ctx, window.c_str(), r);
        nk_window_set_focus(ctx, window.c_str());
        m_begun = true;
        m_shown = nk_begin(ctx, window.c_str(), r, NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BORDER) != 0;
        if (ctx->current != nullptr) {
            layer.add_popup_window(id, ctx->current->name);
        }
    }

    popup::~popup() {
        if (m_begun) {
            nk_end(m_ui.native());
        }
    }
}
