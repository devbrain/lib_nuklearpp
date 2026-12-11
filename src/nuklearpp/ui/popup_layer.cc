/**
 * @file popup_layer.cc
 * @brief The toolkit's popup layer: menu tracking (Windows' rules, from the Windows 3.11 playground), the
 * record, layout and drawing of open menus, application popups, and consumed input
 */

#include "internals.hh"
#include "mnemonic.hh"
#include "common.hh"
#include "identity.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <nuklearpp/style.hh>
#include <nuklearpp/ui/keyboard.hh>

#include "keyboard_state.hh"

#include <nuklearpp/canvas.hh>

#include <algorithm>
#include <cmath>

namespace nkx::ui {
    namespace {
        constexpr std::array<nk_buttons, 4> masked_buttons{NK_BUTTON_LEFT, NK_BUTTON_MIDDLE, NK_BUTTON_RIGHT,
                                                           NK_BUTTON_DOUBLE};

        // A button went down this frame, even if it also came up (a tap within a frame); and the reverse
        [[nodiscard]] bool pressed(const nk_context* ctx, nk_buttons b) noexcept {
            const struct nk_mouse_button& s = ctx->input.mouse.buttons[b];
            return s.clicked != 0 && (s.down || s.clicked >= 2);
        }
        [[nodiscard]] bool released(const nk_context* ctx, nk_buttons b) noexcept {
            const struct nk_mouse_button& s = ctx->input.mouse.buttons[b];
            return s.clicked != 0 && (!s.down || s.clicked >= 2);
        }
        [[nodiscard]] bool down(const nk_context* ctx, nk_buttons b) noexcept {
            return ctx->input.mouse.buttons[b].down != 0;
        }

        [[nodiscard]] std::string window_name(const char* prefix, std::size_t n) {
            return std::string(prefix) + std::to_string(n);
        }

        /// Begins a popup window at `bounds`, on top of the others, painted entirely by its owner
        bool begin_bare_window(nk_context* ctx, const std::string& name, struct nk_rect bounds) {
            nk_window_set_bounds(ctx, name.c_str(), bounds);
            nk_window_set_focus(ctx, name.c_str());
            // (the style set and restored directly, never on Nuklear's fixed-depth stacks)
            nkx::style_scope bare;
            bare.set(ctx->style.window.padding, nk_vec2(0, 0))
                .set(ctx->style.window.border, 0.0f)
                .set(ctx->style.window.fixed_background, nk_style_item_hide());
            return nk_begin(ctx, name.c_str(), bounds, NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT) != 0;
        }
    }

    // ---------------------------------------------------------------------------------------------------- hashes

    std::uint64_t popup_layer::title_id(std::string_view group, std::string_view title) noexcept {
        return identity::mix(group.empty() ? 0 : identity::hash(group), identity::hash(title));
    }

    // ---------------------------------------------------------------------------------------------------- frames

    void popup_layer::refresh_modals() {
        m_prev_modals.swap(m_modals);
        m_modals.clear();
        m_modal_building.clear();
        // A modal blocks the popups opened before it: they close when it comes up (as Windows closes them when a
        // dialog does), and those opened in a modal close with it
        const nk_hash modal = top_modal_window();
        std::erase_if(m_popups, [&](const app_popup& p) { return p.modal != modal; });
    }

    void popup_layer::begin_frame(context& ui) {
        nk_context* ctx = ui.native();
        m_in_frame = true;
        m_prev_titles.swap(m_titles);
        m_titles.clear();
        m_prev_triggers.swap(m_triggers);
        m_triggers.clear();
        m_building.clear();
        m_closing.clear();
        m_chosen_path = 0;
        m_chosen_item = 0;
        m_double_clicked = 0;
        m_escaped_modal = 0;
        menu_keys(ui);
        track_dropdown(ctx);
        // Escape is the layer's when something it closes is open; else it stays a key (an application's). Not a
        // modal held under its open core popup: the dialog isn't cancelled behind the list
        const bool held = internal::keyboard_of(ui).held(internal::keyboard_of(ui).scope(ui));
        const bool closes = held ? !m_chain.empty() || m_drop.has_value() // (only what is open on top)
                                 : !m_chain.empty() || !m_popups.empty() || !m_prev_modals.empty() || m_drop.has_value();
        if (closes && internal::keyboard_of(ui).take(key::escape)) {
            m_escape_pending = true;
        }
        take_escape();

        const bool any_down = down(ctx, NK_BUTTON_LEFT) || down(ctx, NK_BUTTON_RIGHT) || down(ctx, NK_BUTTON_MIDDLE);
        const bool was_pending = m_pending;
        const bool was_active = !m_chain.empty();
        // Under a modal, the mouse reaches only the top modal and the popups above it (a framed window's drag,
        // the modal's own, follows it anywhere)
        const bool frame_drag = internal::windows(ui).dragging().kind != window_tracker::drag_kind::none;
        const bool blocked = !frame_drag && !allowed(ctx->input.mouse.pos);
        if (blocked) {
            if (pressed(ctx, NK_BUTTON_LEFT) || pressed(ctx, NK_BUTTON_RIGHT) || pressed(ctx, NK_BUTTON_MIDDLE)) {
                m_pending = true;
            }
            if (!m_chain.empty()) {
                track(ui); // a press outside closes the open menu
            }
        } else {
            track(ui);
        }
        if (!m_chain.empty()) {
            m_pending = m_pending || any_down;
        }
        // A consumed press is swallowed until its release
        const bool consume = was_active || !m_chain.empty() || m_pending || was_pending || blocked;
        if (!any_down) {
            m_pending = false;
        }
        m_opened_levels = m_chain.size();
        m_items.assign(m_chain.size(), {});
        m_styles.assign(m_chain.size(), {});
        if (consume) {
            mask(ctx);
        }
        if (blocked) {
            hide_mouse(ctx);
        }
    }

