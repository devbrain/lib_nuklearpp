/**
 * @file controls.cc
 * @brief The toolkit's focusable controls: push button, check box, radio button, label, text field, combo box and
 * editable combo box, and the default control painter
 */

#include <nuklearpp/ui/keyboard.hh>

#include <nuklearpp/button.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "mnemonic.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>

namespace nkx::ui {
    namespace {
        /// Where a label's marked letter is: parsed once, measured in `font`
        struct mark {
            float before{0};
            float width{0};
            bool any{false};
            std::size_t at{0}; ///< the marked letter's byte in the text without marks
        };

        [[nodiscard]] mark mark_in(const struct nk_user_font* font, const parsed_mnemonic& m) {
            const mnemonic_span span = span_of(font, m);
            return {span.before, span.width, span.any, span.any ? m.mark : 0};
        }

        void underline(const nkx::canvas& c, const mark& m, float text_x, float text_y, float font_h, struct nk_color color) {
            if (m.any) {
                c.fill_rect(nk_rect(text_x + m.before, text_y + font_h - 1, m.width, 1), color);
            }
        }

        /// The bytes of `text` Nuklear puts on a wrapped line `space` wide (nk_text_clamp, breaking after a space;
        /// a word longer than the line is cut where it overflows)
        [[nodiscard]] std::size_t line_bytes(const struct nk_user_font* font, std::string_view text, float space) {
            std::size_t len = 0, sep_len = 0;
            float width = 0;
            while (len < text.size() && width < space) {
                const bool sep = text[len] == ' ';
                len += utf8_length(text[len]);
                len = std::min(len, text.size());
                if (sep) {
                    sep_len = len;
                }
                width = text_width(font, text.substr(0, len));
            }
            return len >= text.size() || sep_len == 0 ? len : sep_len;
        }

        /// The underline of a wrapped label's marked letter, on the line Nuklear draws it on
        /// (nk_widget_text_wrap: lines `font height + 2·pad.y` apart, from `y + 2·pad.y`; none past the cell)
        void underline_wrapped(const nkx::canvas& c, const struct nk_user_font* font, std::string_view plain,
                               const mark& m, struct nk_rect b, struct nk_vec2 pad, struct nk_color color) {
            if (!m.any || font == nullptr) {
                return;
            }
            const float space = std::max(b.w, 2 * pad.x) - 2 * pad.x;
            const float bottom = b.y + std::max(b.h, 2 * pad.y) - 2 * pad.y;
            const float line_h = 2 * pad.y + font->height;
            float line_y = b.y + pad.y;
            std::size_t done = 0;
            while (done < plain.size()) {
                const std::size_t n = line_bytes(font, plain.substr(done), space);
                if (n == 0 || line_y + line_h >= bottom) {
                    return; // past the cell: not drawn
                }
                if (m.at < done + n) {
                    const mark here{text_width(font, plain.substr(done, m.at - done)), m.width, true, m.at};
                    underline(c, here, std::trunc(b.x + pad.x), std::trunc(line_y + pad.y), font->height, color);
                    return;
                }
                done += n;
                line_y += font->height + 2 * pad.y;
            }
        }


        void ring(context& ui, struct nk_rect r) {
            ui.current_widget_painter().focus_ring(nkx::canvas(ui.ref()), r, ui.current_theme());
        }
    }

