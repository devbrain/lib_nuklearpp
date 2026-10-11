/**
 * @file dialog.cc
 * @brief Modal windows, dialogs, message boxes
 */

#include <nuklearpp/ui/dialog.hh>

#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/window.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_frame.hh"

#include <algorithm>
#include <functional>
#include <cmath>
#include <string>
#include <vector>

namespace nkx::ui {
    namespace {
        [[nodiscard]] float button_height(const nk_context* ctx, float wanted) {
            if (wanted > 0) {
                return wanted;
            }
            const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 13.0f;
            return fh + 2 * ctx->style.button.padding.y + 8;
        }

        [[nodiscard]] float button_width(const nk_context* ctx, string_list labels,
                                         float at_least) {
            float w = at_least;
            for (const std::string_view l : labels) {
                w = std::max(w, text_width(ctx->style.font, l) + 2 * ctx->style.button.padding.x + 16);
            }
            return w;
        }
    }

    // --------------------------------------------------------------------------------------------------- modals

    modal::modal(context& ui, std::string_view name, bool& open, const modal_options& options)
        : m_ui(ui) {
        begin(name, open, options, false);
    }

    modal::modal(context& ui, std::string_view name, const modal_options& options)
        : m_ui(ui) {
        begin(name, internal::layer(ui).modal_open(identity::hash(name)), options, false);
    }

    modal::modal(dialog_tag, context& ui, std::string_view name, const modal_options& options)
        : m_ui(ui) {
        begin(name, internal::layer(ui).modal_open(identity::hash(name)), options, true);
    }

    modal::modal(dialog_tag, context& ui, std::string_view name, bool& open, const modal_options& options)
        : m_ui(ui) {
        begin(name, open, options, true);
    }