    void popup_layer::take_escape() {
        // Escape closes the innermost thing open: a menu, else the last application popup, else the top modal
        if (!m_escape_pending) {
            return;
        }
        m_escape_pending = false;
        if (m_drop) {
            m_drop.reset(); // a combo box's list first
        } else if (!m_chain.empty()) {
            close();
        } else if (!m_popups.empty()) {
            m_popups.pop_back();
        } else if (!m_prev_modals.empty() && m_prev_modals.back().escapes) {
            m_escaped_modal = m_prev_modals.back().id;
        }
    }

    bool popup_layer::allowed(struct nk_vec2 p) const {
        if (m_prev_modals.empty()) {
            return true;
        }
        if (inside(m_prev_modals.back().bounds, p) || in_any_popup(p) || (m_drop && inside(m_drop->bounds, p))) {
            return true;
        }
        return std::ranges::any_of(m_popups, [&](const app_popup& a) { return inside(a.bounds, p); });
    }

    void popup_layer::end_frame(context& ui) {
        nk_context* ctx = ui.native();
        const menu_painter& painter = ui.current_menu_painter();
        const menu_metrics m = painter.metrics(ui.current_theme(), ctx->style.font);
        draw_dropdown(ui);
        lay_out(ui, painter, m);
        draw(ui, painter);
        unmask(ctx);
        m_in_frame = false;
    }

    // -------------------------------------------------------------------------------------------------- tracking

    namespace {
        /// A press at `p` reaches what window `window` declared there: no other window covers it, nor the window's
        /// own open Nuklear popup, unless it was declared in that popup (0: declared outside windows)
        [[nodiscard]] bool reaches(const nk_context* ctx, const window_tracker& tr, nk_hash window, nk_hash logical,
                                   bool in_popup, struct nk_vec2 p) {
            if (window == 0) {
                return true;
            }
            // In a window with child windows, the child at the point is the one that declared it, or none for the
            // window's own
            if (tr.child_at(window, p) != (tr.find_child(logical) != nullptr ? logical : 0)) {
                return false;
            }
            const struct nk_window* top = window_at(ctx, p);
            if (top == nullptr || top->name != window) {
                return false;
            }
            const struct nk_window* popup = open_popup_of(top);
            const bool on_popup = popup != nullptr && p.x >= popup->bounds.x && p.y >= popup->bounds.y &&
                                  p.x < popup->bounds.x + popup->bounds.w && p.y < popup->bounds.y + popup->bounds.h;
            return in_popup == on_popup; // (declared in the popup: only on it, and only while it is open)
        }
    }

    const popup_layer::title_rec* popup_layer::title_at(const nk_context* ctx, const window_tracker& tr,
                                                        struct nk_vec2 p) const {
        // Last frame's titles; while a menu is open, only its group's (or its own title)
        for (const title_rec& t : m_prev_titles) {
            if (!inside(t.hot, p) || !reaches(ctx, tr, t.window, t.logical, t.in_popup, p)) {
                continue;
            }
            if (m_chain.empty() ? t.opens_on_press
                                : !m_context && ((m_group != 0 && t.group == m_group && t.opens_on_press) ||
                                                 t.id == m_chain.front().path)) {
                return &t;
            }
        }
        return nullptr;
    }

    const popup_layer::title_rec* popup_layer::chain_title() const {
        if (m_chain.empty() || m_context) {
            return nullptr;
        }
        for (const title_rec& t : m_prev_titles) {
            if (t.id == m_chain.front().path) {
                return &t;
            }
        }
        return nullptr;
    }

    std::pair<int, int> popup_layer::item_at(struct nk_vec2 p) const {
        const std::size_t levels = std::min(m_chain.size(), m_layouts.size());
        for (std::size_t k = levels; k-- > 0;) {
            const level_layout& l = m_layouts[k];
            if (l.path != m_chain[k].path || !inside(l.bounds, p)) {
                continue;
            }
            for (std::size_t i = 0; i < l.items.size(); ++i) {
                if (inside(l.items[i], p)) {
                    return {static_cast<int>(k), static_cast<int>(i)};
                }
            }
            return {static_cast<int>(k), -1};
        }
        return {-1, -1};
    }

    bool popup_layer::in_any_popup(struct nk_vec2 p) const {
        const std::size_t levels = std::min(m_chain.size(), m_layouts.size());
        for (std::size_t k = 0; k < levels; ++k) {
            if (m_layouts[k].path == m_chain[k].path && inside(m_layouts[k].bounds, p)) {
                return true;
            }
        }
        return false;
    }

    void popup_layer::open_title(const title_rec& t, bool held) {
        m_group = t.group;
        m_chain.assign(1, level{t.id, -1});
        m_context = false;
        m_held = held;
    }

