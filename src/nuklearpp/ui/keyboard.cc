/**
 * @file keyboard.cc
 * @brief The toolkit's keyboard: presses, focus, Tab order, mnemonics, holding, shortcuts and keys (the controls are in
 * controls.cc, text utilities in text.cc)
 */

#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/menu.hh>

#include <nuklearpp/detail/edit_focus.hh>
#include <nuklearpp/detail/property_state.hh>
#include <nuklearpp/input.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <vector>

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
        m_queue.push_back({k, upper_case(ch), mods, false, upper_case(latin)}); // (F10: the menu key)
    }

    void keyboard::begin_frame() {
        m_presses = std::move(m_queue);
        m_queue.clear();
        m_frame_start_focus = m_focus;
        m_mnemonic = {};
        m_text_focus.reset();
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

    bool has_keyboard(context& ui) {
        const nk_hash me = logical_window(ui);
        return me != 0 && internal::keyboard_of(ui).scope(ui) == me && !any_menu_open(ui);
    }

    std::string keys::text() const {
        std::string out;
        if (mods.ctrl) out += "Ctrl+";
        if (mods.shift) out += "Shift+";
        if (mods.alt) out += "Alt+";
        switch (k) {
            case key::enter: out += "Enter"; break;
            case key::escape: out += "Esc"; break;
            case key::tab: out += "Tab"; break;
            case key::space: out += "Space"; break;
            case key::backspace: out += "Backspace"; break;
            case key::del: out += "Del"; break;
            case key::insert: out += "Ins"; break;
            case key::up: out += "Up"; break;
            case key::down: out += "Down"; break;
            case key::left: out += "Left"; break;
            case key::right: out += "Right"; break;
            case key::home: out += "Home"; break;
            case key::end: out += "End"; break;
            case key::page_up: out += "PgUp"; break;
            case key::page_down: out += "PgDn"; break;
            case key::character: {
                // UTF-8
                const char32_t c = ch;
                if (c < 0x80) {
                    out += static_cast<char>(c);
                } else if (c < 0x800) {
                    out += static_cast<char>(0xC0 | (c >> 6));
                    out += static_cast<char>(0x80 | (c & 0x3F));
                } else if (c < 0x10000) {
                    out += static_cast<char>(0xE0 | (c >> 12));
                    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (c & 0x3F));
                } else {
                    out += static_cast<char>(0xF0 | (c >> 18));
                    out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
                    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (c & 0x3F));
                }
                break;
            }
            default:
                if (k >= key::f1 && k <= key::f12) {
                    out += "F" + std::to_string(static_cast<int>(k) - static_cast<int>(key::f1) + 1);
                }
                break;
        }
        return out;
    }

    bool has_keyboard(context& ui, std::string_view name) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        if (w == nullptr || internal::keyboard_of(ui).native_scope(ui) != w->name || any_menu_open(ui)) {
            return false;
        }
        // (an icon on the desktop has no keys of its own: its system menu's, Alt+F4, the toolkit takes)
        const window_tracker::record* r = internal::windows(ui).find(w->name);
        return r == nullptr || !r->iconic;
    }

    bool has_focus(context& ui, id ident) {
        return ui.native()->current != nullptr &&
               internal::keyboard_of(ui).focused(logical_window(ui), focus_key(ui, ident));
    }

    bool any_modal_open(const context& ui) {
        return internal::layer(ui).any_modal();
    }

    nk_hash keyboard::scope(context& ui) const {
        // The Nuklear window's active child, when it has an MDI area
        return internal::windows(ui).logical_of(native_scope(ui));
    }

    nk_hash keyboard::native_scope(context& ui) const {
        // An open application popup (the innermost; every open one is over the top modal), as Windows gives a
        // drop-down panel the keyboard; the window with the keyboard stays its owner, which gets it back when the
        // popup closes
        if (const nk_hash popup = internal::layer(ui).keyboard_popup(); popup != 0 && shown_window(ui.native(), popup) != nullptr) {
            return popup;
        }
        if (const nk_hash modal = internal::layer(ui).top_modal_window(); modal != 0) {
            return modal;
        }
        if (m_key_window != 0) {
            if (shown_window(ui.native(), m_key_window) != nullptr) {
                return m_key_window;
            }
            // Gone or hidden, until navigate picks the next: the active framed window, never the hovered one
            const nk_hash active = internal::windows(ui).active();
            return active != 0 && shown_window(ui.native(), active) != nullptr ? active : 0;
        }
        const struct nk_window* w = top_level(ui->active);
        return w != nullptr ? w->name : 0;
    }

    void keyboard::hold(context& ui) {
        // The window with the keyboard has its own Nuklear popup open (a core combo's list, nkx_popup): the window is
        // held. Its controls aren't focused (they take no keys), Tab, mnemonics, Enter and Ctrl+Tab skip it, its menu
        // bar isn't opened from the keyboard and Escape doesn't cancel it. Nothing is used up: an open menu, the
        // application's shortcuts and keys take theirs. The focus stays where it is
        const nk_hash k = scope(ui);
        const struct nk_window* w = shown_window(ui.native(), internal::windows(ui).native_of(k));
        m_held_window = w != nullptr && open_popup_of(w) != nullptr ? k : 0;
    }

    void keyboard::navigate(context& ui) {
        move_focus(ui);
        settle_core_keys(ui);
    }

    namespace {
        /// What holds Nuklear window `w`'s keys (a property's text field state names no field: the property tells)
        [[nodiscard]] std::pair<std::optional<nk_hash>, std::optional<nk_hash>> keys_of(const struct nk_window& w) {
            std::pair<std::optional<nk_hash>, std::optional<nk_hash>> r;
            if (w.edit.active != 0 && w.edit.name != nkx::detail::no_edit_field) {
                r.first = w.edit.name;
            }
            if (w.property.active != 0) {
                r.second = w.property.name;
            }
            return r;
        }
    }

    void keyboard::settle_core_keys(context& ui) {
        nk_context* ctx = ui.native();
        const window_tracker& tr = internal::windows(ui);
        const auto native_window = [&](nk_hash native) -> struct nk_window* {
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == native) {
                    return w;
                }
            }
            return nullptr;
        };
        // The toolkit's own fields and properties hold the keys while Nuklear's state holds them. A field, numbered
        // by its place, while its control is there too: one whose number another took over is still its own, as it
        // takes the keys back; one gone isn't, whatever has its number now. A property's name is in its hash: none
        // takes it over
        const auto registered = [&](const target& who) {
            return std::ranges::any_of(m_prev_order, [&](const entry& e) { return e.who == who; });
        };
        std::erase_if(m_owned, [&](auto& kv) {
            const struct nk_window* w = native_window(kv.first);
            if (w == nullptr) {
                return true;
            }
            owned_keys& owned = kv.second;
            const auto [field, property] = keys_of(*w);
            if (owned.field != field || !registered(owned.field_owner)) {
                owned.field.reset();
            }
            if (owned.property != property) {
                owned.property.reset();
            }
            return !owned.field && !owned.property;
        });
        std::erase_if(m_chosen_later, [&](const auto& kv) { return native_window(tr.native_of(kv.first)) == nullptr; });
        // A request focused the control, or one made for it while its window hadn't the keyboard (unless a core
        // widget took the window's keys since)
        bool chosen = m_focus.window != 0 && m_focus.id != no_control && m_chosen == m_focus;
        if (const auto later = m_chosen_later.find(m_focus.window); m_focus.window != 0 && later != m_chosen_later.end()) {
            const struct nk_window* w = native_window(tr.native_of(m_focus.window));
            const key_holder core = w != nullptr ? core_keys(*w) : key_holder{};
            const bool core_since = core != key_holder{} && core != later->second.core;
            chosen = chosen || (m_focus.id != no_control && later->second.id == m_focus.id && !core_since);
            m_chosen_later.erase(later);
        }
        m_chosen = {};
        if (m_focus.window == 0 || m_focus.id == no_control) {
            return;
        }
        struct nk_window* w = native_window(tr.native_of(m_focus.window));
        if (w == nullptr || tr.logical_of(w->name) != m_focus.window) {
            return; // (an MDI parent's own control while a child has the window's keys: no core widget's)
        }
        const key_holder core = core_keys(*w);
        if (core == key_holder{}) {
            return;
        }
        if (chosen) {
            // Focused by a request: the core widget lets the keys go, as a Windows field does when Tab leaves it (a
            // property typed into, its text committed)
            if (core.field) {
                w->edit.active = nk_false; // (as nk_edit_unfocus)
                w->edit.name = 0;
            }
            if (core.property) {
                nkx::detail::end_property(ctx, w);
            }
        } else {
            // The window's controls haven't the focus while a core widget has its keys: one restored to it (the
            // window active again, a modal or a popup over it closed, shown again) would take them back. The window
            // still remembers it, for when no core widget has them
            m_focus.id = no_control;
        }
    }

    bool keyboard::core_typing(context& ui, nk_hash window) const {
        const struct nk_window* w = shown_window(ui.native(), internal::windows(ui).native_of(window));
        return w != nullptr && core_has_keys(*w);
    }

    keyboard::key_holder keyboard::core_keys(const struct nk_window& w) const noexcept {
        const auto it = m_owned.find(w.name);
        const owned_keys owned = it != m_owned.end() ? it->second : owned_keys{};
        auto [field, property] = keys_of(w);
        if (field == owned.field) {
            field.reset();
        }
        if (property == owned.property) {
            property.reset();
        }
        return {field, property};
    }

    void keyboard::choose_later(context& ui, nk_hash window, std::uint64_t id) {
        const nk_hash native = internal::windows(ui).native_of(window);
        key_holder core;
        for (const struct nk_window* w = ui->begin; w != nullptr; w = w->next) {
            if (w->name == native) {
                core = core_keys(*w);
                break;
            }
        }
        m_chosen_later[window] = {id, core};
    }

    void keyboard::park_focus(context& ui) {
        if (m_focus.window == 0 || m_focus.id == no_control) {
            return;
        }
        m_remembered[m_focus.window] = m_focus.id;
        if (m_chosen == m_focus) {
            choose_later(ui, m_focus.window, m_focus.id); // (the request made before the focus left: not settled)
        }
    }

    void keyboard::move_focus(context& ui) {
        // A window Nuklear has freed (a closed dialog) loses its focus: opened again, it starts afresh
        // (a child window is alive and shown as its parent is)
        window_tracker& tr = internal::windows(ui);
        const auto alive = [&](nk_hash logical) {
            const nk_hash w = tr.native_of(logical);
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
        } else if (m_focus.window != 0 && shown_window(ui.native(), tr.native_of(m_focus.window)) == nullptr) {
            m_focus = {}; // a hidden window has no focus: shown again, it gets back the one it remembers
        }
        // A widget of `window` that could hold the focus last frame: a Tab stop or one a click focuses, not disabled
        // (a widget may have been disabled or gone since)
        const auto still_focusable = [&](nk_hash window, std::uint64_t id) {
            return std::ranges::any_of(m_prev_order, [&](const entry& e) {
                return e.who == target{window, id} && (e.options.tab_stop || e.options.focus_on_click);
            });
        };

        // The window the keyboard goes to changes on a press in another window and when the toolkit activates a
        // framed window (a new one, the taskbar's choice, the next one when the active one goes): the focus left
        // elsewhere is parked (its window remembers it). A press that lands on nothing that takes it changes nothing:
        // a bar that doesn't activate, an application popup, the popup layer's menus and lists, a window without
        // input, the desktop (a background window: the framed window stays active, so it keeps the keyboard). A left
        // or a right press counts, as in Windows; a click on a focusable widget focuses it when it registers
        nk_hash now = 0;            // the Nuklear window pressed or activated
        nk_hash now_logical = 0;    // and the logical window that gets the keyboard there
        bool press_on_stop = false; // a left press on a widget a click focuses: it takes the focus itself
        {
            const struct nk_mouse_button& left = ui->input.mouse.buttons[NK_BUTTON_LEFT];
            const struct nk_mouse_button& right = ui->input.mouse.buttons[NK_BUTTON_RIGHT];
            const bool left_press = left.clicked != 0 && left.down;
            if ((left_press || (right.clicked != 0 && right.down)) && !internal::windows(ui).press_eaten()) {
                const struct nk_vec2 p = ui->input.mouse.pos;
                const struct nk_window* top = window_at(ui.native(), p);
                if (top != nullptr &&
                    (top->flags & (static_cast<nk_flags>(NK_WINDOW_NO_INPUT) | NK_WINDOW_BACKGROUND)) == 0 &&
                    internal::windows(ui).activates(top->name) && !internal::layer(ui).popup_window(top->name)) {
                    now = top->name;
                    // A press on a child makes it the window's active one at once: the area applies it when it ends
                    // (not on the window's own open popup over it, nor under a modal: the area doesn't either)
                    const struct nk_window* own_popup = open_popup_of(top);
                    const bool on_popup = own_popup != nullptr && inside(own_popup->bounds, p);
                    const nk_hash child = tr.child_at(now, p);
                    if (child != 0 && !on_popup && !under_modal(ui, top)) {
                        hand_keyboard(ui, now, child);
                        tr.own_keys(now, false);
                    } else if (child == 0 && left_press && tr.active_child(now) != 0 &&
                               std::ranges::any_of(m_prev_order, [&](const entry& e) {
                                   return e.who.window == now && (e.options.tab_stop || e.options.focus_on_click) &&
                                          inside(e.bounds, p);
                               })) {
                        tr.own_keys(now, true); // a focusable control of its own, beside its area
                    }
                    now_logical = tr.logical_of(now);
                    press_on_stop = left_press && std::ranges::any_of(m_prev_order, [&](const entry& e) {
                        const struct nk_rect& b = e.bounds;
                        return e.who.window == now_logical && (e.options.tab_stop || e.options.focus_on_click) &&
                               p.x >= b.x &&
                               p.y >= b.y &&
                               p.x < b.x + b.w && p.y < b.y + b.h;
                    });
                }
            }
            if (const nk_hash active = internal::windows(ui).active(); active != m_seen_active) {
                m_seen_active = active;
                if (now == 0 && active != 0) {
                    now = active;
                }
            }
            if (now == 0 && m_key_window != 0 && shown_window(ui.native(), m_key_window) == nullptr) {
                // The window with the keyboard is gone or hidden: the active framed window, else the topmost that
                // would take a press (not the one under the mouse: Nuklear's active window follows hover)
                now = internal::windows(ui).active();
                if (now == 0 || shown_window(ui.native(), now) == nullptr) {
                    now = 0;
                    for (const struct nk_window* w = ui->begin; w != nullptr; w = w->next) {
                        if ((w->flags & (static_cast<nk_flags>(NK_WINDOW_HIDDEN) | NK_WINDOW_NO_INPUT |
                                         NK_WINDOW_BACKGROUND)) == 0 &&
                            internal::windows(ui).activates(w->name) && !internal::layer(ui).popup_window(w->name)) {
                            now = w->name;
                        }
                    }
                }
                m_key_window = now;
            }
            if (now != 0) {
                m_key_window = now;
                if (now_logical == 0) {
                    now_logical = tr.logical_of(now);
                }
                if (m_focus.window != 0 && m_focus.window != now_logical) {
                    park_focus(ui);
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
            if (k != m_last_scope && tr.native_of(k) == internal::layer(ui).keyboard_popup() && m_focus.window != 0 &&
                m_focus.window != k) {
                // An application popup took the keyboard: the focus left behind is parked (a modal takes it below)
                park_focus(ui);
                m_focus = {};
            }
            if (k != m_last_scope && m_focus.window != 0 && m_focus.window != k &&
                tr.native_of(m_focus.window) == tr.native_of(k)) {
                // Another child of the same window became the active one (Ctrl+F6, a command): the focus left in
                // the last one is parked (it remembers it), the new one gets its own back
                park_focus(ui);
                m_focus = {};
            }
            const bool changed = (m_frame_start_focus.window != 0 && m_focus.window == 0) || now != 0 || k != m_last_scope;
            if (k != m_last_scope || m_focus.window != 0) {
                m_restore_pending = 0;
            }
            m_last_scope = k;
            if (m_focus.window == 0 && (changed || k == m_restore_pending) && !press_on_stop) {
                if (const auto it = m_remembered.find(k); it != m_remembered.end()) {
                    const target who{k, it->second};
                    const bool absent = std::ranges::none_of(m_prev_order, [&](const entry& e) { return e.who == who; });
                    if (still_focusable(k, it->second)) {
                        m_focus = who;
                        m_restore_pending = 0;
                    } else if (absent) {
                        // Its widget wasn't there last frame (a child shown again, hidden till then): it gets it back
                        // once it is, while the keyboard stays there and nothing else took the focus (one there but
                        // disabled doesn't take it when enabled later)
                        m_restore_pending = k;
                    } else {
                        m_restore_pending = 0;
                    }
                }
            }
        }
        const nk_hash window = scope(ui);
        // (a modal's child has the modal's keys: its native window is the modal)
        const bool modal = window != 0 && tr.native_of(window) == internal::layer(ui).top_modal_window();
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
        const struct nk_window* scope_window = shown_window(ui.native(), tr.native_of(window)); // (as hold() asks)
        m_held_window = scope_window != nullptr && open_popup_of(scope_window) != nullptr ? window : 0;
        if (held(window)) {
            return; // held: neither Tab nor mnemonics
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
            m_chosen = m_focus;
        }

        // Mnemonics: Alt+letter; a plain letter too in a modal, unless the focus takes text
        const auto focused_entry = std::ranges::find_if(m_prev_order, [&](const entry& e) { return e.who == m_focus; });
        const bool focus_takes_text = (focused_entry != m_prev_order.end() && focused_entry->options.takes_text) ||
                                      core_typing(ui, window); // (a core field or property typed into)
        for (press& p : m_presses) {
            if (p.used || p.k != key::character || p.mods.ctrl) {
                continue;
            }
            // (a plain letter typed as a click goes on is the core widget's it lands on: a core field takes the keys
            // as it is pressed, a core property as it is let go, later this frame)
            if (!p.mods.alt && !(modal && !focus_takes_text && ui->input.mouse.buttons[NK_BUTTON_LEFT].clicked == 0)) {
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
                        m_chosen = e.who;
                        m_mnemonic = e.who;
                        break;
                    case mnemonic_action::focus:
                        m_focus = e.who;
                        m_chosen = e.who;
                        break;
                    case mnemonic_action::focus_next:
                        for (std::size_t j = i + 1; j < m_prev_order.size(); ++j) {
                            if (m_prev_order[j].who.window == window && m_prev_order[j].options.tab_stop) {
                                m_focus = m_prev_order[j].who;
                                m_chosen = m_focus;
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

    bool keyboard::core_has_keys(const struct nk_window& w) const noexcept {
        return core_keys(w) != key_holder{};
    }

    void keyboard::focus(context& ui, nk_hash window, std::uint64_t id) {
        if (window == 0) {
            return;
        }
        popup_layer& layer = internal::layer(ui);
        // `window` is a logical window (a child's key); what is Nuklear's or the tracker's is its native one
        const nk_hash native = internal::windows(ui).native_of(window);
        // While a modal or an application popup has the keyboard, another window's widget only becomes the one its
        // window returns to
        // (the scope's Nuklear window: a modal's or a popup's child has the keyboard as its window has)
        if (const nk_hash k = internal::windows(ui).native_of(scope(ui));
            k != 0 && k != native && (k == layer.top_modal_window() || k == layer.keyboard_popup())) {
            m_remembered[window] = id;
            choose_later(ui, window, id);
            return;
        }
        if (window == native && internal::windows(ui).logical_of(native) != native) {
            // The window's own control while a child of it has the keyboard: only what it returns to
            m_remembered[window] = id;
            choose_later(ui, window, id);
            return;
        }
        if (m_focus.window != 0 && m_focus.window != window) {
            park_focus(ui);
        }
        m_focus = {window, id};
        m_chosen = m_focus;
        if (native != window && internal::windows(ui).logical_of(native) != window) {
            // A widget of an inactive child (or of the active one while the window's own controls have the keyboard):
            // the child becomes the active one, with the keyboard
            internal::windows(ui).own_keys(native, false);
            hand_keyboard(ui, native, window);
            activate_building_child(ui, window);
        }
        // (Nuklear's active window too, when another came up over this one since: a window above that
        // overlaps it and would take a press. Not one Nuklear made active on mere hover, which never overlaps, nor
        // the popup layer's menus and lists, nor bars kept on top)
        nk_context* ctx = ui.native();
        const struct nk_window* active = top_level(ctx->active);
        bool nuklear_elsewhere = false;
        if (active != nullptr && active->name != native) {
            const struct nk_window* mine = nullptr;
            for (const struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == native) {
                    mine = w;
                } else if (mine != nullptr && (w->flags & (static_cast<nk_flags>(NK_WINDOW_HIDDEN) |
                                                           NK_WINDOW_NO_INPUT)) == 0 &&
                           internal::windows(ui).activates(w->name) && !internal::windows(ui).on_top(w->name) &&
                           NK_INTERSECT(mine->bounds.x, mine->bounds.y, mine->bounds.w, mine->bounds.h, w->bounds.x,
                                        w->bounds.y, w->bounds.w, w->bounds.h)) {
                    nuklear_elsewhere = true;
                }
            }
        }
        if ((m_key_window != native || nuklear_elsewhere) && !layer.modal_window(native) &&
            !layer.popup_window(native) && internal::windows(ui).activates(native)) {
            // The window gets the keyboard and is activated, as a click on the widget does: the active framed
            // window, Nuklear's top window (which takes typing)
            m_key_window = native;
            if (internal::windows(ui).find(native) != nullptr) {
                internal::windows(ui).set_active(native);
            }
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == native && (w->flags & NK_WINDOW_HIDDEN) == 0) {
                    raise_window(ctx, w);
                    ctx->active = w;
                    // Its panels being built lose Nuklear's read-only mark too (nk_end copies the panel's flags back),
                    // unless its own popup is open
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
        DEBUG_ENFORCE(std::ranges::none_of(m_order, [&](const entry& e) { return e.who == who; }) &&
                      "nkx::ui: two controls of one window registered one focus target this frame; give one an "
                      "identity (`.identity`, an id scope)");
        if (disabled) {
            focus_options o = options;
            o.mnemonic = 0;
            o.tab_stop = false;
            o.focus_on_click = false;
            o.push_button = false;
            o.takes_text = false; // (it edits nothing: the application's keys aren't held back for it)
            m_order.push_back({who, bounds, o});
            return {};
        }
        m_order.push_back({who, bounds, options});
        if (clicked && options.focus_on_click) {
            m_focus = who;
            m_chosen = who;
        }
        focus_result r;
        r.focused = m_focus == who && !held(window); // (held: not reported, still where it is)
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
        /// A press on `r` this frame, by the toolkit's hit test (visible, not covered)
        [[nodiscard]] bool pressed_in(context& ui, struct nk_rect r) {
            const auto in = nkx::input(ui);
            return in.mouse_pressed(nkx::mouse_button::left) && hits(ui.native(), r, in.mouse_position());
        }
    }

    namespace {
        /// Asked while building a window a modal blocks: its keys are the modal's, not the application's.
        /// At the frame's top level, outside every window, keys stay global. An open application popup is over the
        /// modal
        [[nodiscard]] bool keys_blocked(const context& ui) noexcept {
            const nk_hash modal = internal::layer(ui).top_modal_window();
            const struct nk_window* root = building_window(ui.native());
            return modal != 0 && root != nullptr && root->name != modal && !internal::layer(ui).open_popup_window(root->name);
        }
    }

    bool take_enter(context& ui) {
        // A control's Enter (every control that acts on it), not for a control under its window's open
        // Nuklear popup
        const nk_context* ctx = ui.native();
        const struct nk_window* root = building_window(ctx);
        const struct nk_window* popup = root != nullptr ? open_popup_of(root) : nullptr;
        if (popup != nullptr && ctx->current != popup) {
            return false;
        }
        if (internal::keyboard_of(ui).enter_has_focus(ui)) {
            return false; // (a multi-line field's: a new line)
        }
        if (internal::keyboard_of(ui).fed()) {
            return internal::keyboard_of(ui).take(key::enter);
        }
        return nk_input_is_key_pressed(&ui->input, NK_KEY_ENTER) != 0;
    }

    std::uint64_t focus_key(const context& ui, id ident) noexcept {
        return ui.scoped(ident.value);
    }

    focus_result focusable(context& ui, id ident, nkx::rect bounds, const focus_options& options) {
        return register_focusable(ui, focus_key(ui, ident), bounds, options);
    }

    focus_result register_focusable(context& ui, std::uint64_t id, nkx::rect bounds_arg, const focus_options& options) {
        const struct nk_rect bounds = bounds_arg;
        // Disabled: registered in order, but no Tab stop, mnemonic, click focus or default button; focus left on it
        // isn't reported
        const bool off = effectively_disabled(ui.native());
        // While a child of its window has the keyboard, the window's own controls take no focus from a click: a
        // press on one of them gives the window the keyboard first, when the frame begins
        const nk_hash me = logical_window(ui);
        const nk_hash scope = internal::keyboard_of(ui).scope(ui);
        const window_tracker& tr = internal::windows(ui);
        const bool child_has_it = scope != me && tr.find_child(scope) != nullptr && tr.native_of(scope) == me;
        return internal::keyboard_of(ui).add(me, id, bounds, options, !off && !child_has_it && pressed_in(ui, bounds), off);
    }

    bool under_modal(const context& ui, const struct nk_window* root) noexcept {
        const nk_hash modal = internal::layer(ui).top_modal_window();
        return modal != 0 && root != nullptr && root->name != modal && !internal::layer(ui).popup_window(root->name);
    }

    void set_focus(context& ui, id ident) {
        DEBUG_ENFORCE(ui.native()->current != nullptr && "nkx::ui::set_focus must be used inside a window");
        internal::keyboard_of(ui).focus(ui, logical_window(ui), focus_key(ui, ident));
    }

    namespace {
        /// A key a text field edits: a character typed without Ctrl or Alt, Backspace, Del, the arrows, Home, End
        [[nodiscard]] bool edits_text(key k, modifiers mods, char32_t ch) noexcept {
            if (!nkx::text_edit_mods(mods.alt)) { // (the backend's rule: with Alt, no editing)
                return false;
            }
            switch (k) {
                case key::character: {
                    if (!mods.ctrl) {
                        return true;
                    }
                    // the backend's text shortcuts, Shift too (one table with it: clipboard, undo, line start and end)
                    return nkx::text_shortcut(upper_case(ch)).has_value();
                }
                case key::space: return !mods.ctrl; // (typed: a space)
                case key::backspace:
                case key::del:
                case key::left:
                case key::right:
                case key::up:
                case key::down:
                case key::home:
                case key::end: return true;
                default: return false;
            }
        }
    }

    bool keyboard::enter_has_focus(context& ui) const {
        const nk_hash k = scope(ui);
        if (k == 0 || held(k)) {
            return false;
        }
        // A core field typed into has the keys (the window's controls, the focus, none): a multi-line one (the
        // wrapper's, which tells it) uses Enter, as the toolkit's own does
        const nk_context* ctx = ui.native();
        if (const struct nk_window* w = shown_window(ctx, internal::windows(ui).native_of(k)); w != nullptr) {
            if (const std::optional<nk_hash> field = core_keys(*w).field;
                field && nkx::detail::edit_takes_enter(ctx, *w, *field)) {
                return true;
            }
        }
        if (m_focus.window != k) {
            return false;
        }
        return std::ranges::any_of(m_prev_order, [&](const entry& e) { return e.who == m_focus && e.options.takes_enter; });
    }

    bool keyboard::text_has_focus(context& ui) const {
        const nk_hash k = scope(ui);
        if (k == 0 || held(k)) {
            return false;
        }
        if (core_typing(ui, k)) {
            return true; // a core field or property typed into has the keys (the window's controls, the focus, none)
        }
        if (m_focus.window != k) {
            return false;
        }
        return std::ranges::any_of(m_prev_order, [&](const entry& e) { return e.who == m_focus && e.options.takes_text; });
    }

    bool take_own_key(context& ui, const keys& keys) {
        return !keys_blocked(ui) && internal::keyboard_of(ui).take(keys.k, keys.mods, keys.ch);
    }

    bool key_press::matches(const keys& keys) const noexcept {
        const char32_t c = upper_case(keys.ch);
        return k == keys.k && mods == keys.mods && (k != key::character || ch == c || (latin != 0 && latin == c));
    }

    bool take_own_char(context& ui, char32_t ch) {
        if (keys_blocked(ui)) {
            return false;
        }
        ch = upper_case(ch);
        for (keyboard::press& p : internal::keyboard_of(ui).presses()) {
            if (!p.used && p.k == key::character && p.ch == ch && !p.mods.ctrl && !p.mods.alt) {
                p.used = true;
                return true;
            }
        }
        return false;
    }

    // (the application's: a focused text field keeps the keys it edits)

    bool take_key(context& ui, const keys& keys) {
        if (edits_text(keys.k, keys.mods, keys.ch) && internal::keyboard_of(ui).text_has_focus(ui)) {
            return false;
        }
        return take_own_key(ui, keys);
    }

    namespace {
        /// The next press not used yet that `accept` takes; `own`: the focused control's (no text-field rule)
        std::optional<key_press> next_press(context& ui, const std::function<bool(const key_press&)>* accept,
                                            bool own) {
            if (keys_blocked(ui)) {
                return std::nullopt;
            }
            const bool text = !own && internal::keyboard_of(ui).text_has_focus(ui);
            for (keyboard::press& p : internal::keyboard_of(ui).presses()) {
                if (p.used || p.k == key::shift || p.k == key::ctrl || p.k == key::alt ||
                    (text && edits_text(p.k, p.mods, p.latin != 0 ? p.latin : p.ch))) {
                    continue;
                }
                const key_press press{p.k, p.mods, p.ch, p.latin};
                if (accept == nullptr || (*accept)(press)) {
                    p.used = true;
                    return press;
                }
            }
            return std::nullopt;
        }
    }

    std::optional<key_press> next_key(context& ui) {
        return next_press(ui, nullptr, false);
    }

    std::optional<key_press> next_key(context& ui, const std::function<bool(const key_press&)>& accept) {
        return next_press(ui, &accept, false);
    }

    std::optional<key_press> next_own_key(context& ui, const std::function<bool(const key_press&)>& accept) {
        return next_press(ui, &accept, true);
    }

    bool take_char(context& ui, char32_t ch) {
        if (keys_blocked(ui) || internal::keyboard_of(ui).text_has_focus(ui)) {
            return false;
        }
        ch = upper_case(ch);
        for (keyboard::press& p : internal::keyboard_of(ui).presses()) {
            if (!p.used && p.k == key::character && p.ch == ch && !p.mods.ctrl && !p.mods.alt) {
                p.used = true;
                return true;
            }
        }
        return false;
    }
}