    void modal::begin(std::string_view name, bool& open, const modal_options& options, bool dialog) {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current == nullptr && "nkx_ui_modal and nkx_ui_dialog belong at the frame's top level");
        if (ctx->current != nullptr || !open) {
            return;
        }
        popup_layer& layer = internal::layer(m_ui);
        const std::uint64_t id = identity::hash(name);
        if (!dialog && layer.take_escaped(id)) {
            // Escape closes a closable modal (the layer escapes only those); a dialog takes it as its cancel
            // button (dialog_buttons)
            open = false;
            return;
        }
        const std::string window(name);
        window_state& state = modal_state_of(m_ui, name);
        const window_options wo{.title = options.title,
                                .kind = frame_kind::dialog,
                                .buttons = options.closable ? caption_buttons::close : caption_buttons::none,
                                .system_box = options.system_box,
                                .movable = options.movable,
                                .move = options.move,
                                .close_keys = options.closable,
                                .initial_focus = options.initial_focus};
        if (nk_window_find(ctx, window.c_str()) == nullptr) {
            // Opening: the click that opened it (this frame's) isn't its own; a button under the mouse stays up
            for (std::size_t b = 0; b < m_saved_buttons.size(); ++b) {
                m_saved_buttons[b] = ctx->input.mouse.buttons[b];
                ctx->input.mouse.buttons[b].clicked = 0;
            }
            m_hushed = true;
            // Where it opens: given, else centered; afterwards where it is moved. Its size: the outer one, or the
            // client's with the painter's frame around it
            const nkx::size outer = options.client_size ? outer_size(m_ui, *options.client_size, wo) : options.size;
            struct nk_rect r = nk_rect(0, 0, outer.w, outer.h);
            if (options.position) {
                r.x = options.position->x;
                r.y = options.position->y;
            } else {
                const struct nk_rect vp = m_ui.work_area(); // (centered in the work area)
                const bool known = vp.w < 1.0e5f && vp.h < 1.0e5f;
                r.x = known ? vp.x + std::max(0.0f, (vp.w - r.w) / 2) : 40;
                r.y = known ? vp.y + std::max(0.0f, (vp.h - r.h) / 2) : 40;
            }
            state.bounds = r;
            state.show = show_state::normal;
        }
        // The frame's mouse is handled where the windows stand: the modals come forward at end_frame, in their
        // stacking order (popup_layer::raise_modals), so a child dialog stays above its parent meanwhile
        const frame_begin b = begin_window_frame(m_ui, name, state, wo);
        m_begun = b.begun;
        m_pushed = b.pushed;
        m_shown = b.shown;
        if (!m_begun) {
            return;
        }
        if (state.closed) {
            open = false; // its close button, Close, Alt+F4
            m_shown = false;
        }
        layer.add_modal(id, b.bounds, ctx->current->name, dialog || options.closable);
        layer.push_modal(id);
        m_id = id;
        if (dialog && options.closable && m_shown) {
            m_closes_on_escape = &open;
        }
    }

    modal::~modal() {
        if (m_begun) {
            popup_layer& layer = internal::layer(m_ui);
            layer.pop_modal();
            if (m_closes_on_escape != nullptr && layer.take_escaped(m_id)) {
                *m_closes_on_escape = false; // Escape nothing in it answered: a closable dialog closes
            }
        }
        end_window_frame(m_ui, frame_begin{.begun = m_begun, .pushed = m_pushed, .shown = m_shown, .bounds = {}});
        if (m_hushed) {
            nk_context* ctx = m_ui.native();
            for (std::size_t b = 0; b < m_saved_buttons.size(); ++b) {
                ctx->input.mouse.buttons[b].clicked = m_saved_buttons[b].clicked;
            }
        }
    }

    void open_modal(context& ui, std::string_view name) {
        internal::layer(ui).modal_open(identity::hash(name)) = true;
    }

    void close_modal(context& ui, std::string_view name) {
        internal::layer(ui).modal_open(identity::hash(name)) = false;
    }

    bool is_modal_open(const context& ui, std::string_view name) {
        return internal::layer(ui).is_modal_open(identity::hash(name));
    }

    window_state& modal_state_of(context& ui, std::string_view name) {
        return ui.keep<window_state>("##nkx.modal." + std::string(name));
    }

    bool dialog_enter(context& ui) {
        const popup_layer& layer = internal::layer(ui);
        const std::uint64_t me = layer.current_modal();
        return me != 0 && me == layer.top_modal() && take_enter(ui);
    }

    bool dialog_escape(context& ui) {
        popup_layer& layer = internal::layer(ui);
        return layer.take_escaped(layer.current_modal());
    }

    namespace {
        /// dialog_buttons: `labels`, `disabled_at(i)` saying which are disabled
        std::optional<int> buttons_row(context& ui, string_list labels, const std::function<bool(int)>& disabled_at,
                                       const dialog_buttons_options& options);
    }

    std::optional<int> dialog_buttons(context& ui, string_list labels, const dialog_buttons_options& options) {
        return buttons_row(ui, labels, [](int) { return false; }, options);
    }

    std::optional<int> dialog_buttons(context& ui, std::span<const dialog_button> buttons,
                                      const dialog_buttons_options& options) {
        std::vector<std::string_view> labels;
        for (const dialog_button& b : buttons) {
            labels.push_back(b.label);
        }
        return buttons_row(ui, labels, [&](int i) {
            return i >= 0 && static_cast<std::size_t>(i) < buttons.size() && buttons[static_cast<std::size_t>(i)].disabled;
        }, options);
    }

    std::optional<int> dialog_buttons(context& ui, std::initializer_list<dialog_button> buttons,
                                      const dialog_buttons_options& options) {
        return dialog_buttons(ui, std::span<const dialog_button>(buttons.begin(), buttons.size()), options);
    }

    namespace {
        std::optional<int> buttons_row(context& ui, string_list labels, const std::function<bool(int)>& disabled_at,
                                       const dialog_buttons_options& options) {
            nk_context* ctx = ui.native();
            DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::dialog_buttons belongs inside nkx_ui_dialog");
            if (ctx->current == nullptr || labels.size() == 0) {
                return std::nullopt;
            }
            popup_layer& layer = internal::layer(ui);
            const float bh = button_height(ctx, options.button_height);
            const float bw = button_width(ctx, labels, std::max(80.0f, options.button_width));
            const float spacing = ctx->style.window.spacing.x;
            const float n = static_cast<float>(labels.size());
            const float total = n * bw + (n - 1) * spacing;
            const float lead = std::max(0.0f, (nkx::content_region(ui).w - total) / 2);

            // (last_button: the last one; an index past them is a misuse: no button)
            const auto resolved = [&](int i) {
                DEBUG_ENFORCE((i == no_button || i == last_button || (i >= 0 && static_cast<std::size_t>(i) < labels.size())) &&
                              "nkx::ui::dialog_buttons: an index is a button's, last_button or no_button");
                return i == last_button ? static_cast<int>(labels.size()) - 1
                                        : i >= 0 && static_cast<std::size_t>(i) < labels.size() ? i : no_button;
            };
            const int default_index = resolved(options.default_index);
            const int cancel_index = resolved(options.cancel_index);
            std::optional<int> result;
            nk_layout_space_begin(ctx, NK_STATIC, bh, static_cast<int>(labels.size()));
            int i = 0;
            for (const std::string_view label : labels) {
                nk_layout_space_push(ctx, nk_rect(lead + static_cast<float>(i) * (bw + spacing), 0, bw, bh));
                // focusable: Space or Enter presses the focused one, its mnemonic too
                // (the default one drawn as the default)
                if (button(ui, label, {.is_default = i == default_index, .disabled = disabled_at(i)})) {
                    result = i;
                }
                ++i;
            }
            nk_layout_space_end(ctx);

            // Enter and Escape answer for the default and cancel buttons, unless they are disabled (by `disabled`, or
            // an enclosing nkx_disabled scope, however deep: it nests)
            const std::uint64_t me = layer.current_modal();
            const bool off = effectively_disabled(ctx);
            if (!result && !off && default_index != no_button && !disabled_at(default_index) && me != 0 &&
                me == layer.top_modal() && take_enter(ui)) {
                result = default_index;
            }
            // (a cancel button disabled still has Escape: it does nothing, the dialog doesn't close)
            const bool escaped = cancel_index != no_button && layer.take_escaped(me);
            if (!result && escaped && !off && !disabled_at(cancel_index)) {
                result = cancel_index;
            }
            return result;
        }
    }

    // ---------------------------------------------------------------------------------------------- message boxes

    std::optional<message_answer> message_box(context& ui, std::string_view name_arg, std::string_view text,
                                      const message_box_options& options) {
        nk_context* ctx = ui.native();
        const struct nk_user_font* font = ctx->style.font;
        const message_box_painter& painter = ui.current_message_box_painter();
        const resolved_theme theme = ui.current_theme();
        const message_box_metrics m = painter.metrics(theme, font);

        struct choice {
            std::string_view label;
            message_answer value;
        };
        std::vector<choice> choices;
        switch (options.buttons) {
            case message_buttons::ok: choices = {{"OK", message_answer::ok}}; break;
            case message_buttons::ok_cancel: choices = {{"OK", message_answer::ok}, {"Cancel", message_answer::cancel}}; break;
            // (Yes, No and Retry have mnemonics, as Windows' message boxes have; OK and Cancel none)
            case message_buttons::yes_no: choices = {{"&Yes", message_answer::yes}, {"&No", message_answer::no}}; break;
            case message_buttons::yes_no_cancel:
                choices = {{"&Yes", message_answer::yes}, {"&No", message_answer::no}, {"Cancel", message_answer::cancel}};
                break;
            case message_buttons::retry_cancel: choices = {{"&Retry", message_answer::retry}, {"Cancel", message_answer::cancel}}; break;
        }
        // Escape: Cancel, else No, else a lone OK
        std::optional<message_answer> on_escape;
        for (const message_answer a : {message_answer::cancel, message_answer::no}) {
            if (!on_escape && std::ranges::any_of(choices, [&](const choice& c) { return c.value == a; })) {
                on_escape = a;
            }
        }
        if (!on_escape && choices.size() == 1) {
            on_escape = choices.front().value;
        }

        // Layout: the icon left, the text wrapped beside it, the buttons centered under both
        const float fh = font != nullptr ? font->height : 13.0f;
        const float line_h = m.line_height > 0 ? m.line_height : fh + 2;
        const std::vector<std::string_view> lines = wrap_text(font, text, m.max_text_width);
        float text_w = 0;
        for (const std::string_view l : lines) {
            text_w = std::max(text_w, text_width(font, l));
        }
        const bool has_icon = options.icon != message_icon::none;
        float bw = std::max(m.button_width, 80.0f);
        for (const choice& c : choices) {
            bw = std::max(bw, mnemonic_text_width(font, c.label) + 2 * ctx->style.button.padding.x + 16);
        }
        const float bh = button_height(ctx, m.button_height);
        const float spacing = ctx->style.window.spacing.x;
        const float n = static_cast<float>(choices.size());
        const float buttons_w = n * bw + (n - 1) * spacing;
        const float text_x = m.margin + (has_icon ? m.icon_size + m.margin : 0);
        const float text_h = static_cast<float>(lines.size()) * line_h;
        const float body_h = std::max(has_icon ? m.icon_size : 0, text_h);
        const float content_w = std::max(text_x + text_w + m.margin, buttons_w + 2 * m.margin);
        const float content_h = m.margin + body_h + m.margin + bh + m.margin;
        const struct nk_style_window& ws = ctx->style.window;
        // The frame's insets are the window painter's; the client area has the style's padding
        const struct nk_vec2 size = outer_size(ui, nk_vec2(content_w + 2 * ws.padding.x,
                                                           content_h + 2 * ws.padding.y + ws.spacing.y),
                                               {.kind = frame_kind::dialog, .buttons = caption_buttons::none});

        bool open = true;
        std::optional<message_answer> result;
        const std::string name = "##nkx.msgbox." + std::string(name_arg);
        {
            const modal box(modal::dialog_tag{}, ui, name, open,
                            {.size = size,
                             .title = options.title.empty() ? std::string_view(" ") : options.title,
                             .closable = false,
                             .movable = true});
            if (box) {
                nk_layout_space_begin(ctx, NK_STATIC, content_h, static_cast<int>(lines.size() + choices.size() + 1));
                if (has_icon) {
                    nk_layout_space_push(ctx, nk_rect(m.margin, m.margin, m.icon_size, m.icon_size));
                    struct nk_rect r{};
                    if (nk_widget(&r, ctx) != NK_WIDGET_INVALID) {
                        painter.icon(nkx::canvas(ui.ref()), r, options.icon, theme);
                    }
                }
                float y = m.margin + std::max(0.0f, (body_h - text_h) / 2);
                for (const std::string_view l : lines) {
                    nk_layout_space_push(ctx, nk_rect(text_x, y, text_w + 1, line_h));
                    nk_text(ctx, l.data(), static_cast<int>(l.size()), NK_TEXT_LEFT);
                    y += line_h;
                }
                const float lead = (content_w - buttons_w) / 2;
                const float by = m.margin + body_h + m.margin;
                for (std::size_t i = 0; i < choices.size(); ++i) {
                    nk_layout_space_push(ctx, nk_rect(lead + static_cast<float>(i) * (bw + spacing), by, bw, bh));
                    // (the first is the default one: Enter presses it, it is drawn so)
                    if (button(ui, choices[i].label, {.is_default = i == 0})) {
                        result = choices[i].value;
                    }
                }
                nk_layout_space_end(ctx);

                popup_layer& layer = internal::layer(ui);
                const std::uint64_t me = layer.current_modal();
                if (!result && me == layer.top_modal() && take_enter(ui)) {
                    result = choices.front().value;
                }
                if (!result && on_escape && layer.take_escaped(me)) {
                    result = on_escape;
                }
            }
        }
        return result;
    }

    // ------------------------------------------------------------------------------------------------- painters

    message_box_painter::~message_box_painter() = default;

    message_box_metrics message_box_painter::metrics(const resolved_theme&, font_ref font) const {
        const float fh = font != nullptr ? font->height : 13.0f;
        return {.icon_size = std::max(32.0f, fh * 2),
                .margin = std::max(8.0f, fh * 0.75f),
                .max_text_width = std::max(320.0f, fh * 24),
                .button_width = 80,
                .button_height = 0,
                .line_height = 0};
    }

    void message_box_painter::icon(const nkx::canvas& c, nkx::rect b, message_icon symbol, const resolved_theme& t) const {
        const float cx = b.x + b.w / 2;
        const float cy = b.y + b.h / 2;
        const float r = std::min(b.w, b.h) / 2;
        const struct nk_color white = nk_rgb(255, 255, 255);
        const float s = r / 6; // stroke unit
        switch (symbol) {
            case message_icon::none: break;
            case message_icon::info:
                c.fill_circle(nk_vec2(cx, cy), r, t.message_info);
                c.fill_rect(nk_rect(cx - s, cy - r * 0.55f, 2 * s, 2 * s), white);
                c.fill_rect(nk_rect(cx - s, cy - r * 0.15f, 2 * s, r * 0.75f), white);
                break;
            case message_icon::question:
                c.fill_circle(nk_vec2(cx, cy), r, t.message_info);
            {
                // The hook: half a circle over the top, then down to the stem
                const float hr = r * 0.32f;
                const struct nk_vec2 hc{cx, cy - r * 0.25f};
                constexpr int steps = 8;
                struct nk_vec2 prev{hc.x - hr, hc.y};
                for (int k = 1; k <= steps + 2; ++k) {
                    const float a = 3.14159265f * (1.0f + static_cast<float>(k) / steps); // left, over, right, down
                    const struct nk_vec2 pt{hc.x + hr * std::cos(a), hc.y + hr * std::sin(a)};
                    c.line(prev, pt, white, {.thickness = 2 * s});
                    prev = pt;
                }
                c.line(prev, nk_vec2(cx, cy + r * 0.25f), white, {.thickness = 2 * s});
            }
                c.fill_rect(nk_rect(cx - s, cy + r * 0.45f, 2 * s, 2 * s), white);
                break;
            case message_icon::warning:
                c.fill_triangle(nk_vec2(cx, b.y), nk_vec2(b.x, b.y + b.h), nk_vec2(b.x + b.w, b.y + b.h),
                                t.message_warning);
                c.fill_rect(nk_rect(cx - s, cy - r * 0.25f, 2 * s, r * 0.7f), nk_rgb(0, 0, 0));
                c.fill_rect(nk_rect(cx - s, cy + r * 0.6f, 2 * s, 2 * s), nk_rgb(0, 0, 0));
                break;
            case message_icon::error:
                c.fill_circle(nk_vec2(cx, cy), r, t.message_error);
                c.line(nk_vec2(cx - r * 0.4f, cy - r * 0.4f), nk_vec2(cx + r * 0.4f, cy + r * 0.4f), white, {.thickness = 2 * s});
                c.line(nk_vec2(cx + r * 0.4f, cy - r * 0.4f), nk_vec2(cx - r * 0.4f, cy + r * 0.4f), white, {.thickness = 2 * s});
                break;
        }
    }

    const message_box_painter& default_message_box_painter() {
        static const message_box_painter painter;
        return painter;
    }

}