    void popup_layer::close() noexcept {
        m_chain.clear();
        m_held = false;
        m_context = false;
        m_group = 0;
    }

    void popup_layer::track(context& ui) {
        nk_context* ctx = ui.native();
        const struct nk_vec2 p = ctx->input.mouse.pos;
        const bool press = pressed(ctx, NK_BUTTON_LEFT) || pressed(ctx, NK_BUTTON_RIGHT);
        const bool release = (released(ctx, NK_BUTTON_LEFT) || released(ctx, NK_BUTTON_RIGHT)) &&
                             !down(ctx, NK_BUTTON_LEFT) && !down(ctx, NK_BUTTON_RIGHT);

        if (press) {
            m_kbd_bar = false; // the mouse takes over from the keyboard
        }
        if (m_chain.empty()) {
            if (pressed(ctx, NK_BUTTON_LEFT)) {
                if (const title_rec* t = title_at(ctx, internal::windows(ui), p)) {
                    open_title(*t, true);
                    m_pending = true;
                    if (internal::windows(ui).find_child(t->logical) != nullptr) {
                        hand_keyboard(ui, t->window, t->logical); // (a child's system box: it activates)
                        internal::windows(ui).press_child(t->window, t->logical);
                    }
                }
            }
            if (m_chain.empty() && released(ctx, NK_BUTTON_RIGHT)) {
                // A context menu opens where the right button comes up, in the last trigger declared there
                for (auto it = m_prev_triggers.rbegin(); it != m_prev_triggers.rend(); ++it) {
                    if (inside(it->rect, p) && reaches(ctx, internal::windows(ui), it->window, it->logical, it->in_popup, p)) {
                        m_chain.assign(1, level{it->id, -1});
                        m_context = true;
                        m_context_at = p;
                        m_group = 0;
                        m_held = false;
                        m_pending = true;
                        break;
                    }
                }
            }
            if (m_chain.empty()) {
                track_popups(ui, press, p);
                return;
            }
        } else {
            const title_rec* own = chain_title();
            if (pressed(ctx, NK_BUTTON_DOUBLE) && own != nullptr && inside(own->hot, p)) {
                // The first click opened the menu: a double click on its title is the title's own action
                m_double_clicked = own->id;
                close();
                m_pending = true;
                return;
            }
            if (press && !m_held) {
                m_pending = true;
                const title_rec* t = title_at(ctx, internal::windows(ui), p);
                if (t != nullptr && t->id == m_chain.front().path) {
                    close(); // a click on the open menu's title closes it
                    return;
                }
                if (t != nullptr) {
                    open_title(*t, true);
                } else if (in_any_popup(p)) {
                    m_held = true;
                } else {
                    close(); // a click elsewhere closes it, and goes nowhere else
                    return;
                }
            }
        }

        // Follow the mouse (when it moves: a still mouse leaves the keyboard's highlight alone): along the group's
        // titles, over the open popups' items
        const bool moved = ctx->input.mouse.delta.x != 0 || ctx->input.mouse.delta.y != 0 || press || release;
        if (const title_rec* t = title_at(ctx, internal::windows(ui), p); moved && t != nullptr && t->id != m_chain.front().path) {
            open_title(*t, m_held);
        }
        const auto [k, i] = item_at(p);
        if (!moved) {
            // nothing to follow
        } else if (k >= 0 && i >= 0) {
            m_chain.resize(static_cast<std::size_t>(k) + 1);
            const item_rec& it = m_layouts[static_cast<std::size_t>(k)].recs[static_cast<std::size_t>(i)];
            m_chain.back().highlighted = it.kind == menu_item_kind::separator ? -1 : i;
            if (it.kind == menu_item_kind::submenu && !it.grayed) {
                m_chain.push_back(level{it.sub_path, -1});
            }
        } else if (k < 0 && !m_chain.empty()) {
            m_chain.back().highlighted = -1;
        }
        if (moved) {
            m_kbd_first = false;
        }

        if (m_held && release) {
            m_held = false;
            if (k >= 0 && i >= 0) {
                const item_rec& it = m_layouts[static_cast<std::size_t>(k)].recs[static_cast<std::size_t>(i)];
                if (it.kind == menu_item_kind::command) {
                    if (!it.grayed) {
                        // The closing pass: the chosen menu's blocks run once more, and the item reports
                        for (const level& l : m_chain) {
                            m_closing.push_back(l.path);
                        }
                        m_chosen_path = m_chain[static_cast<std::size_t>(k)].path;
                        m_chosen_item = it.id;
                    }
                    close();
                }
                return; // on a submenu or a separator it stays open
            }
            const title_rec* own = chain_title();
            if ((own != nullptr && inside(own->hot, p)) || in_any_popup(p)) {
                return; // released on its title (or a popup's border): it stays open
            }
            close();
        }
    }

    // ------------------------------------------------------------------------------------------------ keyboard

    std::vector<const popup_layer::title_rec*> popup_layer::group_titles(std::uint64_t group) const {
        std::vector<const title_rec*> out;
        for (const title_rec& t : m_prev_titles) {
            if (group != 0 && t.group == group) {
                out.push_back(&t);
            }
        }
        // The system boxes first, as Windows orders a menu bar: the window's (its frame is built before its body),
        // then a maximized child's (built in the body), then the titles, whichever was declared first (the menu bar
        // goes before the MDI area that fills the rest)
        std::ranges::stable_partition(out, [](const title_rec* t) { return t->system; });
        return out;
    }