    nkx::widget_result observed(const context& ui, struct nk_rect r, bool off) {
        const nk_context* ctx = ui.native();
        nkx::widget_result o;
        o.bounds = r;
        if (off || ctx->current == nullptr || ctx->current->layout == nullptr) {
            return o;
        }
        const struct nk_input* in = &ctx->input;
        const bool now = hits(ctx, r, in->mouse.pos); // the toolkit's hit test, now and a frame ago
        const bool before = hits(ctx, r, in->mouse.prev);
        o.hovered = now;
        o.active = now && nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_LEFT, r, nk_true) != 0;
        o.entered = now && !before;
        o.exited = before && !now;
        return o;
    }

    // =========================================================================================================
    // Focusable controls
    // =========================================================================================================

    // ---------------------------------------------------------------------------------------- control painter

    control_painter::~control_painter() = default;
    namespace {
        /// A painter's edit_look over Nuklear's text field style: what it sets
        void apply_edit_look(struct nk_style_edit& s, const edit_look& l) {
            if (l.background) {
                s.normal = s.hover = s.active = nkx::item(*l.background);
            }
            if (l.border) {
                s.border_color = *l.border;
            }
            if (l.border_width) {
                s.border = *l.border_width;
            }
            if (l.rounding) {
                s.rounding = *l.rounding;
            }
            if (l.padding) {
                s.padding = *l.padding;
                s.row_padding = 0;
            }
            if (l.text) {
                s.text_normal = s.text_hover = s.text_active = *l.text;
            }
            if (l.cursor) {
                s.cursor_normal = s.cursor_hover = *l.cursor;
            }
            if (l.cursor_text) {
                s.cursor_text_normal = s.cursor_text_hover = *l.cursor_text;
            }
            if (l.selection) {
                s.selected_normal = s.selected_hover = *l.selection;
            }
            if (l.selection_text) {
                s.selected_text_normal = s.selected_text_hover = *l.selection_text;
            }
            if (l.cursor_width) {
                s.cursor_size = *l.cursor_width;
            }
        }
    }

    void control_painter::button(const nkx::canvas&, const control_view&, const resolved_theme&) const {}
    void control_painter::checkbox(const nkx::canvas&, const control_view&, const resolved_theme&) const {}
    void control_painter::radio(const nkx::canvas&, const control_view&, const resolved_theme&) const {}
    void control_painter::label(const nkx::canvas&, const control_view&, const resolved_theme&) const {}
    edit_look control_painter::edit_field(const resolved_theme&) const { return {}; }
    void control_painter::edit_frame(const nkx::canvas&, const control_view&, const resolved_theme&) const {}

    float control_painter::combo_height(font_ref font) const {
        return (font != nullptr ? font->height : 13.0f) + 8;
    }

    float control_painter::drop_row_height(font_ref font) const {
        return (font != nullptr ? font->height : 13.0f) + 4;
    }

    void control_painter::combo_box(const nkx::canvas& c, const control_view& v, const resolved_theme& t) const {
        DEBUG_ENFORCE(v.style != nullptr && "nkx::ui::control_view: the toolkit gives the style");
        const struct nk_style& style = *v.style;
        // Nuklear's combo colors: the box, the chosen item, a triangle on the right
        const struct nk_style_combo& s = style.combo;
        const struct nk_color fill = s.normal.type == NK_STYLE_ITEM_COLOR ? s.normal.data.color : nk_rgb(60, 60, 60);
        c.fill_rect(v.bounds, fill, {.thickness = 1, .rounding = s.rounding});
        c.stroke_rect(v.bounds, v.focused ? style.text.color : s.border_color, {.thickness = 1, .rounding = s.rounding});
        const float h = v.bounds.h;
        const float arrow = std::floor(h / 3);
        const float ax = v.bounds.x + v.bounds.w - h / 2 - arrow / 2;
        const float ay = v.bounds.y + (h - arrow / 2) / 2;
        // The label's color (grayed while disabled): Nuklear's default style leaves symbol_normal unset (transparent)
        const struct nk_color label = v.disabled ? static_cast<struct nk_color>(t.disabled_text) : s.label_normal;
        c.fill_triangle(nk_vec2(ax, ay), nk_vec2(ax + arrow, ay), nk_vec2(ax + arrow / 2, ay + arrow / 2), label);
        if (v.font != nullptr && !v.text.empty()) {
            const struct nk_rect text = nk_rect(v.bounds.x + s.content_padding.x, v.bounds.y,
                                                v.bounds.w - s.content_padding.x - h, h);
            c.text({.font = v.font}, nk_rect(text.x, text.y + (h - v.font->height) / 2, text.w, v.font->height),
                   label, v.text);
        }
    }

    nkx::rect control_painter::edit_combo_field(nkx::rect box) const {
        return nk_rect(box.x, box.y, std::max(0.0f, box.w - box.h), box.h);
    }

    void control_painter::edit_combo(const nkx::canvas& c, const control_view& v, const resolved_theme& t) const {
        DEBUG_ENFORCE(v.style != nullptr && "nkx::ui::control_view: the toolkit gives the style");
        const struct nk_style& style = *v.style;
        // Nuklear's combo colors: a frame round the field and the button, a triangle in the button
        const struct nk_style_combo& s = style.combo;
        c.stroke_rect(v.bounds, v.focused ? style.text.color : s.border_color, {.thickness = 1, .rounding = s.rounding});
        const float h = v.bounds.h;
        const float arrow = std::floor(h / 3);
        const float ax = v.bounds.x + v.bounds.w - h / 2 - arrow / 2;
        const float ay = v.bounds.y + (h - arrow / 2) / 2;
        c.fill_triangle(nk_vec2(ax, ay), nk_vec2(ax + arrow, ay), nk_vec2(ax + arrow / 2, ay + arrow / 2),
                        v.disabled ? static_cast<struct nk_color>(t.disabled_text) : s.label_normal);
    }

    void control_painter::drop_list(const nkx::canvas& c, const drop_list_view& v, const resolved_theme&) const {
        DEBUG_ENFORCE(v.style != nullptr && "nkx::ui::drop_list_view: the toolkit gives the style");
        const struct nk_style& style = *v.style;
        // The menus' colors: a popup's background and border, the selectable's for the highlight
        const struct nk_style_button& item = style.contextual_button;
        const struct nk_color bg = item.normal.type == NK_STYLE_ITEM_COLOR ? item.normal.data.color
                                                                          : style.window.background;
        c.fill_rect(v.bounds, bg);
        c.stroke_rect(v.bounds, style.window.menu_border_color);
        for (int r = 0; r < v.rows; ++r) {
            const int i = v.first + r;
            if (i >= static_cast<int>(v.items.size())) {
                break;
            }
            const struct nk_rect row = nk_rect(v.bounds.x + 1, v.bounds.y + 1 + static_cast<float>(r) * v.row_height,
                                               v.bounds.w - 2, v.row_height);
            const bool lit = i == v.highlighted;
            if (lit) {
                c.fill_rect(row, item.hover.type == NK_STYLE_ITEM_COLOR ? item.hover.data.color : item.text_hover);
            }
            if (v.font != nullptr) {
                c.text({.font = v.font}, nk_rect(row.x + 4, row.y + (row.h - v.font->height) / 2, row.w - 8,
                                                 v.font->height),
                       lit ? item.text_hover : item.text_normal, v.items[static_cast<std::size_t>(i)]);
            }
        }
    }

    const control_painter& default_control_painter() {
        static const control_painter painter;
        return painter;
    }


    namespace {
        constexpr struct nk_color clear{0, 0, 0, 0};

        /// A button style that draws nothing (Nuklear keeps the behavior)
        void hide(struct nk_style_button& b) {
            b.normal = b.hover = b.active = nk_style_item_hide();
            b.border = 0;
            b.text_normal = b.text_hover = b.text_active = clear;
        }

        void hide(struct nk_style_toggle& t) {
            t.normal = t.hover = t.active = nk_style_item_hide();
            t.cursor_normal = t.cursor_hover = nk_style_item_hide();
            t.border = 0;
            t.text_normal = t.text_hover = t.text_active = clear;
        }
    }

    // ---------------------------------------------------------------------------------------------- controls

    nkx::button_result button(context& ui, std::string_view label, const button_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const bool custom = painter.draws_controls();
        const parsed_mnemonic marks = parse_mnemonic(label); // (parsed once)
        const std::string& text = marks.plain;
        // Disabled by its options: core's scope, which nests (never Nuklear's raw end: it would end an enclosing one)
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_button saved = ctx->style.button;
        if (custom) {
            hide(ctx->style.button);
        }
        const auto r = nkx::button(ui, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.button = saved;

        const nk_hash window = logical_window(ui);
        const focus_result f = register_focusable(ui, options.identity.empty() ? focus_key(ui, label) : ui.scoped(options.identity.value), r.bounds,
                                         {.mnemonic = marks.letter, .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = true,
                                          .focus_on_click = options.focus_on_click});
        bool pressed = static_cast<bool>(r) && !off;
        if (f.focused && (internal::keyboard_of(ui).take(key::space) || take_enter(ui))) {
            pressed = true;
        }
        pressed = pressed || f.mnemonic;
        // Windows' rule: a focused push button is the default one; else the dialog's default button is
        const bool is_default = f.focused || (options.is_default && !internal::keyboard_of(ui).button_focused(window));
        // The default button takes Enter while no push button has the focus (a focused one took it above)
        if (!pressed && !off && options.is_default && !f.focused && is_default && has_keyboard(ui) && take_enter(ui)) {
            pressed = true;
        }
        if (custom) {
            painter.button(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                   .pressed = r.active, .focused = f.focused,
                                                   .disabled = off, .is_default = is_default && !off,
                                                   .checked = false, .font = ctx->style.font}, ui.current_theme());
            return nkx::button_result{pressed, r.hovered, r.active, r.entered, r.exited, r.bounds};
        }
        const struct nk_user_font* font = ctx->style.font;
        const float fh = font != nullptr ? font->height : 0;
        const nkx::canvas c(ui.ref());
        const float tw = text_width(font, text);
        const float tx = r.bounds.x + std::floor((r.bounds.w - tw) / 2);
        const float ty = r.bounds.y + std::floor((r.bounds.h - fh) / 2);
        underline(c, mark_in(font, marks), tx, ty, fh, ctx->style.button.text_normal);
        if (is_default && !off) {
            // The default button's heavier frame, as Windows draws it
            c.stroke_rect(r.bounds, ctx->style.text.color, {.thickness = 2, .rounding = ctx->style.button.rounding});
        }
        if (f.focused) {
            ring(ui, nk_rect(r.bounds.x + 3, r.bounds.y + 3, r.bounds.w - 6, r.bounds.h - 6));
        }
        return nkx::button_result{pressed, r.hovered, r.active, r.entered, r.exited, r.bounds};
    }

    namespace {
        /// Underline and focus ring for a toggle's label (Nuklear puts it right of a box the font's height wide)
        void toggle_extras(context& ui, const parsed_mnemonic& marks, struct nk_rect bounds, float spacing, bool focused) {
            const struct nk_user_font* font = ui->style.font;
            const float fh = font != nullptr ? font->height : 0;
            const float x = bounds.x + fh + spacing;
            const float y = bounds.y + std::floor((bounds.h - fh) / 2);
            const nkx::canvas c(ui.ref());
            underline(c, mark_in(font, marks), x, y, fh, ui->style.text.color);
            if (focused) {
                ring(ui, nk_rect(x - 2, y - 1, text_width(font, marks.plain) + 4, fh + 2));
            }
        }
    }

    nkx::widget_result checkbox(context& ui, std::string_view label, bool& value, const toggle_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const bool custom = painter.draws_controls();
        const parsed_mnemonic marks = parse_mnemonic(label); // (parsed once)
        const std::string& text = marks.plain;
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_toggle saved = ctx->style.checkbox;
        if (custom) {
            hide(ctx->style.checkbox);
        }
        const auto r = nkx::checkbox(ui, value, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.checkbox = saved;
        bool changed = r.changed;
        const focus_result f = register_focusable(ui, options.identity.empty() ? focus_key(ui, label) : ui.scoped(options.identity.value), r.bounds,
                                         {.mnemonic = marks.letter, .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = false,
                                          .focus_on_click = options.focus_on_click});
        if ((f.focused && internal::keyboard_of(ui).take(key::space)) || f.mnemonic) {
            value = !value;
            changed = true;
        }
        if (custom) {
            painter.checkbox(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                      .pressed = r.active, .focused = f.focused, .disabled = off,
                                                      .is_default = false, .checked = value,
                                                      .font = ctx->style.font}, ui.current_theme());
        } else {
            toggle_extras(ui, marks, r.bounds, ctx->style.checkbox.spacing, f.focused);
        }
        return nkx::widget_result{changed, r.hovered, r.active, r.entered, r.exited, r.bounds};
    }

    nkx::widget_result radio(context& ui, std::string_view label, int& selected, int value,
                             const toggle_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const bool custom = painter.draws_controls();
        const parsed_mnemonic marks = parse_mnemonic(label); // (parsed once)
        const std::string& text = marks.plain;
        const int before = selected;
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_toggle saved = ctx->style.option;
        if (custom) {
            hide(ctx->style.option);
        }
        const auto r = nkx::radio(ui, selected, value, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.option = saved;
        const focus_result f = register_focusable(ui, options.identity.empty() ? focus_key(ui, label) : ui.scoped(options.identity.value), r.bounds,
                                         {.mnemonic = marks.letter, .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = false,
                                          .focus_on_click = options.focus_on_click});
        if ((f.focused && internal::keyboard_of(ui).take(key::space)) || f.mnemonic) {
            selected = value;
        }
        if (custom) {
            painter.radio(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                         .pressed = r.active, .focused = f.focused, .disabled = off,
                                                         .is_default = false, .checked = selected == value,
                                                         .font = ctx->style.font}, ui.current_theme());
        } else {
            toggle_extras(ui, marks, r.bounds, ctx->style.option.spacing, f.focused);
        }
        return nkx::widget_result{before != selected, r.hovered, r.active, r.entered, r.exited, r.bounds};
    }

    namespace {
        /// A text field's own state, from last frame
        struct edit_memory {
            bool was_active{false}; ///< Nuklear's field had the keyboard
            bool had_keys{false};   ///< the toolkit's focus was on the field, which has had the keyboard since
            int cursor{0};          ///< its caret and selection while it had the keyboard
            int sel_start{0};
            int sel_end{0};
        };
        [[nodiscard]] edit_memory& edit_memory_of(context& ui, std::uint64_t id) {
            return ui.state<edit_memory>(nkx::id{id ^ 0x5EED5EEDull});
        }

        /// edit(), as a Tab stop or not
        nkx::edit_result edit_field(context& ui, id name, std::string& text,
                                    const nkx::edit_options& options, bool tab_stop) {
            nk_context* ctx = ui.native();
            const control_painter& painter = ui.current_control_painter();
            const nk_hash window = logical_window(ui);
            const std::uint64_t id = focus_key(ui, name);
            edit_memory& memory = edit_memory_of(ui, id);
            const bool was_active = memory.was_active;
            nkx::edit_options o = options;
            // Held under its window's open core popup, Nuklear's field keeps its state (caret, selection) for after
            const bool held = internal::keyboard_of(ui).held(window);
            bool want = !effectively_disabled(ctx) && internal::keyboard_of(ui).focused(window, id);
            if (want && !was_active && !held && ctx->current != nullptr) {
                // Focused, Nuklear's field not having the keys: it takes them. Still focused, its field let go (a
                // click elsewhere, scrolled out of view), not if a core widget of the window took them: the focus
                // leaves the window's controls. Not while a click goes on: what it lands on takes them (a core
                // field as it is pressed, a core property as it is let go), the field once it ends
                const struct nk_mouse_button& left = ctx->input.mouse.buttons[NK_BUTTON_LEFT];
                if (memory.had_keys && internal::keyboard_of(ui).core_has_keys(*ctx->current)) {
                    internal::keyboard_of(ui).drop_focus(window);
                    want = false;
                } else if (left.down != 0 || left.clicked != 0) {
                    want = false;
                }
            }
            if (want && !was_active) {
                o.focus = true; // Tabbed to, or focused by a mnemonic: Nuklear's field takes the keyboard
            }
            if (o.focus && ctx->current != nullptr) {
                // Nuklear's field takes its selection and cursor from its window's edit state as it takes the
                // focus, where the field focused before left its own (past a shorter text's end, Nuklear
                // asserts). Focused by the keyboard, its text is selected, as in a Windows dialog; focused by the
                // application, they are kept within its text
                int glyphs = 0;
                for (const char ch : text) {
                    glyphs += (static_cast<unsigned char>(ch) & 0xC0) != 0x80 ? 1 : 0;
                }
                // (the application focuses it with set_focus: the same, as a Windows dialog's SetFocus does).
                // Still focused, its Nuklear field let go by a click elsewhere in the window that took no focus:
                // its caret and selection come back as they were
                auto& e = ctx->current->edit;
                if (memory.had_keys) {
                    e.cursor = std::clamp(memory.cursor, 0, glyphs);
                    e.sel_start = std::clamp(memory.sel_start, 0, glyphs);
                    e.sel_end = std::clamp(memory.sel_end, 0, glyphs);
                } else {
                    e.sel_start = 0;
                    e.sel_end = glyphs;
                    e.cursor = glyphs;
                }
            }
            nkx::edit_result r;
            {
                // The painter's look while the field is placed, put back however it ends (a clipboard's throw too)
                struct nk_style_edit look = ctx->style.edit;
                apply_edit_look(look, painter.edit_field(ui.current_theme()));
                const nkx::style_override looks(ctx->style.edit, look);
                r = nkx::edit(ui, o, text);
            }
            if (r.focused && ctx->current != nullptr) {
                internal::keyboard_of(ui).own_field(*ctx->current, window, id); // (the toolkit's, not a core one)
            }
            // A field that takes text: the input method and the application's keys go by it (a read-only one, or a
            // disabled one, which Nuklear makes read-only, takes none)
            const bool takes_text = !o.flags.has(nkx::edit_flags::read_only) && !effectively_disabled(ctx);
            const focus_result f = register_focusable(ui, id, r.bounds,
                                             {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = takes_text,
                                              .tab_stop = tab_stop, .push_button = false,
                                              .takes_enter = o.flags.has(nkx::edit_flags::multiline) &&
                                                             !o.flags.has(nkx::edit_flags::commit_on_enter)});
            if (r.focus_gained) {
                internal::keyboard_of(ui).focus(ui, window, id);
            }
            if (!held && !f.focused && !r.focus_gained && r.focused) {
                nkx::unfocus_edit(ui); // the focus went elsewhere: Nuklear's field lets the keyboard go
            }
            if (!held) {
                const bool focused = f.focused || r.focus_gained;
                memory.was_active = r.focused && focused;
                // (a field waiting for a click to end before it takes the keys hasn't had them: it takes them as
                // newly focused, its text selected)
                memory.had_keys = focused && (memory.was_active || memory.had_keys);
                if (memory.was_active && takes_text) {
                    internal::keyboard_of(ui).set_text_focus({r.caret, o.flags}); // the field keeps the keyboard
                }
                if (memory.was_active && ctx->current != nullptr) {
                    const auto& e = ctx->current->edit;
                    memory.cursor = e.cursor;
                    memory.sel_start = e.sel_start;
                    memory.sel_end = e.sel_end;
                }
            } else if (r.focused && takes_text && ctx->current != nullptr && ctx->current->parent != nullptr &&
                       (ctx->current->layout->flags & NK_WINDOW_ROM) == 0) {
                // In the held window's open core popup (an nkx_popup), taking input: typing reaches it there
                internal::keyboard_of(ui).set_text_focus({r.caret, o.flags});
            }
            painter.edit_frame(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = {}, .hovered = r.hovered,
                                                       .pressed = false, .focused = f.focused,
                                                       .disabled = effectively_disabled(ctx), .is_default = false,
                                                       .checked = false, .font = ctx->style.font}, ui.current_theme());
            return r;
        }
    }

    nkx::edit_result edit(context& ui, id name, std::string& text, const edit_options& options) {
        const nkx::disabled scope(ui, options.disabled);
        return edit_field(ui, name, text,
                          {.flags = options.flags, .filter = options.filter, .max_length = options.max_length,
                           .password = options.password},
                          options.tab_stop);
    }

    namespace {
        /// A combo box's box in its cell, cut to whole pixels as nk_widget cuts it: as tall as the painter says, in
        /// whole pixels too
        [[nodiscard]] struct nk_rect combo_box_in(struct nk_rect cell, const control_painter& painter,
                                                  const struct nk_user_font* font) {
            return nk_rect(cell.x, cell.y, cell.w, std::floor(std::min(cell.h, painter.combo_height(font))));
        }

        /**
         * The offset from `origin` that lands on `target`, a whole pixel: `origin + offset` is `target` exactly, so a
         * widget Nuklear places there (nk_layout_space_push) is cut to `target` (`target - origin` alone may round
         * to a sum a float's step short of it, a pixel off once cut)
         */
        [[nodiscard]] float landing_offset(float origin, float target) noexcept {
            float offset = target - origin;
            for (int step = 0; step < 4 && origin + offset != target; ++step) {
                offset = std::nextafter(offset, origin + offset < target ? HUGE_VALF : -HUGE_VALF);
            }
            return offset;
        }

        /// An editable combo box's text field where the painter puts it, cut to whole pixels inside the unrounded
        /// `cell` its group is placed in (and clipped to): there Nuklear places it exactly, and it gets every press
        [[nodiscard]] struct nk_rect field_in(struct nk_rect field, struct nk_rect cell) noexcept {
            const float x0 = std::ceil(std::max(field.x, cell.x));
            const float y0 = std::ceil(std::max(field.y, cell.y));
            const float x1 = std::floor(std::min(field.x + field.w, cell.x + cell.w));
            const float y1 = std::floor(std::min(field.y + field.h, cell.y + cell.h));
            return nk_rect(x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0));
        }

        /// What a raw Nuklear begin opened, ended however the scope ends (a throw too)
        template<nkx::detail::end_rule Rule, auto Ender>
        class [[nodiscard]] opened : public nkx::detail::scope_guard<Rule, Ender> {
            public:
                opened(nkx::context_ref ctx, bool open) : nkx::detail::scope_guard<Rule, Ender>(ctx, open) {}
        };

        /// A combo box's drop-down list: one behaviour for combo_box and edit_combo
        struct dropdown {
            context& ui;
            popup_layer& layer;
            std::uint64_t list;
            int count;

            [[nodiscard]] bool open() const { return layer.dropdown_open(list); }

            /// A row chosen last (a click, Enter): the chosen row, unless disabled; disabled while down: it goes up,
            /// unchosen
            [[nodiscard]] std::optional<int> start(bool off) const {
                std::optional<int> chosen = layer.take_dropdown_choice(list);
                if (off) {
                    chosen.reset();
                    if (open()) {
                        layer.close_dropdown();
                    }
                }
                return chosen;
            }

            /// The keys while it is down: Up, Down, Page Up and Down move in it; Enter, Alt+Up or F4 choose. The row
            /// chosen, if any; `arrows`: an arrow key was taken (Up, Down, Alt+Up)
            [[nodiscard]] std::optional<int> keys_down(int page, bool& arrows) const {
                if (take_own_key(ui, key::up)) {
                    layer.dropdown_step(list, -1);
                    arrows = true;
                }
                if (take_own_key(ui, key::down)) {
                    layer.dropdown_step(list, 1);
                    arrows = true;
                }
                if (take_own_key(ui, key::page_up)) layer.dropdown_step(list, -page);
                if (take_own_key(ui, key::page_down)) layer.dropdown_step(list, page);
                const bool alt_up = take_own_key(ui, {key::up, {.alt = true}});
                arrows = arrows || alt_up;
                if (take_enter(ui) || alt_up || take_own_key(ui, key::f4)) {
                    layer.dropdown_choose(list);
                    return layer.take_dropdown_choice(list);
                }
                return std::nullopt;
            }

            /// The keys while it is up: Alt+Down or F4 drop it down at `current`; true if Alt+Down was taken
            [[nodiscard]] bool keys_up(int current) const {
                const bool alt_down = take_own_key(ui, {key::down, {.alt = true}});
                if ((alt_down || take_own_key(ui, key::f4)) && count > 0) {
                    layer.open_dropdown(list, current, false);
                }
                return alt_down;
            }

            /// A press: it goes up when down, else down at `current` (the mouse's: its rows follow the mouse)
            void press(int current) const {
                if (open()) {
                    layer.close_dropdown();
                } else if (count > 0) {
                    layer.open_dropdown(list, current, true);
                }
            }

            /// Declares it to the popup layer when down, under `box`; true if down
            bool declare(struct nk_rect box, string_list items, const control_painter& painter,
                         const struct nk_user_font* font, int rows) const {
                if (!open()) {
                    return false;
                }
                layer.declare_dropdown(list, {.anchor = box, .items = items, .row_height = painter.drop_row_height(font),
                                              .rows = rows, .font = font},
                                       ui.viewport());
                return true;
            }
        };
    }

    nkx::widget_result combo_box(context& ui, id name, int& selected, string_list items,
                   const combo_options& options) {
        const nkx::disabled scope(ui, options.disabled); // (core's scope, which nests)
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const nk_hash window = logical_window(ui);
        const std::uint64_t id = focus_key(ui, name);
        popup_layer& layer = internal::layer(ui);
        const std::uint64_t list = identity::mix(window, id);
        const struct nk_user_font* font = ctx->style.font;
        const int count = static_cast<int>(items.size());
        const bool off = effectively_disabled(ctx);

        struct nk_rect cell{};
        const bool visible = nk_widget(&cell, ctx) != NK_WIDGET_INVALID; // scrolled out: no press
        const struct nk_rect box = combo_box_in(cell, painter, font);
        const focus_result f = register_focusable(ui, id, box,
                                         {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = false,
                                          .tab_stop = options.tab_stop, .push_button = false});
        bool changed = false;
        const auto choose = [&](int i) {
            i = std::max(0, std::min(count - 1, i));
            if (count > 0 && i != selected) {
                selected = i;
                changed = true;
            }
        };
        const dropdown drop{ui, layer, list, count};
        if (const auto chosen = drop.start(off)) {
            choose(*chosen);
        }

        // The mouse: a press on the box drops the list down, or takes it up
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (!off && visible && in.mouse_pressed(nkx::mouse_button::left) && hits(ctx, box, p)) {
            drop.press(selected);
        }

        // The keys, focused: Up, Down, Home, End choose in the box; Alt+Down or F4 drop the list down; down, they
        // move in it, Enter (or Alt+Up, F4) chooses
        if (f.focused) {
            if (drop.open()) {
                bool arrows = false;
                if (const auto chosen = drop.keys_down(options.visible_rows, arrows)) {
                    choose(*chosen);
                }
            } else {
                if (take_own_key(ui, key::up)) choose(selected - 1);
                if (take_own_key(ui, key::down)) choose(selected + 1);
                if (take_own_key(ui, key::home)) choose(0);
                if (take_own_key(ui, key::end)) choose(count - 1);
                (void)drop.keys_up(selected);
            }
        }
        const bool open = drop.declare(box, items, painter, font, options.visible_rows);
        const std::string_view shown =
            selected >= 0 && selected < count ? items[static_cast<std::size_t>(selected)] : std::string_view{};
        painter.combo_box(nkx::canvas(ui.ref()),
                          {.bounds = box, .text = shown, .hovered = !off && hits(ctx, box, in.mouse_position()), .pressed = open,
                           .focused = f.focused, .disabled = off, .is_default = false, .checked = false,
                           .font = font, .style = &ctx->style},
                          ui.current_theme());
        nkx::widget_result result = observed(ui, box, off);
        result.changed = changed;
        return result;
    }

    nkx::widget_result edit_combo(context& ui, id name, std::string& text, string_list items,
                                  const combo_options& options) {
        const nkx::disabled scope(ui, options.disabled); // (core's scope, which nests)
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const nk_hash window = logical_window(ui);
        const std::uint64_t id = focus_key(ui, name);
        popup_layer& layer = internal::layer(ui);
        const std::uint64_t list = identity::mix(window, id);
        const struct nk_user_font* font = ctx->style.font;
        const int count = static_cast<int>(items.size());
        const auto match = [&] {
            for (int i = 0; i < count; ++i) {
                if (items[static_cast<std::size_t>(i)] == text) {
                    return i;
                }
            }
            return -1;
        };

        // An item chosen: it is the text, all of it selected (as the keyboard's focus selects it)
        bool changed = false;
        const auto take = [&](int i) {
            if (i < 0 || i >= count) {
                return;
            }
            if (text != items[static_cast<std::size_t>(i)]) {
                text = items[static_cast<std::size_t>(i)];
                changed = true;
            }
            edit_memory_of(ui, id) = {}; // the field focused anew: its text selected
            internal::keyboard_of(ui).focus(ui, window, id);
        };
        const bool off = effectively_disabled(ctx);
        const dropdown drop{ui, layer, list, count};
        if (const auto chosen = drop.start(off)) {
            take(*chosen);
        }
        const bool focused = !off && internal::keyboard_of(ui).focused(window, id);

        // The keys, focused: Alt+Down or F4 drop the list down; down, they move in it, Enter (or Alt+Up, F4)
        // chooses; up, Up and Down step through the items into the text. An arrow taken here doesn't reach
        // Nuklear's field (it would move the cursor, undoing the selection)
        bool arrows = false;
        if (focused) {
            if (drop.open()) {
                if (const auto chosen = drop.keys_down(options.visible_rows, arrows)) {
                    take(*chosen);
                }
            } else {
                const int at = match();
                if (take_own_key(ui, key::up) && count > 0) { take(at < 0 ? 0 : std::max(0, at - 1)); arrows = true; }
                if (take_own_key(ui, key::down) && count > 0) { take(at < 0 ? 0 : std::min(count - 1, at + 1)); arrows = true; }
                arrows = drop.keys_up(match()) || arrows;
            }
        }
        if (arrows) {
            for (const nk_keys k : {NK_KEY_UP, NK_KEY_DOWN}) {
                ctx->input.keyboard.keys[k].down = nk_false;
                ctx->input.keyboard.keys[k].clicked = 0;
            }
        }

        // The cell: a group holding the text field where the painter puts it; the rest of the box is the button.
        // In Nuklear's whole pixels: the box as combo_box's (the cell nk_widget gives), the field as Nuklear places
        // it in the group, which gets the cell unrounded. Where the field is painted but Nuklear's can't reach (cut
        // to the group's whole pixels), a press is neither's
        const struct nk_rect cell = nkx::detail::peek_cell(ctx);
        const struct nk_rect box = combo_box_in(nkx::detail::peek_widget_bounds(ctx), painter, font);
        const struct nk_rect painted = painter.edit_combo_field(box);
        const struct nk_rect field = field_in(painted, cell);
        const auto on_button = [&](struct nk_vec2 p) { return hits(ctx, box, p) && !inside(painted, p); };
        {
            // (the style set and restored directly, never on Nuklear's fixed-depth stacks)
            nkx::style_scope bare;
            bare.set(ctx->style.window.group_padding, nk_vec2(0, 0))
                .set(ctx->style.window.group_border, 0.0f)
                .set(ctx->style.window.fixed_background, nk_style_item_hide());
            // (the field's clipboard may throw: the group and its space end in order then)
            const std::string group = identity::nuklear_name(ui, "##nkx.edit_combo", name);
            // (the field's identity in the window; none outside one, a release build's misuse: nothing is placed)
            const std::optional<nk_hash> field_name =
                ctx->current != nullptr ? std::optional<nk_hash>(ctx->current->edit.seq) : std::nullopt;
            if (const opened<nkx::detail::end_rule::if_open, nk_group_end> g(
                    ctx, nk_group_begin(ctx, group.c_str(), NK_WINDOW_NO_SCROLLBAR) != 0); g) {
                nk_layout_space_begin(ctx, NK_STATIC, field.h, 1);
                const opened<nkx::detail::end_rule::always, nk_layout_space_end> space(ctx, true);
                nk_layout_space_push(ctx, nk_rect(landing_offset(cell.x, field.x), landing_offset(cell.y, field.y),
                                                  field.w, field.h));
                changed = edit_field(ui, name, text, {}, options.tab_stop).changed || changed;
            } else if (field_name) {
                // The group scrolled or clipped out of view, its field not placed: counted as one out of view is
                // (the window's next fields keep their identities), letting the keyboard go, as its memory says (as
                // a field out of view reports it: back in view, still focused, it takes the keyboard again)
                nkx::detail::count_unplaced_field(ctx, *field_name);
                if (!internal::keyboard_of(ui).held(window)) {
                    edit_memory_of(ui, id).was_active = false;
                }
            }
        }

        // The mouse: a press on the button drops the list down, or takes it up, and focuses the field
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (!off && in.mouse_pressed(nkx::mouse_button::left) && on_button(p)) {
            drop.press(match());
            if (!internal::keyboard_of(ui).focused(window, id)) {
                internal::keyboard_of(ui).focus(ui, window, id);
            }
        }
        const bool open = drop.declare(box, items, painter, font, options.visible_rows);
        painter.edit_combo(nkx::canvas(ui.ref()),
                           {.bounds = box, .text = text, .hovered = !off && on_button(in.mouse_position()), .pressed = open,
                            .focused = !off && internal::keyboard_of(ui).focused(window, id), .disabled = off, .is_default = false,
                            .checked = false, .font = font, .style = &ctx->style},
                           ui.current_theme());
        nkx::widget_result result = observed(ui, box, off);
        result.changed = changed;
        return result;
    }

    nkx::display_result label(context& ui, std::string_view text, const label_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        struct nk_rect bounds{};
        if (painter.draws_controls()) {
            (void)nk_widget(&bounds, ctx);
            painter.label(nkx::canvas(ui.ref()), {.bounds = bounds, .text = text, .hovered = false, .pressed = false,
                                                  .focused = false, .disabled = effectively_disabled(ctx),
                                                  .is_default = false,
                                                  .checked = false, .font = ctx->style.font,
                                                  // (both axes said: an axis left out is left, middle)
                                                  .align = nkx::flags<nkx::align>(nkx::detail::resolve_align(options.align)),
                                                  .wrap = options.wrap, .style = &ctx->style},
                          ui.current_theme());
        } else {
            // Aligned as asked (a wrapped label stays left: core's label_wrap, as Nuklear's, has no alignment)
            const parsed_mnemonic marks = parse_mnemonic(text); // (parsed once)
            const std::string& plain = marks.plain;
            const struct nk_user_font* font = ui->style.font;
            const struct nk_vec2 pad = ui->style.text.padding;
            // Nuklear draws a text in its cell unrounded (nk_text_colored, nk_text_wrap_colored): the underline is
            // placed there, and the lines broken as there; the result keeps the whole-pixel bounds
            const struct nk_rect text_cell = nkx::detail::peek_cell(ctx);
            if (options.wrap) {
                bounds = nkx::label_wrap(ui, plain).bounds;
                underline_wrapped(nkx::canvas(ui.ref()), font, plain, mark_in(font, marks), text_cell, pad,
                                  ui->style.text.color);
            } else {
                bounds = nkx::label(ui, {.align = options.align}, plain).bounds;
                const struct nk_rect& b = text_cell;
                const float fh = font != nullptr ? font->height : 0;
                const nk_flags a = nkx::detail::resolve_align(options.align);
                // Where Nuklear draws the text (nk_widget_text: its width counts the padding twice, a centred or
                // right text twice more; never left of the padding; left tested first), at the whole pixel it
                // draws at
                const float w = text_width(font, plain);
                float x = b.x + pad.x;
                if ((a & NK_TEXT_ALIGN_LEFT) == 0 && (a & NK_TEXT_ALIGN_CENTERED) != 0) {
                    x = std::max(b.x + pad.x, b.x + pad.x + (b.w - w - 6 * pad.x) / 2);
                } else if ((a & NK_TEXT_ALIGN_LEFT) == 0 && (a & NK_TEXT_ALIGN_RIGHT) != 0) {
                    x = std::max(b.x + pad.x, b.x + b.w - w - 4 * pad.x);
                }
                float y = b.y + b.h / 2 - fh / 2;
                if ((a & NK_TEXT_ALIGN_TOP) != 0) {
                    y = b.y + pad.y;
                } else if ((a & NK_TEXT_ALIGN_BOTTOM) != 0) {
                    y = b.y + b.h - fh;
                }
                underline(nkx::canvas(ui.ref()), mark_in(font, marks), std::trunc(x), std::trunc(y), fh,
                          ui->style.text.color);
            }
        }
        // A focus target for its `&` letter only (it focuses the next control); a label without one is none
        if (const char32_t letter = mnemonic_letter(text); letter != 0) {
            (void)register_focusable(ui, focus_key(ui, options.identity.empty() ? id(text) : options.identity), bounds,
                            {.mnemonic = letter, .action = mnemonic_action::focus_next, .takes_text = false,
                             .tab_stop = false, .push_button = false, .focus_on_click = false});
        }
        const nkx::widget_result o = observed(ui, bounds, false); // a disabled label still reports hover, as core's
        return nkx::display_result{bounds, o.hovered, o.entered, o.exited};
    }
}
