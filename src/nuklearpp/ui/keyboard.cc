/**
 * @file keyboard.cc
 * @brief The toolkit's keyboard: presses, focus, Tab order, mnemonics, shortcuts; the focusable controls
 */

#include <nuklearpp/ui/keyboard.hh>

#include <nuklearpp/button.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace nkx::ui {
    // =========================================================================================================
    // Presses, focus, navigation
    // =========================================================================================================

    void keyboard::event(key k, bool down, modifiers mods, char32_t ch, char32_t latin) {
        m_fed = true;
        if (k == key::alt) {
            // Alt pressed and released alone opens the menu bar
            if (down) {
                m_alt_alone = true;
            } else if (m_alt_alone) {
                m_queue.push_back({key::menu, 0, {}, false, 0});
                m_alt_alone = false;
            }
            return;
        }
        if (!down) {
            return;
        }
        m_alt_alone = false;
        if (k == key::shift || k == key::ctrl) {
            return;
        }
        m_queue.push_back({k, upper_case(ch), mods, false, upper_case(latin)});
        if (k == key::f10 && mods == modifiers{}) {
            m_queue.push_back({key::menu, 0, {}, false, 0});
        }
    }

    void keyboard::begin_frame() {
        m_presses = std::move(m_queue);
        m_queue.clear();
        m_frame_start_focus = m_focus;
        m_mnemonic = {};
    }

    void keyboard::end_frame() {
        m_prev_order = std::move(m_order);
        m_order.clear();
    }

    bool keyboard::take(key k, modifiers mods, char32_t ch) {
        ch = upper_case(ch);
        for (press& p : m_presses) {
            if (!p.used && p.k == k && p.mods == mods &&
                (k != key::character || p.ch == ch || (p.latin != 0 && p.latin == ch))) {
                p.used = true;
                return true;
            }
        }
        return false;
    }

    namespace {
        [[nodiscard]] const struct nk_window* shown_window(const nk_context* ctx, nk_hash name) noexcept {
            for (const struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == name) {
                    return (w->flags & NK_WINDOW_HIDDEN) == 0 ? w : nullptr;
                }
            }
            return nullptr;
        }
    }

    nk_hash keyboard::scope(context& ui) const {
        // An open application popup (the innermost) opened over the top modal or with none, as Windows gives a
        // drop-down panel the keyboard; the window with the keyboard stays its owner, which gets it back when the
        // popup closes
        if (const nk_hash popup = ui.layer().keyboard_popup(); popup != 0 && shown_window(ui.native(), popup) != nullptr) {
            return popup;
        }
        if (const nk_hash modal = ui.layer().top_modal_window(); modal != 0) {
            return modal;
        }
        if (m_key_window != 0) {
            if (shown_window(ui.native(), m_key_window) != nullptr) {
                return m_key_window;
            }
            // Gone or hidden, until navigate picks the next: the active framed window, never the hovered one
            const nk_hash active = ui.windows().active();
            return active != 0 && shown_window(ui.native(), active) != nullptr ? active : 0;
        }
        const struct nk_window* w = ui->active;
        while (w != nullptr && w->parent != nullptr) {
            w = w->parent;
        }
        return w != nullptr ? w->name : 0;
    }

    void keyboard::hold(context& ui) {
        // The window with the keyboard has its own Nuklear popup open (a core combo's list, nkx_popup): the window is
        // held. Its controls aren't focused (they take no keys), Tab, mnemonics, Enter and Ctrl+Tab skip it, its menu
        // bar isn't opened from the keyboard and Escape doesn't cancel it. Nothing is used up: an open menu, the
        // application's shortcuts and keys take theirs. The focus stays where it is (docs/design/toolkit.md §17.8)
        const nk_hash k = scope(ui);
        const struct nk_window* w = shown_window(ui.native(), k);
        m_held_window = w != nullptr && open_popup_of(w) != nullptr ? k : 0;
    }

    void keyboard::navigate(context& ui) {
        // A window Nuklear has freed (a closed dialog) loses its focus: opened again, it starts afresh
        const auto alive = [&](nk_hash w) {
            for (const struct nk_window* it = ui->begin; it != nullptr; it = it->next) {
                if (it->name == w) {
                    return true;
                }
            }
            return false;
        };
        std::erase_if(m_remembered, [&](const auto& kv) { return !alive(kv.first); });
        if (m_focus.window != 0 && !alive(m_focus.window)) {
            m_focus = {};
        } else if (m_focus.window != 0 && shown_window(ui.native(), m_focus.window) == nullptr) {
            m_focus = {}; // a hidden window has no focus: shown again, it gets back the one it remembers
        }
        // A widget of `window` that could hold the focus last frame: a Tab stop or one a click focuses, not disabled
        // (a widget may have been disabled or gone since: §17.3)
        const auto still_focusable = [&](nk_hash window, std::uint64_t id) {
            return std::ranges::any_of(m_prev_order, [&](const entry& e) {
                return e.who == target{window, id} && (e.options.tab_stop || e.options.click);
            });
        };

        // The window the keyboard goes to changes on a press in another window and when the toolkit activates a
        // framed window (a new one, the taskbar's choice, the next one when the active one goes): the focus left
        // elsewhere is parked (its window remembers it). A press that lands on nothing that takes it changes nothing:
        // a bar that doesn't activate, an application popup, the popup layer's menus and lists, a window without
        // input, the desktop (a background window: the framed window stays active, so it keeps the keyboard). A left
        // or a right press counts, as in Windows; a click on a focusable widget focuses it when it registers
        // (docs/design/toolkit.md §16.1)
        nk_hash now = 0;
        bool press_on_stop = false; // a left press on a widget a click focuses: it takes the focus itself
        {
            const struct nk_mouse_button& left = ui->input.mouse.buttons[NK_BUTTON_LEFT];
            const struct nk_mouse_button& right = ui->input.mouse.buttons[NK_BUTTON_RIGHT];
            const bool left_press = left.clicked != 0 && left.down;
            if (left_press || (right.clicked != 0 && right.down)) {
                const struct nk_vec2 p = ui->input.mouse.pos;
                const struct nk_window* top = window_at(ui.native(), p);
                if (top != nullptr &&
                    (top->flags & (static_cast<nk_flags>(NK_WINDOW_NO_INPUT) | NK_WINDOW_BACKGROUND)) == 0 &&
                    ui.windows().activates(top->name) && !ui.layer().popup_window(top->name)) {
                    now = top->name;
                    press_on_stop = left_press && std::ranges::any_of(m_prev_order, [&](const entry& e) {
                        const struct nk_rect& b = e.bounds;
                        return e.who.window == now && (e.options.tab_stop || e.options.click) && p.x >= b.x &&
                               p.y >= b.y &&
                               p.x < b.x + b.w && p.y < b.y + b.h;
                    });
                }
            }
            if (const nk_hash active = ui.windows().active(); active != m_seen_active) {
                m_seen_active = active;
                if (now == 0 && active != 0) {
                    now = active;
                }
            }
            if (now == 0 && m_key_window != 0 && shown_window(ui.native(), m_key_window) == nullptr) {
                // The window with the keyboard is gone or hidden: the active framed window, else the topmost that
                // would take a press (not the one under the mouse: Nuklear's active window follows hover)
                now = ui.windows().active();
                if (now == 0 || shown_window(ui.native(), now) == nullptr) {
                    now = 0;
                    for (const struct nk_window* w = ui->begin; w != nullptr; w = w->next) {
                        if ((w->flags & (static_cast<nk_flags>(NK_WINDOW_HIDDEN) | NK_WINDOW_NO_INPUT |
                                         NK_WINDOW_BACKGROUND)) == 0 &&
                            ui.windows().activates(w->name) && !ui.layer().popup_window(w->name)) {
                            now = w->name;
                        }
                    }
                }
                m_key_window = now;
            }
            if (now != 0) {
                m_key_window = now;
                if (m_focus.window != 0 && m_focus.window != now) {
                    m_remembered[m_focus.window] = m_focus.id;
                    m_focus = {};
                }
            }
        }
        // The keyboard's window gets back the focus it had when there is none, on a change: the focus parked or lost
        // (its window closed or hidden), the window with the keyboard changed (a press back in it, a modal or a
        // popup closed). Not every frame: a widget enabled again later doesn't take the focus by itself. Not when
        // the press lands on a Tab stop, which takes it
        {
            const nk_hash k = scope(ui);
            if (k != m_last_scope && k == ui.layer().keyboard_popup() && m_focus.window != 0 && m_focus.window != k) {
                // An application popup took the keyboard: the focus left behind is parked (a modal takes it below)
                m_remembered[m_focus.window] = m_focus.id;
                m_focus = {};
            }
            const bool changed = (m_frame_start_focus.window != 0 && m_focus.window == 0) || now != 0 || k != m_last_scope;
            m_last_scope = k;
            if (m_focus.window == 0 && changed && !press_on_stop) {
                if (const auto it = m_remembered.find(k); it != m_remembered.end() && still_focusable(k, it->second)) {
                    m_focus = {k, it->second};
                }
            }
        }
        const nk_hash window = scope(ui);
        const bool modal = window != 0 && window == ui.layer().top_modal_window();
        std::vector<const entry*> stops; // the scope's Tab stops, in order
        for (const entry& e : m_prev_order) {
            if (e.who.window == window && e.options.tab_stop) {
                stops.push_back(&e);
            }
        }

        // A modal takes the focus: where it was last, else its first Tab stop
        if (modal && m_focus.window != window && !stops.empty()) {
            // (only if still a stop: the widget may have been disabled since)
            const auto it = m_remembered.find(window);
            const bool still = it != m_remembered.end() && still_focusable(window, it->second);
            m_focus = still ? target{window, it->second} : stops.front()->who;
        }

        // Held as of the scope now settled (a press or an activation this frame may have moved it)
        const struct nk_window* scope_window = shown_window(ui.native(), window);
        m_held_window = scope_window != nullptr && open_popup_of(scope_window) != nullptr ? window : 0;
        if (held(window)) {
            return; // held: neither Tab nor mnemonics (§17.8)
        }

        // Tab and Shift+Tab (Ctrl+Tab belongs to tab bars)
        for (press& p : m_presses) {
            if (p.used || p.k != key::tab || p.mods.ctrl || p.mods.alt || stops.empty()) {
                continue;
            }
            p.used = true;
            const auto at = std::ranges::find_if(stops, [&](const entry* e) { return e->who == m_focus; });
            const std::size_t n = stops.size();
            std::size_t next = 0;
            if (at == stops.end()) {
                // The focus isn't a stop (a widget disabled since): the stop after it in order (before it with Shift),
                // else the first (the last)
                next = p.mods.shift ? n - 1 : 0;
                const auto here = std::ranges::find_if(m_prev_order, [&](const entry& e) { return e.who == m_focus; });
                if (here != m_prev_order.end()) {
                    const entry* const mine = &*here;
                    if (p.mods.shift) {
                        for (std::size_t k = n; k > 0; --k) {
                            if (stops[k - 1] < mine) {
                                next = k - 1;
                                break;
                            }
                        }
                    } else {
                        for (std::size_t k = 0; k < n; ++k) {
                            if (stops[k] > mine) {
                                next = k;
                                break;
                            }
                        }
                    }
                }
            } else {
                const std::size_t i = static_cast<std::size_t>(at - stops.begin());
                next = p.mods.shift ? (i + n - 1) % n : (i + 1) % n;
            }
            m_focus = stops[next]->who;
        }

        // Mnemonics: Alt+letter; a plain letter too in a modal, unless the focus takes text
        const auto focused_entry = std::ranges::find_if(m_prev_order, [&](const entry& e) { return e.who == m_focus; });
        const bool focus_takes_text = focused_entry != m_prev_order.end() && focused_entry->options.takes_text;
        for (press& p : m_presses) {
            if (p.used || p.k != key::character || p.mods.ctrl) {
                continue;
            }
            if (!p.mods.alt && !(modal && !focus_takes_text)) {
                continue;
            }
            for (std::size_t i = 0; i < m_prev_order.size(); ++i) {
                const entry& e = m_prev_order[i];
                if (e.who.window != window || e.options.mnemonic == 0 || e.options.mnemonic != p.ch) {
                    continue;
                }
                p.used = true;
                switch (e.options.action) {
                    case mnemonic_action::press:
                        m_focus = e.who;
                        m_mnemonic = e.who;
                        break;
                    case mnemonic_action::focus: m_focus = e.who; break;
                    case mnemonic_action::focus_next:
                        for (std::size_t j = i + 1; j < m_prev_order.size(); ++j) {
                            if (m_prev_order[j].who.window == window && m_prev_order[j].options.tab_stop) {
                                m_focus = m_prev_order[j].who;
                                break;
                            }
                        }
                        break;
                    case mnemonic_action::none: break;
                }
                break;
            }
        }
    }

    void keyboard::focus(context& ui, nk_hash window, std::uint64_t id) {
        if (window == 0) {
            return;
        }
        popup_layer& layer = ui.layer();
        // While a modal or an application popup has the keyboard, another window's widget only becomes the one its
        // window returns to
        if (const nk_hash k = scope(ui);
            k != 0 && k != window && (k == layer.top_modal_window() || k == layer.keyboard_popup())) {
            m_remembered[window] = id;
            return;
        }
        if (m_focus.window != 0 && m_focus.window != window) {
            m_remembered[m_focus.window] = m_focus.id;
        }
        m_focus = {window, id};
        // (Nuklear's active window too, when another came up over this one since (§17.5): a window above that
        // overlaps it and would take a press. Not one Nuklear made active on mere hover, which never overlaps, nor
        // the popup layer's menus and lists, nor bars kept on top)
        nk_context* ctx = ui.native();
        const struct nk_window* active = ctx->active;
        while (active != nullptr && active->parent != nullptr) {
            active = active->parent;
        }
        bool nuklear_elsewhere = false;
        if (active != nullptr && active->name != window) {
            const struct nk_window* mine = nullptr;
            for (const struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == window) {
                    mine = w;
                } else if (mine != nullptr && (w->flags & (static_cast<nk_flags>(NK_WINDOW_HIDDEN) |
                                                           NK_WINDOW_NO_INPUT)) == 0 &&
                           ui.windows().activates(w->name) && !ui.windows().on_top(w->name) &&
                           NK_INTERSECT(mine->bounds.x, mine->bounds.y, mine->bounds.w, mine->bounds.h, w->bounds.x,
                                        w->bounds.y, w->bounds.w, w->bounds.h)) {
                    nuklear_elsewhere = true;
                }
            }
        }
        if ((m_key_window != window || nuklear_elsewhere) && !layer.modal_window(window) &&
            !layer.popup_window(window) && ui.windows().activates(window)) {
            // The window gets the keyboard and is activated, as a click on the widget does: the active framed
            // window, Nuklear's top window (which takes typing)
            m_key_window = window;
            if (ui.windows().find(window) != nullptr) {
                ui.windows().set_active(window);
            }
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == window && (w->flags & NK_WINDOW_HIDDEN) == 0) {
                    raise_window(ctx, w);
                    ctx->active = w;
                    // Its panels being built lose Nuklear's read-only mark too (nk_end copies the panel's flags back),
                    // unless its own popup is open (§17.6)
                    if (building_window(ctx) == w && open_popup_of(w) == nullptr) {
                        w->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM); // (raise_window skips a window on top)
                        for (struct nk_panel* p = ctx->current->layout; p != nullptr; p = p->parent) {
                            p->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM);
                        }
                    }
                    break;
                }
            }
        }
    }

    focus_result keyboard::add(nk_hash window, std::uint64_t id, struct nk_rect bounds, const focus_options& options,
                               bool clicked, bool disabled) {
        const target who{window, id};
        if (disabled) {
            focus_options o = options;
            o.mnemonic = 0;
            o.tab_stop = false;
            o.click = false;
            o.push_button = false;
            m_order.push_back({who, bounds, o});
            return {};
        }
        m_order.push_back({who, bounds, options});
        if (clicked && options.click) {
            m_focus = who;
        }
        focus_result r;
        r.focused = m_focus == who && !held(window); // (held: not reported, still where it is: §17.8)
        r.gained = r.focused && !(m_frame_start_focus == who);
        r.mnemonic = m_mnemonic == who;
        if (r.focused) {
            m_remembered[window] = id;
        }
        return r;
    }

    // =========================================================================================================
    // Public functions
    // =========================================================================================================

    namespace {
        [[nodiscard]] nk_hash root_window(const nk_context* ctx) {
            const struct nk_window* w = ctx->current;
            while (w != nullptr && w->parent != nullptr) {
                w = w->parent;
            }
            return w != nullptr ? w->name : 0;
        }

        [[nodiscard]] float width_of(const struct nk_user_font* font, std::string_view s) {
            if (font == nullptr || s.empty()) {
                return 0;
            }
            return font->width(font->userdata, font->height, s.data(), static_cast<int>(s.size()));
        }

        /// The length of the UTF-8 sequence that starts with `lead` (a marked letter may be any character)
        [[nodiscard]] std::size_t utf8_length(char lead) noexcept {
            const auto b = static_cast<unsigned char>(lead);
            return b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        }

        /// Where the marked letter is in the text without marks, and how wide the text is up to it and the letter
        struct mark {
            float before{0};
            float width{0};
            bool any{false};
            std::size_t at{0}; ///< the marked letter's byte in the text without marks
        };

        [[nodiscard]] mark mark_of(const struct nk_user_font* font, std::string_view text) {
            std::string plain;
            std::size_t at = std::string::npos;
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '&' && i + 1 < text.size()) {
                    ++i;
                    if (text[i] != '&' && at == std::string::npos) {
                        at = plain.size();
                    }
                }
                plain.push_back(text[i]);
            }
            if (at == std::string::npos) {
                return {};
            }
            return {width_of(font, std::string_view(plain).substr(0, at)),
                    width_of(font, std::string_view(plain).substr(at, utf8_length(plain[at]))), true, at};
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
                width = width_of(font, text.substr(0, len));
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
                    const mark here{width_of(font, plain.substr(done, m.at - done)), m.width, true, m.at};
                    underline(c, here, std::trunc(b.x + pad.x), std::trunc(line_y + pad.y), font->height, color);
                    return;
                }
                done += n;
                line_y += font->height + 2 * pad.y;
            }
        }

        /// The mouse over `r`, as core's results report it: in the window's visible part, not under another window
        /// (a menu, a drop-down list, a window above); `active`, a press that began on it still held. Nothing when
        /// `off` (a disabled control)
        [[nodiscard]] nkx::widget_result observed(const context& ui, struct nk_rect r, bool off) {
            const nk_context* ctx = ui.native();
            nkx::widget_result o;
            o.bounds = r;
            if (off || ctx->current == nullptr || ctx->current->layout == nullptr) {
                return o;
            }
            const struct nk_input* in = &ctx->input;
            const bool now = hits(ctx, r, in->mouse.pos); // the toolkit's hit test (§16.1), now and a frame ago
            const bool before = hits(ctx, r, in->mouse.prev);
            o.hovered = now;
            o.active = now && nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_LEFT, r, nk_true) != 0;
            o.entered = now && !before;
            o.left = before && !now;
            return o;
        }

        /// A press on `r` this frame, by the toolkit's hit test (visible, not covered: §16.1)
        [[nodiscard]] bool pressed_in(context& ui, struct nk_rect r) {
            const auto in = nkx::input(ui);
            return in.pressed(nkx::mouse_button::left) && hits(ui.native(), r, in.mouse_position());
        }

        void ring(context& ui, struct nk_rect r) {
            ui.current_widget_painter().focus_ring(nkx::canvas(ui.ref()), r, ui.current_theme());
        }
    }

    bool take_enter(context& ui) {
        // Not for a control under its window's open Nuklear popup (§17.8)
        const nk_context* ctx = ui.native();
        const struct nk_window* root = building_window(ctx);
        const struct nk_window* popup = root != nullptr ? open_popup_of(root) : nullptr;
        if (popup != nullptr && ctx->current != popup) {
            return false;
        }
        if (ui.keys().fed()) {
            return ui.keys().take(key::enter);
        }
        return nk_input_is_key_pressed(&ui->input, NK_KEY_ENTER) != 0;
    }

    focus_result focusable(context& ui, std::uint64_t id, any_rect bounds_arg, const focus_options& options) {
        const struct nk_rect bounds = bounds_arg.value;
        // Disabled: registered in order, but no Tab stop, mnemonic, click focus or default button; focus left on it
        // isn't reported (docs/design/toolkit.md §15.3)
        const bool off = effectively_disabled(ui.native());
        return ui.keys().add(root_window(ui.native()), id, bounds, options, !off && pressed_in(ui, bounds), off);
    }

    std::uint64_t focus_id(std::string_view name) noexcept {
        return popup_layer::hash(name);
    }

    bool under_modal(const context& ui, const struct nk_window* root) noexcept {
        const nk_hash modal = ui.layer().top_modal_window();
        return modal != 0 && root != nullptr && root->name != modal && !ui.layer().popup_window(root->name);
    }

    void set_focus(context& ui, std::uint64_t id) {
        DEBUG_ENFORCE(ui.native()->current != nullptr && "nkx::ui::set_focus must be used inside a window");
        ui.keys().focus(ui, root_window(ui.native()), id);
    }

    namespace {
        /// The code point UTF-8 `s` starts with (0 for an incomplete or invalid sequence)
        [[nodiscard]] char32_t decode_utf8(std::string_view s) noexcept {
            if (s.empty()) {
                return 0;
            }
            const auto b = [&](std::size_t i) { return static_cast<char32_t>(static_cast<unsigned char>(s[i])); };
            const char32_t lead = b(0);
            const std::size_t n = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3
                                : (lead & 0xF8) == 0xF0 ? 4 : 0;
            if (n == 0 || s.size() < n) {
                return 0;
            }
            char32_t c = n == 1 ? lead : n == 2 ? (lead & 0x1F) : n == 3 ? (lead & 0x0F) : (lead & 0x07);
            for (std::size_t i = 1; i < n; ++i) {
                if ((b(i) & 0xC0) != 0x80) {
                    return 0;
                }
                c = (c << 6) | (b(i) & 0x3F);
            }
            return c;
        }

        /// The bytes UTF-8 takes for `c`
        [[nodiscard]] std::size_t utf8_size(char32_t c) noexcept {
            return c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        }
    }

    char32_t upper_case(char32_t c) noexcept {
        if (c >= U'a' && c <= U'z') {
            return c - 32;
        }
        if (c < 0xE0) {
            return c;
        }
        if (c <= 0xFE) { // Latin-1 (not ÷)
            return c == 0xF7 ? c : c - 32;
        }
        if (c == 0xFF) {
            return 0x178;
        }
        if (c == 0x131) { // dotless ı: I (İ is the dotted one's)
            return U'I';
        }
        if (c >= 0x100 && c <= 0x17E) { // Latin Extended-A: upper and lower in pairs
            const bool odd_upper = (c >= 0x139 && c <= 0x148) || c >= 0x179;
            const bool lower = odd_upper ? (c % 2 == 0) : (c % 2 == 1);
            return lower && c != 0x138 && c != 0x149 ? c - 1 : c;
        }
        if (c >= 0x3B1 && c <= 0x3CB) { // Greek (with dialytika: ϊ, ϋ)
            return c == 0x3C2 ? 0x3A3 : c - 32;
        }
        switch (c) { // Greek with tonos
            case 0x3AC: return 0x386;
            case 0x3AD: return 0x388;
            case 0x3AE: return 0x389;
            case 0x3AF: return 0x38A;
            case 0x3CC: return 0x38C;
            case 0x3CD: return 0x38E;
            case 0x3CE: return 0x38F;
            default: break;
        }
        if (c >= 0x430 && c <= 0x44F) { // Cyrillic
            return c - 32;
        }
        if (c >= 0x450 && c <= 0x45F) {
            return c - 80;
        }
        if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) {
            return c % 2 == 1 ? c - 1 : c;
        }
        if (c >= 0x4C1 && c <= 0x4CE) {
            return c % 2 == 0 ? c - 1 : c;
        }
        if (c == 0x4CF) { // palochka
            return 0x4C0;
        }
        return c;
    }

    char32_t mnemonic_of(std::string_view text) noexcept {
        for (std::size_t i = 0; i + 1 < text.size(); ++i) {
            if (text[i] == '&') {
                if (text[i + 1] == '&') {
                    ++i;
                    continue;
                }
                return upper_case(decode_utf8(text.substr(i + 1)));
            }
        }
        return 0;
    }

    std::string without_mnemonic(std::string_view text) {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '&' && i + 1 < text.size()) {
                ++i;
            }
            out.push_back(text[i]);
        }
        return out;
    }

    namespace {
        struct parsed_keys {
            key k{key::none};
            char32_t ch{0};
            modifiers mods{};
        };

        [[nodiscard]] parsed_keys parse(std::string_view keys) {
            parsed_keys out;
            while (!keys.empty()) {
                const std::size_t plus = keys.find('+', 1);
                std::string part(keys.substr(0, plus));
                keys = plus == std::string_view::npos ? std::string_view{} : keys.substr(plus + 1);
                std::string lower = part;
                std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (lower == "ctrl") out.mods.ctrl = true;
                else if (lower == "shift") out.mods.shift = true;
                else if (lower == "alt") out.mods.alt = true;
                else if (lower == "enter" || lower == "return") out.k = key::enter;
                else if (lower == "esc" || lower == "escape") out.k = key::escape;
                else if (lower == "tab") out.k = key::tab;
                else if (lower == "space") out.k = key::space;
                else if (lower == "del" || lower == "delete") out.k = key::del;
                else if (lower == "ins" || lower == "insert") out.k = key::insert;
                else if (lower == "backspace") out.k = key::backspace;
                else if (lower == "up") out.k = key::up;
                else if (lower == "down") out.k = key::down;
                else if (lower == "left") out.k = key::left;
                else if (lower == "right") out.k = key::right;
                else if (lower == "home") out.k = key::home;
                else if (lower == "end") out.k = key::end;
                else if (lower == "pgup" || lower == "pageup") out.k = key::page_up;
                else if (lower == "pgdn" || lower == "pagedown") out.k = key::page_down;
                else if (lower.size() >= 2 && lower[0] == 'f' && std::isdigit(static_cast<unsigned char>(lower[1]))) {
                    const int n = std::atoi(lower.c_str() + 1);
                    if (n >= 1 && n <= 12) {
                        out.k = static_cast<key>(static_cast<int>(key::f1) + n - 1);
                    }
                } else if (const char32_t c = decode_utf8(part); c != 0 && utf8_size(c) == part.size()) {
                    out.k = key::character; // one character, in any script
                    out.ch = upper_case(c);
                }
            }
            return out;
        }
    }

    bool shortcut(context& ui, std::string_view keys) {
        const parsed_keys p = parse(keys);
        return p.k != key::none && ui.keys().take(p.k, p.mods, p.ch);
    }

    bool take_key(context& ui, key k, modifiers mods, char32_t ch) {
        return ui.keys().take(k, mods, ch);
    }

    std::optional<key_press> next_key(context& ui) {
        for (keyboard::press& p : ui.keys().presses()) {
            if (!p.used && p.k != key::shift && p.k != key::ctrl && p.k != key::alt) {
                p.used = true;
                return key_press{p.k, p.mods, p.ch, p.latin};
            }
        }
        return std::nullopt;
    }

    bool take_char(context& ui, char32_t ch) {
        ch = upper_case(ch);
        for (keyboard::press& p : ui.keys().presses()) {
            if (!p.used && p.k == key::character && p.ch == ch && !p.mods.ctrl && !p.mods.alt) {
                p.used = true;
                return true;
            }
        }
        return false;
    }

    // =========================================================================================================
    // Focusable controls
    // =========================================================================================================

    // ---------------------------------------------------------------------------------------- control painter

    control_painter::~control_painter() = default;
    void control_painter::button(const nkx::canvas&, const control_view&) const {}
    void control_painter::check_box(const nkx::canvas&, const control_view&) const {}
    void control_painter::radio_button(const nkx::canvas&, const control_view&) const {}
    void control_painter::label(const nkx::canvas&, const control_view&, const label_options&) const {}
    void control_painter::edit_style(struct nk_style_edit&) const {}
    void control_painter::edit_frame(const nkx::canvas&, const control_view&) const {}

    float control_painter::combo_height(const struct nk_user_font* font) const {
        return (font != nullptr ? font->height : 13.0f) + 8;
    }

    float control_painter::drop_row_height(const struct nk_user_font* font) const {
        return (font != nullptr ? font->height : 13.0f) + 4;
    }

    void control_painter::combo_box(const nkx::canvas& c, const control_view& v, const struct nk_style& style) const {
        // Nuklear's combo colors: the box, the chosen item, a triangle on the right
        const struct nk_style_combo& s = style.combo;
        const struct nk_color fill = s.normal.type == NK_STYLE_ITEM_COLOR ? s.normal.data.color : nk_rgb(60, 60, 60);
        c.fill_rect(v.bounds, fill, {.thickness = 1, .rounding = s.rounding});
        c.stroke_rect(v.bounds, v.focused ? style.text.color : s.border_color, {.thickness = 1, .rounding = s.rounding});
        const float h = v.bounds.h;
        const float arrow = std::floor(h / 3);
        const float ax = v.bounds.x + v.bounds.w - h / 2 - arrow / 2;
        const float ay = v.bounds.y + (h - arrow / 2) / 2;
        // The label's color: Nuklear's default style leaves symbol_normal unset (transparent)
        c.fill_triangle(nk_vec2(ax, ay), nk_vec2(ax + arrow, ay), nk_vec2(ax + arrow / 2, ay + arrow / 2),
                        s.label_normal);
        if (v.font != nullptr && !v.text.empty()) {
            const struct nk_rect text = nk_rect(v.bounds.x + s.content_padding.x, v.bounds.y,
                                                v.bounds.w - s.content_padding.x - h, h);
            c.text({.font = v.font}, nk_rect(text.x, text.y + (h - v.font->height) / 2, text.w, v.font->height),
                   s.label_normal, v.text);
        }
    }

    struct nk_rect control_painter::edit_combo_field(struct nk_rect box) const {
        return nk_rect(box.x, box.y, std::max(0.0f, box.w - box.h), box.h);
    }

    void control_painter::edit_combo(const nkx::canvas& c, const control_view& v, const struct nk_style& style) const {
        // Nuklear's combo colors: a frame round the field and the button, a triangle in the button
        const struct nk_style_combo& s = style.combo;
        c.stroke_rect(v.bounds, v.focused ? style.text.color : s.border_color, {.thickness = 1, .rounding = s.rounding});
        const float h = v.bounds.h;
        const float arrow = std::floor(h / 3);
        const float ax = v.bounds.x + v.bounds.w - h / 2 - arrow / 2;
        const float ay = v.bounds.y + (h - arrow / 2) / 2;
        c.fill_triangle(nk_vec2(ax, ay), nk_vec2(ax + arrow, ay), nk_vec2(ax + arrow / 2, ay + arrow / 2),
                        s.label_normal);
    }

    void control_painter::drop_list(const nkx::canvas& c, const drop_list_view& v, const struct nk_style& style) const {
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

    void set_control_painter(context& ui, const control_painter* painter) {
        ui.set_control_painter(painter);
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
        const std::string text = without_mnemonic(label);
        // Disabled by its options: core's scope, which nests (never Nuklear's raw end: it would end an enclosing one)
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_button saved = ctx->style.button;
        if (custom) {
            hide(ctx->style.button);
        }
        const auto r = nkx::button(ui, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.button = saved;

        const nk_hash window = root_window(ctx);
        const focus_result f = focusable(ui, focus_id(options.identity.empty() ? label : options.identity), r.bounds,
                                         {.mnemonic = mnemonic_of(label), .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = true,
                                          .click = options.focus_on_click});
        bool pressed = static_cast<bool>(r) && !off;
        if (f.focused && (ui.keys().take(key::space) || take_enter(ui))) {
            pressed = true;
        }
        pressed = pressed || f.mnemonic;
        // Windows' rule: a focused push button is the default one; else the dialog's default button is
        const bool is_default = f.focused || (options.is_default && !ui.keys().button_focused(window));
        if (custom) {
            painter.button(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                   .pressed = r.active, .focused = f.focused,
                                                   .disabled = off, .is_default = is_default && !off,
                                                   .checked = false, .font = ctx->style.font});
            return nkx::button_result{pressed, r.hovered, r.active, r.entered, r.left, r.bounds};
        }
        const struct nk_user_font* font = ctx->style.font;
        const float fh = font != nullptr ? font->height : 0;
        const nkx::canvas c(ui.ref());
        const float tw = width_of(font, text);
        const float tx = r.bounds.x + std::floor((r.bounds.w - tw) / 2);
        const float ty = r.bounds.y + std::floor((r.bounds.h - fh) / 2);
        underline(c, mark_of(font, label), tx, ty, fh, ctx->style.button.text_normal);
        if (f.focused) {
            ring(ui, nk_rect(r.bounds.x + 3, r.bounds.y + 3, r.bounds.w - 6, r.bounds.h - 6));
        }
        return nkx::button_result{pressed, r.hovered, r.active, r.entered, r.left, r.bounds};
    }

    namespace {
        /// Underline and focus ring for a toggle's label (Nuklear puts it right of a box the font's height wide)
        void toggle_extras(context& ui, std::string_view label, struct nk_rect bounds, float spacing, bool focused) {
            const struct nk_user_font* font = ui->style.font;
            const float fh = font != nullptr ? font->height : 0;
            const float x = bounds.x + fh + spacing;
            const float y = bounds.y + std::floor((bounds.h - fh) / 2);
            const nkx::canvas c(ui.ref());
            underline(c, mark_of(font, label), x, y, fh, ui->style.text.color);
            if (focused) {
                ring(ui, nk_rect(x - 2, y - 1, width_of(font, without_mnemonic(label)) + 4, fh + 2));
            }
        }
    }

    nkx::widget_result checkbox(context& ui, std::string_view label, bool& value, const button_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const bool custom = painter.draws_controls();
        const std::string text = without_mnemonic(label);
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_toggle saved = ctx->style.checkbox;
        if (custom) {
            hide(ctx->style.checkbox);
        }
        const auto r = nkx::checkbox(ui, value, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.checkbox = saved;
        bool changed = r.changed;
        const focus_result f = focusable(ui, focus_id(options.identity.empty() ? label : options.identity), r.bounds,
                                         {.mnemonic = mnemonic_of(label), .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = false,
                                          .click = options.focus_on_click});
        if ((f.focused && ui.keys().take(key::space)) || f.mnemonic) {
            value = !value;
            changed = true;
        }
        if (custom) {
            painter.check_box(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                      .pressed = r.active, .focused = f.focused, .disabled = off,
                                                      .is_default = false, .checked = value,
                                                      .font = ctx->style.font});
        } else {
            toggle_extras(ui, label, r.bounds, ctx->style.checkbox.spacing, f.focused);
        }
        return nkx::widget_result{changed, r.hovered, r.active, r.entered, r.left, r.bounds};
    }

    nkx::widget_result radio(context& ui, std::string_view label, int& selected, int value,
                             const button_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const bool custom = painter.draws_controls();
        const std::string text = without_mnemonic(label);
        const int before = selected;
        const nkx::disabled scope(ui, options.disabled);
        const bool off = effectively_disabled(ctx);
        const struct nk_style_toggle saved = ctx->style.option;
        if (custom) {
            hide(ctx->style.option);
        }
        const auto r = nkx::radio(ui, selected, value, custom ? std::string_view(" ") : std::string_view(text));
        ctx->style.option = saved;
        const focus_result f = focusable(ui, focus_id(options.identity.empty() ? label : options.identity), r.bounds,
                                         {.mnemonic = mnemonic_of(label), .action = mnemonic_action::press,
                                          .takes_text = false, .tab_stop = options.tab_stop, .push_button = false,
                                          .click = options.focus_on_click});
        if ((f.focused && ui.keys().take(key::space)) || f.mnemonic) {
            selected = value;
        }
        if (custom) {
            painter.radio_button(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = label, .hovered = r.hovered,
                                                         .pressed = r.active, .focused = f.focused, .disabled = off,
                                                         .is_default = false, .checked = selected == value,
                                                         .font = ctx->style.font});
        } else {
            toggle_extras(ui, label, r.bounds, ctx->style.option.spacing, f.focused);
        }
        return nkx::widget_result{before != selected, r.hovered, r.active, r.entered, r.left, r.bounds};
    }

    namespace {
        /// A text field's own state: Nuklear's field had the keyboard last frame
        [[nodiscard]] bool& edit_was_active(context& ui, std::uint64_t id) {
            return ui.state<bool>(nkx::ui::id{id ^ 0x5EED5EEDull});
        }

        /// edit(), as a Tab stop or not
        nkx::edit_result edit_field(context& ui, std::string_view name, std::string& text,
                                    const nkx::edit_options& options, bool tab_stop) {
            nk_context* ctx = ui.native();
            const control_painter& painter = ui.current_control_painter();
            const nk_hash window = root_window(ctx);
            const std::uint64_t id = focus_id(name);
            bool& was_active = edit_was_active(ui, id);
            nkx::edit_options o = options;
            // Held under its window's open core popup, Nuklear's field keeps its state (caret, selection) for after
            const bool held = ui.keys().held(window);
            const bool want = !effectively_disabled(ctx) && ui.keys().focused(window, id);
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
                auto& e = ctx->current->edit;
                if (!options.focus) {
                    e.sel_start = 0;
                    e.sel_end = glyphs;
                    e.cursor = glyphs;
                } else {
                    e.sel_start = std::clamp(e.sel_start, 0, glyphs);
                    e.sel_end = std::clamp(e.sel_end, 0, glyphs);
                    e.cursor = std::clamp(e.cursor, 0, glyphs);
                }
            }
            const struct nk_style_edit saved = ctx->style.edit;
            painter.edit_style(ctx->style.edit);
            nkx::edit_result r = nkx::edit(ui, o, text);
            ctx->style.edit = saved;
            const focus_result f = focusable(ui, id, r.bounds,
                                             {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = true,
                                              .tab_stop = tab_stop, .push_button = false});
            if (r.focus_gained) {
                ui.keys().focus(ui, window, id);
            }
            if (!held && !f.focused && !r.focus_gained && r.focused) {
                nkx::edit_unfocus(ui); // the focus went elsewhere: Nuklear's field lets the keyboard go
            }
            if (!held) {
                was_active = r.focused && (f.focused || r.focus_gained);
            }
            painter.edit_frame(nkx::canvas(ui.ref()), {.bounds = r.bounds, .text = {}, .hovered = r.hovered,
                                                       .pressed = false, .focused = f.focused,
                                                       .disabled = effectively_disabled(ctx), .is_default = false,
                                                       .checked = false, .font = ctx->style.font});
            return r;
        }
    }

    nkx::edit_result edit(context& ui, std::string_view name, std::string& text, const nkx::edit_options& options) {
        return edit_field(ui, name, text, options, true);
    }

    nkx::widget_result combo_box(context& ui, std::string_view name, string_list items, int& selected,
                   const combo_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const nk_hash window = root_window(ctx);
        const std::uint64_t id = focus_id(name);
        popup_layer& layer = ui.layer();
        const std::uint64_t list = popup_layer::mix(window, id);
        const struct nk_user_font* font = ctx->style.font;
        const int count = static_cast<int>(items.size());
        const bool off = effectively_disabled(ctx);

        struct nk_rect cell{};
        const bool visible = nk_widget(&cell, ctx) != NK_WIDGET_INVALID; // scrolled out: no press
        const struct nk_rect box = nk_rect(cell.x, cell.y, cell.w, std::min(cell.h, painter.combo_height(font)));
        const focus_result f = focusable(ui, id, box,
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
        if (const auto chosen = layer.take_dropdown_choice(list); chosen && !off) {
            choose(*chosen);
        }
        if (off && layer.dropdown_open(list)) {
            layer.close_dropdown(); // disabled while down: it goes up, unchosen
        }

        // The mouse: a press on the box drops the list down, or takes it up
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (!off && visible && in.pressed(nkx::mouse_button::left) && hits(ctx, box, p)) {
            if (layer.dropdown_open(list)) {
                layer.close_dropdown();
            } else if (count > 0) {
                layer.open_dropdown(list, selected, true);
            }
        }

        // The keys, focused: Up, Down, Home, End choose in the box; Alt+Down or F4 drop the list down; down, they
        // move in it, Enter (or Alt+Up, F4) chooses
        if (f.focused) {
            if (layer.dropdown_open(list)) {
                if (take_key(ui, key::up)) layer.dropdown_step(list, -1);
                if (take_key(ui, key::down)) layer.dropdown_step(list, 1);
                if (take_key(ui, key::page_up)) layer.dropdown_step(list, -options.visible_rows);
                if (take_key(ui, key::page_down)) layer.dropdown_step(list, options.visible_rows);
                if (take_key(ui, key::enter) || take_key(ui, key::up, {.alt = true}) || take_key(ui, key::f4)) {
                    layer.dropdown_choose(list);
                    if (const auto chosen = layer.take_dropdown_choice(list)) {
                        choose(*chosen);
                    }
                }
            } else {
                if (take_key(ui, key::up)) choose(selected - 1);
                if (take_key(ui, key::down)) choose(selected + 1);
                if (take_key(ui, key::home)) choose(0);
                if (take_key(ui, key::end)) choose(count - 1);
                if ((take_key(ui, key::down, {.alt = true}) || take_key(ui, key::f4)) && count > 0) {
                    layer.open_dropdown(list, selected, false);
                }
            }
        }
        const bool open = layer.dropdown_open(list);
        if (open) {
            layer.declare_dropdown(list,
                                   {.anchor = box, .items = items, .row_height = painter.drop_row_height(font),
                                    .rows = options.visible_rows, .font = font},
                                   ui.viewport());
        }
        const std::string_view shown =
            selected >= 0 && selected < count ? items[static_cast<std::size_t>(selected)] : std::string_view{};
        painter.combo_box(nkx::canvas(ui.ref()),
                          {.bounds = box, .text = shown, .hovered = !off && hits(ctx, box, in.mouse_position()), .pressed = open,
                           .focused = f.focused, .disabled = off, .is_default = false, .checked = false,
                           .font = font},
                          ctx->style);
        nkx::widget_result result = observed(ui, box, off);
        result.changed = changed;
        return result;
    }

    nkx::widget_result edit_combo(context& ui, std::string_view name, string_list items, std::string& text,
                                  const combo_options& options) {
        nk_context* ctx = ui.native();
        const control_painter& painter = ui.current_control_painter();
        const nk_hash window = root_window(ctx);
        const std::uint64_t id = focus_id(name);
        popup_layer& layer = ui.layer();
        const std::uint64_t list = popup_layer::mix(window, id);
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
            edit_was_active(ui, id) = false; // the field focused anew: its text selected
            ui.keys().focus(ui, window, id);
        };
        const bool off = effectively_disabled(ctx);
        if (const auto chosen = layer.take_dropdown_choice(list); chosen && !off) {
            take(*chosen);
        }
        if (off && layer.dropdown_open(list)) {
            layer.close_dropdown(); // disabled while down: it goes up, unchosen
        }
        const bool focused = !off && ui.keys().focused(window, id);

        // The keys, focused: Alt+Down or F4 drop the list down; down, they move in it, Enter (or Alt+Up, F4)
        // chooses; up, Up and Down step through the items into the text. An arrow taken here doesn't reach
        // Nuklear's field (it would move the cursor, undoing the selection)
        bool arrows = false;
        if (focused) {
            if (layer.dropdown_open(list)) {
                if (take_key(ui, key::up)) { layer.dropdown_step(list, -1); arrows = true; }
                if (take_key(ui, key::down)) { layer.dropdown_step(list, 1); arrows = true; }
                if (take_key(ui, key::page_up)) layer.dropdown_step(list, -options.visible_rows);
                if (take_key(ui, key::page_down)) layer.dropdown_step(list, options.visible_rows);
                const bool alt_up = take_key(ui, key::up, {.alt = true});
                arrows = arrows || alt_up;
                if (take_key(ui, key::enter) || alt_up || take_key(ui, key::f4)) {
                    layer.dropdown_choose(list);
                    if (const auto chosen = layer.take_dropdown_choice(list)) {
                        take(*chosen);
                    }
                }
            } else {
                const int at = match();
                if (take_key(ui, key::up) && count > 0) { take(at < 0 ? 0 : std::max(0, at - 1)); arrows = true; }
                if (take_key(ui, key::down) && count > 0) { take(at < 0 ? 0 : std::min(count - 1, at + 1)); arrows = true; }
                const bool alt_down = take_key(ui, key::down, {.alt = true});
                arrows = arrows || alt_down;
                if ((alt_down || take_key(ui, key::f4)) && count > 0) {
                    layer.open_dropdown(list, match(), false);
                }
            }
        }
        if (arrows) {
            for (const nk_keys k : {NK_KEY_UP, NK_KEY_DOWN}) {
                ctx->input.keyboard.keys[k].down = nk_false;
                ctx->input.keyboard.keys[k].clicked = 0;
            }
        }

        // The cell: a group holding the text field where the painter puts it (the rest is the button)
        const struct nk_rect cell = nk_widget_bounds(ctx);
        const struct nk_rect box = nk_rect(cell.x, cell.y, cell.w, std::min(cell.h, painter.combo_height(font)));
        const struct nk_rect field = painter.edit_combo_field(box);
        const struct nk_rect button = nk_rect(field.x + field.w, box.y, box.x + box.w - (field.x + field.w), box.h);
        nk_style_push_vec2(ctx, &ctx->style.window.group_padding, nk_vec2(0, 0));
        nk_style_push_float(ctx, &ctx->style.window.group_border, 0.0f);
        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_hide());
        const std::string group = "##nkx.edit_combo." + std::string(name);
        if (nk_group_begin(ctx, group.c_str(), NK_WINDOW_NO_SCROLLBAR) != 0) {
            nk_layout_space_begin(ctx, NK_STATIC, field.h, 1);
            nk_layout_space_push(ctx, nk_rect(field.x - cell.x, field.y - cell.y, field.w, field.h));
            changed = edit_field(ui, name, text, {}, options.tab_stop).changed || changed;
            nk_layout_space_end(ctx);
            nk_group_end(ctx);
        }
        nk_style_pop_style_item(ctx);
        nk_style_pop_float(ctx);
        nk_style_pop_vec2(ctx);

        // The mouse: a press on the button drops the list down, or takes it up, and focuses the field
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (!off && in.pressed(nkx::mouse_button::left) && hits(ctx, button, p)) {
            if (layer.dropdown_open(list)) {
                layer.close_dropdown();
            } else if (count > 0) {
                layer.open_dropdown(list, match(), true);
            }
            if (!ui.keys().focused(window, id)) {
                ui.keys().focus(ui, window, id);
            }
        }
        const bool open = layer.dropdown_open(list);
        if (open) {
            layer.declare_dropdown(list,
                                   {.anchor = box, .items = items, .row_height = painter.drop_row_height(font),
                                    .rows = options.visible_rows, .font = font},
                                   ui.viewport());
        }
        painter.edit_combo(nkx::canvas(ui.ref()),
                           {.bounds = box, .text = text, .hovered = !off && hits(ctx, button, in.mouse_position()), .pressed = open,
                            .focused = !off && ui.keys().focused(window, id), .disabled = off, .is_default = false,
                            .checked = false, .font = font},
                           ctx->style);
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
                                                  .checked = false, .font = ctx->style.font},
                          options);
        } else {
            // Aligned as asked (a wrapped label stays left: core's label_wrap, as Nuklear's, has no alignment)
            const std::string plain = without_mnemonic(text);
            const struct nk_user_font* font = ui->style.font;
            const struct nk_vec2 pad = ui->style.text.padding;
            if (options.wrap) {
                bounds = nkx::label_wrap(ui, plain).bounds;
                underline_wrapped(nkx::canvas(ui.ref()), font, plain, mark_of(font, text), bounds, pad,
                                  ui->style.text.color);
            } else {
                bounds = nkx::label(ui, {.align = options.align.as_align()}, plain).bounds;
                const float fh = font != nullptr ? font->height : 0;
                const nk_flags a = options.align;
                // Where Nuklear draws the text (nk_widget_text: its width counts the padding twice, a centred or
                // right text twice more; never left of the padding; left tested first), at the whole pixel it
                // draws at
                const float w = width_of(font, plain);
                float x = bounds.x + pad.x;
                if ((a & NK_TEXT_ALIGN_LEFT) == 0 && (a & NK_TEXT_ALIGN_CENTERED) != 0) {
                    x = std::max(bounds.x + pad.x, bounds.x + pad.x + (bounds.w - w - 6 * pad.x) / 2);
                } else if ((a & NK_TEXT_ALIGN_LEFT) == 0 && (a & NK_TEXT_ALIGN_RIGHT) != 0) {
                    x = std::max(bounds.x + pad.x, bounds.x + bounds.w - w - 4 * pad.x);
                }
                float y = bounds.y + bounds.h / 2 - fh / 2;
                if ((a & NK_TEXT_ALIGN_TOP) != 0) {
                    y = bounds.y + pad.y;
                } else if ((a & NK_TEXT_ALIGN_BOTTOM) != 0) {
                    y = bounds.y + bounds.h - fh;
                }
                underline(nkx::canvas(ui.ref()), mark_of(font, text), std::trunc(x), std::trunc(y), fh,
                          ui->style.text.color);
            }
        }
        (void)focusable(ui, focus_id(text), bounds,
                        {.mnemonic = mnemonic_of(text), .action = mnemonic_action::focus_next, .takes_text = false,
                         .tab_stop = false, .push_button = false, .click = false});
        const nkx::widget_result o = observed(ui, bounds, false); // a disabled label still reports hover, as core's
        return nkx::display_result{bounds, o.hovered, o.entered, o.left};
    }
}