    void popup_layer::open_by_keyboard(const title_rec& t) {
        open_title(t, false);
        m_kbd_bar = false;
        m_kbd_first = true;
    }

    void popup_layer::choose(std::size_t k, const item_rec& item) {
        for (const level& l : m_chain) {
            m_closing.push_back(l.path);
        }
        m_chosen_path = m_chain[k].path;
        m_chosen_item = item.id;
        close();
    }

    void popup_layer::menu_keys(context& ui) {
        keyboard& kb = internal::keyboard_of(ui);
        const nk_hash scope = kb.scope(ui);
        // A title declared outside any window is any window's, but not a modal's: a dialog's Alt+letter is its own
        const bool modal = scope != 0 && internal::windows(ui).native_of(scope) == top_modal_window(); // (a modal's child's too)
        // (a title of the scope's Nuklear window: its own, or the active child's)
        const nk_hash native = internal::windows(ui).native_of(scope);
        const auto in_scope = [&](const title_rec& t) {
            return (t.window == 0 && !modal) || (t.window == native && (t.logical == t.window || t.logical == scope));
        };

        // The deepest popup laid out: its first item highlighted when the keyboard opened it
        if (m_kbd_first && !m_chain.empty()) {
            const std::size_t d = m_chain.size() - 1;
            if (d < m_layouts.size() && m_layouts[d].path == m_chain[d].path) {
                const auto& recs = m_layouts[d].recs;
                for (std::size_t i = 0; i < recs.size(); ++i) {
                    if (recs[i].kind != menu_item_kind::separator) {
                        m_chain[d].highlighted = static_cast<int>(i);
                        break;
                    }
                }
                m_kbd_first = false;
            }
        }

        // Held under the window's open core popup, its menu bar isn't opened from the keyboard; a menu already
        // open (by the mouse) takes its keys
        if (m_chain.empty() && kb.held(scope)) {
            m_kbd_bar = false; // (a bar lit before the popup opened goes out)
            return;
        }
        if (m_chain.empty()) {
            // Alt (alone) or F10: the scope's menu bar, its first title highlighted; again: off. F10 is the menu key
            // only: without a bar to light, it stays the application's key
            const auto first_title = [&]() -> const title_rec* {
                for (const title_rec& t : m_prev_titles) {
                    if (t.group != 0 && !t.system && in_scope(t)) {
                        return &t;
                    }
                }
                return nullptr;
            };
            if (m_kbd_bar) {
                if (kb.take(key::menu) || kb.take(key::f10)) {
                    m_kbd_bar = false;
                }
            } else if (const title_rec* t = first_title(); kb.take(key::menu) || (t != nullptr && kb.take(key::f10))) {
                if (t != nullptr) {
                    m_kbd_bar = true;
                    m_kbd_title = t->id;
                    m_group = t->group;
                }
            }
            // Alt+Space: the window's system menu; Alt+-: its active child's (MDI's)
            if (kb.take(key::space, {.shift = false, .ctrl = false, .alt = true})) {
                for (const title_rec& t : m_prev_titles) {
                    if (t.system && in_scope(t) && t.logical == t.window) {
                        open_by_keyboard(t);
                        return;
                    }
                }
            }
            if (scope != native && kb.take(key::character, {.shift = false, .ctrl = false, .alt = true}, U'-')) {
                for (const title_rec& t : m_prev_titles) {
                    if (t.system && t.logical == scope) {
                        open_by_keyboard(t);
                        return;
                    }
                }
            }
            // Alt+letter (or a letter while the bar is highlighted): the title with that mnemonic
            for (keyboard::press& p : kb.presses()) {
                if (p.used || p.k != key::character || p.mods.ctrl || !(p.mods.alt || m_kbd_bar)) {
                    continue;
                }
                for (const title_rec& t : m_prev_titles) {
                    if (t.group != 0 && in_scope(t) && mnemonic_letter(t.text) == p.ch) {
                        p.used = true;
                        open_by_keyboard(t);
                        return;
                    }
                }
            }
            if (!m_kbd_bar) {
                return;
            }
            // The bar highlighted: along it, open, or leave
            const auto titles = group_titles(m_group);
            const auto at = std::ranges::find_if(titles, [&](const title_rec* t) { return t->id == m_kbd_title; });
            if (titles.empty() || at == titles.end()) {
                m_kbd_bar = false;
                return;
            }
            const std::size_t i = static_cast<std::size_t>(at - titles.begin());
            const std::size_t n = titles.size();
            if (kb.take(key::right)) {
                m_kbd_title = titles[(i + 1) % n]->id;
            } else if (kb.take(key::left)) {
                m_kbd_title = titles[(i + n - 1) % n]->id;
            } else if (kb.take(key::down) || kb.take(key::enter)) {
                open_by_keyboard(**at);
            } else if (kb.take(key::escape)) {
                m_kbd_bar = false;
            }
            return;
        }

        // A menu is open: the keys move in it
        const std::size_t d = m_chain.size() - 1;
        const level_layout* l = d < m_layouts.size() && m_layouts[d].path == m_chain[d].path ? &m_layouts[d] : nullptr;
        const auto step = [&](int dir) {
            if (l == nullptr || l->recs.empty()) {
                return;
            }
            const int n = static_cast<int>(l->recs.size());
            int i = m_chain[d].highlighted;
            for (int tries = 0; tries < n; ++tries) {
                i = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
                if (l->recs[static_cast<std::size_t>(i)].kind != menu_item_kind::separator) {
                    m_chain[d].highlighted = i;
                    return;
                }
            }
        };
        const auto next_title = [&](int dir) {
            const auto titles = group_titles(m_group);
            const auto at = std::ranges::find_if(titles, [&](const title_rec* t) { return t->id == m_chain.front().path; });
            if (!m_context && !titles.empty() && at != titles.end()) {
                const std::size_t n = titles.size();
                const std::size_t i = static_cast<std::size_t>(at - titles.begin());
                open_by_keyboard(*titles[(i + static_cast<std::size_t>(n) + static_cast<std::size_t>(dir)) % n]);
            }
        };
        const item_rec* lit = l != nullptr && m_chain[d].highlighted >= 0 &&
                                      static_cast<std::size_t>(m_chain[d].highlighted) < l->recs.size()
                                  ? &l->recs[static_cast<std::size_t>(m_chain[d].highlighted)]
                                  : nullptr;
        if (kb.take(key::down)) {
            step(1);
        } else if (kb.take(key::up)) {
            step(-1);
        } else if (kb.take(key::right)) {
            if (lit != nullptr && lit->kind == menu_item_kind::submenu && !lit->grayed) {
                m_chain.push_back(level{lit->sub_path, -1});
                m_kbd_first = true;
            } else if (d == 0) {
                next_title(1);
            }
        } else if (kb.take(key::left)) {
            if (d > 0) {
                m_chain.pop_back();
            } else {
                next_title(-1);
            }
        } else if (kb.take(key::enter)) {
            if (lit != nullptr && lit->kind == menu_item_kind::command && !lit->grayed) {
                choose(d, *lit);
            } else if (lit != nullptr && lit->kind == menu_item_kind::submenu && !lit->grayed) {
                m_chain.push_back(level{lit->sub_path, -1});
                m_kbd_first = true;
            }
        } else if (kb.take(key::escape)) {
            // One level back; from a bar's menu, back to its highlighted title
            if (d > 0) {
                m_chain.pop_back();
            } else {
                const std::uint64_t title = m_chain.front().path;
                const std::uint64_t group = m_group;
                const bool context = m_context;
                close();
                if (!context && group != 0) {
                    m_kbd_bar = true;
                    m_kbd_title = title;
                    m_group = group;
                }
            }
        } else if (l != nullptr) {
            // A letter: the item with that mnemonic
            for (keyboard::press& p : kb.presses()) {
                if (p.used || p.k != key::character || p.mods.ctrl) {
                    continue;
                }
                for (std::size_t i = 0; i < l->recs.size(); ++i) {
                    const item_rec& it = l->recs[i];
                    if (it.kind == menu_item_kind::separator || it.grayed || mnemonic_letter(it.label) != p.ch) {
                        continue;
                    }
                    p.used = true;
                    m_chain[d].highlighted = static_cast<int>(i);
                    if (it.kind == menu_item_kind::submenu) {
                        m_chain.push_back(level{it.sub_path, -1});
                        m_kbd_first = true;
                    } else {
                        choose(d, it);
                    }
                    return;
                }
            }
        }
    }

    // --------------------------------------------------------------------------------------------- the record

    void popup_layer::add_title(std::uint64_t id, std::uint64_t group, struct nk_rect hot, struct nk_vec2 below,
                                float above_y, bool opens_on_press, std::string_view text, nk_hash window, bool system,
                                bool in_popup, nk_hash logical) {
        m_titles.push_back({id, group, hot, below, above_y, opens_on_press, std::string(text), window, system, in_popup,
                            logical != 0 ? logical : window});
    }

    void popup_layer::add_trigger(std::uint64_t id, struct nk_rect trigger, nk_hash window, bool in_popup,
                                  nk_hash logical) {
        m_triggers.push_back({id, trigger, window, in_popup, logical != 0 ? logical : window});
    }

    bool popup_layer::push_menu(std::uint64_t path, std::size_t depth, const popup_style& style) {
        const bool open = depth < m_chain.size() && m_chain[depth].path == path;
        const bool closing = depth < m_closing.size() && m_closing[depth] == path;
        if (!open && !closing) {
            return false;
        }
        if (open) {
            if (depth >= m_styles.size()) {
                m_styles.resize(depth + 1);
            }
            m_styles[depth] = style;
        }
        m_building.push_back({path, depth});
        return true;
    }

    void popup_layer::pop_menu() {
        if (!m_building.empty()) {
            m_building.pop_back();
        }
    }

    std::optional<popup_layer::building> popup_layer::current() const noexcept {
        if (m_building.empty()) {
            return std::nullopt;
        }
        return m_building.back();
    }

    bool popup_layer::add_item(std::uint64_t item, std::string_view text, menu_item_kind kind,
                               const menu_item_options& options, std::uint64_t sub_path) {
        if (m_building.empty()) {
            return false;
        }
        const building b = m_building.back();
        if (!m_closing.empty()) {
            return kind == menu_item_kind::command && b.path == m_chosen_path && item == m_chosen_item;
        }
        if (b.level >= m_items.size()) {
            m_items.resize(b.level + 1);
        }
        const std::size_t tab = text.find('\t');
        item_rec r;
        r.id = item;
        r.label = std::string(text.substr(0, tab));
        if (tab != std::string_view::npos) {
            r.shortcut = std::string(text.substr(tab + 1));
        } else if (options.shortcut.k != key::none) {
            r.shortcut = options.shortcut.text(); // (its keys' text: "Ctrl+N")
        }
        r.kind = kind;
        r.grayed = options.disabled; // (the look's word: drawn grayed)
        r.checked = options.checked;
        r.radio = options.radio;
        r.sub_path = sub_path;
        r.icon = options.icon;
        m_items[b.level].push_back(std::move(r));
        return false;
    }

    bool popup_layer::is_open(std::uint64_t title) const noexcept {
        return !m_chain.empty() && m_chain.front().path == title;
    }

    void popup_layer::open_clicked(std::uint64_t title, std::uint64_t group) {
        m_group = group;
        m_chain.assign(1, level{title, -1});
        m_context = false;
        m_held = false;
        if (m_items.empty()) {
            m_items.resize(1);
        }
    }

    void popup_layer::open_context(std::uint64_t id, struct nk_vec2 at) {
        m_chain.assign(1, level{id, -1});
        m_context = true;
        m_context_at = at;
        m_group = 0;
        m_held = false;
        m_kbd_bar = false;
        m_kbd_first = true; // opened by the keyboard: its first item lit, as a menu Alt opens
        if (m_items.empty()) {
            m_items.resize(1);
        }
    }

    // ------------------------------------------------------------------------------------------ layout, drawing

    void popup_layer::lay_out(context& ui, const menu_painter& painter, const menu_metrics& base) {
        const struct nk_rect vp = ui.viewport();
        std::vector<level_layout> layouts;
        for (std::size_t k = 0; k < m_chain.size(); ++k) {
            std::vector<item_rec> recs = k < m_items.size() ? std::move(m_items[k]) : std::vector<item_rec>{};
            if (recs.empty()) {
                // Its block didn't run: a menu that was open at the frame's start is gone; one opened during the
                // frame (open_menu after its title) waits for the next
                if (k < m_opened_levels) {
                    m_chain.resize(k);
                }
                break;
            }
            const menu_metrics m = painter.popup_metrics(base, k < m_styles.size() ? m_styles[k] : popup_style{});
            std::vector<popup_item_desc> descs;
            descs.reserve(recs.size());
            for (const item_rec& r : recs) {
                descs.push_back({r.label, r.shortcut, r.kind});
            }
            const popup_geometry size = lay_out_popup(descs, m, nk_vec2(0, 0));
            const float w = size.bounds.w;
            const float h = size.bounds.h;

            // Where it goes
            float x = 0, y = 0;
            if (k == 0) {
                if (m_context) {
                    x = m_context_at.x + w <= vp.x + vp.w ? m_context_at.x : m_context_at.x - w;
                    y = m_context_at.y + h <= vp.y + vp.h ? m_context_at.y : m_context_at.y - h;
                } else {
                    const title_rec* t = nullptr;
                    for (const title_rec& r : m_titles) { // this frame's, else last frame's
                        if (r.id == m_chain[0].path) {
                            t = &r;
                        }
                    }
                    if (t == nullptr) {
                        t = chain_title();
                    }
                    if (t == nullptr) {
                        m_chain.clear(); // its title is gone
                        break;
                    }
                    x = t->below.x;
                    y = t->below.y + h <= vp.y + vp.h ? t->below.y : t->above_y - h;
                }
            } else {
                const level_layout& parent = layouts[k - 1];
                float item_y = parent.bounds.y;
                for (std::size_t i = 0; i < parent.recs.size(); ++i) {
                    if (parent.recs[i].sub_path == m_chain[k].path) {
                        item_y = parent.items[i].y;
                    }
                }
                x = parent.bounds.x + parent.bounds.w - m.submenu_overlap;
                if (x + w > vp.x + vp.w) {
                    x = parent.bounds.x - w + m.submenu_overlap;
                }
                y = item_y - m.border;
                if (y + h > vp.y + vp.h) {
                    y = vp.y + vp.h - h;
                }
            }
            x = std::max(vp.x, std::min(x, vp.x + vp.w - w));
            y = std::max(vp.y, y);

            popup_geometry g = lay_out_popup(descs, m, nk_vec2(x, y));
            level_layout l;
            l.path = m_chain[k].path;
            l.bounds = g.bounds;
            l.label_x = g.label_x;
            l.shortcut_x = g.shortcut_x;
            l.items = std::move(g.items);
            l.recs = std::move(recs);
            l.metrics = m;
            layouts.push_back(std::move(l));
        }
        m_layouts = std::move(layouts);
        if (m_chain.empty()) {
            m_layouts.clear();
        }
    }

    void popup_layer::draw(context& ui, const menu_painter& painter) {
        nk_context* ctx = ui.native();
        const resolved_theme theme = ui.current_theme();
        for (std::size_t k = 0; k < m_layouts.size() && k < m_chain.size(); ++k) {
            const level_layout& l = m_layouts[k];
            std::vector<menu_item_view> items;
            items.reserve(l.recs.size());
            for (std::size_t i = 0; i < l.recs.size(); ++i) {
                const item_rec& r = l.recs[i];
                items.push_back({.label = r.label,
                                 .shortcut = r.shortcut,
                                 .kind = r.kind,
                                 .grayed = r.grayed,
                                 .checked = r.checked,
                                 .radio = r.radio,
                                 .highlighted = static_cast<int>(i) == m_chain[k].highlighted,
                                 .bounds = l.items[i],
                                 .icon = r.icon ? &r.icon->native() : nullptr});
            }
            const std::string name = window_name("##nkx.menu.", k);
            if (begin_bare_window(ctx, name, l.bounds)) {
                painter.popup(nkx::canvas(context_ref(ctx)),
                              {.bounds = l.bounds, .label_x = l.label_x, .shortcut_x = l.shortcut_x, .items = items},
                              l.metrics, theme);
            }
            nk_end(ctx);
        }
    }

    // --------------------------------------------------------------------------------------- application popups

    void popup_layer::track_popups(context& ui, bool press, struct nk_vec2 p) {
        (void)ui;
        if (!press || m_popups.empty()) {
            return;
        }
        // A press in a popup closes those opened after it; outside all of them, it closes them all and is consumed
        for (std::size_t i = m_popups.size(); i-- > 0;) {
            if (inside(m_popups[i].bounds, p)) {
                m_popups.resize(i + 1);
                return;
            }
        }
        m_popups.clear();
        m_pending = true;
    }

    void popup_layer::open_popup(std::uint64_t id, struct nk_rect anchor) {
        for (app_popup& p : m_popups) {
            if (p.id == id) {
                p.anchor = anchor;
                return;
            }
        }
        // Over the modal on top as last shown: between frames, the frame's; in a frame, this frame's so far, else the
        // one the frame began with
        const nk_hash modal = !m_modals.empty() ? m_modals.back().window : m_in_frame ? top_modal_window() : 0;
        m_popups.push_back({id, anchor, nk_rect(anchor.x, anchor.y + anchor.h, 0, 0), modal, 0});
    }

    void popup_layer::close_popup(std::uint64_t id) {
        for (std::size_t i = 0; i < m_popups.size(); ++i) {
            if (m_popups[i].id == id) {
                m_popups.resize(i);
                return;
            }
        }
    }

    bool popup_layer::popup_open(std::uint64_t id) const noexcept {
        return std::ranges::any_of(m_popups, [&](const app_popup& p) { return p.id == id; });
    }

    struct nk_rect popup_layer::place_popup(std::uint64_t id, struct nk_vec2 size, struct nk_rect vp) {
        for (app_popup& p : m_popups) {
            if (p.id != id) {
                continue;
            }
            float x = p.anchor.x;
            float y = p.anchor.y + p.anchor.h;
            if (y + size.y > vp.y + vp.h) {
                y = p.anchor.y - size.y; // above, when it doesn't fit below
            }
            x = std::max(vp.x, std::min(x, vp.x + vp.w - size.x));
            y = std::max(vp.y, y);
            p.bounds = nk_rect(x, y, size.x, size.y);
            return p.bounds;
        }
        return nk_rect(0, 0, 0, 0);
    }

    void popup_layer::raise_modals(nk_context* ctx) const {
        for (const modal_rec& m : m_modals) {
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == m.window) {
                    nk_window_set_focus(ctx, w->name_string);
                    break;
                }
            }
        }
    }

    void popup_layer::raise_popups(nk_context* ctx) {
        for (const nk_hash window : m_popup_windows) {
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == window) {
                    raise_window(ctx, w);
                    break;
                }
            }
        }
        m_prev_popup_windows.swap(m_popup_windows);
        m_popup_windows.clear();
    }

    // ------------------------------------------------------------------------------------ drop-down lists

    void popup_layer::open_dropdown(std::uint64_t id, int selected, bool held) {
        m_drop = dropdown{};
        m_drop->id = id;
        m_drop->highlighted = selected;
        m_drop->held = held;
        m_drop->declared = true; // it shows from this frame: its combo box declares it after opening it
    }

    void popup_layer::declare_dropdown(std::uint64_t id, const dropdown_desc& d, struct nk_rect vp) {
        if (!m_drop || m_drop->id != id) {
            return;
        }
        dropdown& l = *m_drop;
        l.anchor = d.anchor;
        l.items.clear();
        for (const std::string_view item : d.items) {
            l.items.emplace_back(item);
        }
        l.row_height = d.row_height;
        l.font = d.font;
        l.rows = std::max(1, std::min(d.rows, static_cast<int>(l.items.size())));
        l.highlighted = std::min(l.highlighted, static_cast<int>(l.items.size()) - 1);
        // Below the box, as wide; above it when it doesn't fit below
        const float h = static_cast<float>(l.rows) * l.row_height + 2;
        float y = d.anchor.y + d.anchor.h;
        if (y + h > vp.y + vp.h && d.anchor.y - h >= vp.y) {
            y = d.anchor.y - h;
        }
        l.bounds = nk_rect(d.anchor.x, y, d.anchor.w, h);
        l.declared = true;
        scroll_to_highlight();
    }

    void popup_layer::scroll_to_highlight() {
        dropdown& l = *m_drop;
        const int count = static_cast<int>(l.items.size());
        if (l.highlighted >= 0) {
            if (l.highlighted < l.first) {
                l.first = l.highlighted;
            } else if (l.highlighted >= l.first + l.rows) {
                l.first = l.highlighted - l.rows + 1;
            }
        }
        l.first = std::max(0, std::min(l.first, count - l.rows));
    }

    void popup_layer::dropdown_step(std::uint64_t id, int delta) {
        if (!dropdown_open(id) || m_drop->items.empty()) {
            return;
        }
        const int count = static_cast<int>(m_drop->items.size());
        m_drop->highlighted = std::max(0, std::min(count - 1, m_drop->highlighted + delta));
        scroll_to_highlight();
    }

    void popup_layer::dropdown_choose(std::uint64_t id) {
        if (!dropdown_open(id)) {
            return;
        }
        if (m_drop->highlighted >= 0) {
            m_drop_choice = {id, m_drop->highlighted};
        }
        m_drop.reset();
    }

    std::optional<int> popup_layer::take_dropdown_choice(std::uint64_t id) {
        if (m_drop_choice && m_drop_choice->first == id) {
            const int chosen = m_drop_choice->second;
            m_drop_choice.reset();
            return chosen;
        }
        return std::nullopt;
    }

    void popup_layer::track_dropdown(nk_context* ctx) {
        if (!m_drop) {
            return;
        }
        if (!m_drop->declared) {
            m_drop.reset(); // its combo box wasn't built
            return;
        }
        m_drop->declared = false;
        dropdown& l = *m_drop;
        const struct nk_vec2 p = ctx->input.mouse.pos;
        const bool over = inside(l.bounds, p);
        const struct nk_rect rows = nk_rect(l.bounds.x + 1, l.bounds.y + 1, l.bounds.w - 2, l.bounds.h - 2);
        if (inside(rows, p) && l.row_height > 0) {
            // The row under the mouse is highlighted
            const int row = static_cast<int>((p.y - rows.y) / l.row_height);
            l.highlighted = std::min(static_cast<int>(l.items.size()) - 1, l.first + row);
        }
        if (over && ctx->input.mouse.scroll_delta.y != 0) {
            l.first -= static_cast<int>(ctx->input.mouse.scroll_delta.y);
            l.first = std::max(0, std::min(l.first, static_cast<int>(l.items.size()) - l.rows));
            ctx->input.mouse.scroll_delta = nk_vec2(0, 0);
        }
        if (pressed(ctx, NK_BUTTON_LEFT)) {
            if (over) {
                l.held = true;
                m_pending = true; // the list's, not the windows' under it
            } else if (!inside(l.anchor, p)) {
                m_drop.reset(); // a press elsewhere closes it, and goes on (the box's own press closes it there)
                return;
            }
        }
        if (l.held && !down(ctx, NK_BUTTON_LEFT)) {
            l.held = false;
            if (over && l.highlighted >= 0) {
                m_drop_choice = {l.id, l.highlighted};
                m_drop.reset();
                m_pending = true;
            }
        }
    }

    void popup_layer::draw_dropdown(context& ui) {
        if (!m_drop || m_drop->bounds.w <= 0) {
            return;
        }
        nk_context* ctx = ui.native();
        const dropdown& l = *m_drop;
        if (begin_bare_window(ctx, "##nkx.dropdown", l.bounds)) {
            ui.current_control_painter().drop_list(nkx::canvas(context_ref(ctx)),
                                                   {.bounds = l.bounds, .items = l.items, .first = l.first,
                                                    .rows = l.rows, .highlighted = l.highlighted,
                                                    .row_height = l.row_height, .font = l.font,
                                                    .style = &ctx->style},
                                                   ui.current_theme());
        }
        nk_end(ctx);
    }

    // ---------------------------------------------------------------------------------------------- consumption

    void popup_layer::mask(nk_context* ctx) {
        // Nobody sees the buttons this frame. Nuklear acts on changes of `down`, so the real state comes back at
        // end_frame: the next frame's release is then seen (by the tracker) and masked in its turn
        for (const nk_buttons b : masked_buttons) {
            struct nk_mouse_button& s = ctx->input.mouse.buttons[b];
            m_saved_down[b] = s.down;
            s.down = nk_false;
            s.clicked = 0;
            s.clicked_pos = nk_vec2(-1.0e6f, -1.0e6f);
        }
        m_masked = true;
    }

    void popup_layer::hide_mouse(nk_context* ctx) {
        // Windows under a modal don't see the mouse at all: no hover, no wheel
        struct nk_mouse& m = ctx->input.mouse;
        m_saved_pos = m.pos;
        m_saved_prev = m.prev;
        m.pos = nk_vec2(-1.0e6f, -1.0e6f);
        m.prev = m.pos;
        m.delta = nk_vec2(0, 0);
        m.scroll_delta = nk_vec2(0, 0);
        m_hidden = true;
    }

    void popup_layer::unmask(nk_context* ctx) {
        if (m_hidden) {
            ctx->input.mouse.pos = m_saved_pos;
            ctx->input.mouse.prev = m_saved_prev;
            m_hidden = false;
        }
        if (!m_masked) {
            return;
        }
        for (const nk_buttons b : masked_buttons) {
            ctx->input.mouse.buttons[b].down = m_saved_down[b];
        }
        m_masked = false;
    }
}
