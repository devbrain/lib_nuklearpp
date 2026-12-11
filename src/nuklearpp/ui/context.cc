/**
 * @file context.cc
 * @brief nkx::ui::context
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/dialog.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/scrollbar.hh>
#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <unordered_set>

namespace nkx::ui {
    context::context(context_ref ctx)
        : m_ctx(ctx),
          m_themes(1),
          m_layer(std::make_unique<popup_layer>()),
          m_keys(std::make_unique<keyboard>()),
          m_windows(std::make_unique<window_tracker>()) {
    }

    context::~context() = default;

    // ---------------------------------------------------------------------------------------------------- frames

    void context::begin_frame() {
        DEBUG_ENFORCE(!m_in_frame && "nkx::ui::context::begin_frame: the last frame wasn't ended");
        DEBUG_ENFORCE(m_ctx->current == nullptr && "nkx::ui::context::begin_frame: inside a window");
        ++m_frame;
        m_in_frame = true;
        m_id_scopes.clear(); // (none left by a frame that ended by an exception)
        sweep_windows();
        // Keys first: Escape and the menus' keys go to the popup layer, then Tab and mnemonics to the focus
        m_keys->begin_frame();
        m_layer->refresh_modals();     // this frame's modals, for the tracker and the keyboard
        m_windows->begin_frame(*this); // a keyboard move or size takes its keys (Escape) before the popup layer
        sync_mdi_activations(*this);   // a child activated from code has the keyboard before it is dispatched
        m_keys->hold(*this);           // an open core popup's keys: neither the menus' nor the controls'
        m_layer->begin_frame(*this);
        m_keys->navigate(*this);
    }

    void context::end_frame() {
        DEBUG_ENFORCE(m_in_frame && "nkx::ui::context::end_frame: no frame begun");
        DEBUG_ENFORCE(m_ctx->current == nullptr && "nkx::ui::context::end_frame: inside a window");
        DEBUG_ENFORCE(m_themes.size() == 1 && "nkx::ui::context::end_frame: a theme override is still open");
        DEBUG_ENFORCE(m_id_scopes.empty() && "nkx::ui::context::end_frame: an identity scope is still open");
        m_id_scopes.clear();
        m_windows->raise_on_top(m_ctx.native()); // the windows kept on top above the others
        m_layer->raise_modals(m_ctx.native());   // the modals above those, in their order
        m_layer->raise_popups(m_ctx.native());   // the application's popups above all
        m_windows->end_frame(*this);   // a move outline, under the menus
        m_layer->end_frame(*this);
        m_keys->end_frame();
        sweep_frame();
        m_in_frame = false;
    }

    // ----------------------------------------------------------------------------------------------------- state

    std::uint64_t context::hash(std::string_view name) noexcept {
        return identity::hash(name);
    }

    std::uint64_t context::scoped(std::uint64_t key) const noexcept {
        return m_id_scopes.empty() ? key : identity::mix(m_id_scopes.back(), key);
    }

    void context::push_id_scope(std::uint64_t part) {
        m_id_scopes.push_back(m_id_scopes.empty() ? part : identity::mix(m_id_scopes.back(), part));
    }

    void context::push_whole_id_scope(std::uint64_t scope) {
        m_id_scopes.push_back(scope);
    }

    void context::pop_id_scope() noexcept {
        DEBUG_ENFORCE(!m_id_scopes.empty() && "nkx::ui::id_scope: popped more than pushed");
        if (!m_id_scopes.empty()) {
            m_id_scopes.pop_back();
        }
    }


    nk_hash context::current_window() const noexcept {
        const struct nk_window* w = building_window(m_ctx.native()); // (a Nuklear popup's state is its window's)
        return w != nullptr ? w->name : no_window;
    }

    context::entry& context::find_or_add(nk_hash window, std::uint64_t name, lifetime life) {
        auto [it, added] = m_states.try_emplace(state_key{window, name});
        entry& e = it->second;
        if (added) {
            e.life = life;
        }
        e.used = m_frame;
        return e;
    }

    void context::forget(id name) {
        m_states.erase(state_key{pinned_window, name.value});
    }

    void context::sweep_windows() {
        // Nuklear frees a window that wasn't begun in a frame (nk_clear); its state goes with it
        std::unordered_set<nk_hash> live;
        for (const struct nk_window* w = m_ctx->begin; w != nullptr; w = w->next) {
            live.insert(w->name);
        }
        std::erase_if(m_states, [&](const auto& kv) {
            const nk_hash window = kv.first.window;
            return window != pinned_window && window != no_window && !live.contains(window);
        });
    }

    void context::sweep_frame() {
        std::erase_if(m_states, [&](const auto& kv) {
            return kv.second.life == lifetime::frame && kv.second.used != m_frame;
        });
    }

    // ----------------------------------------------------------------------------------------------------- theme

    const message_box_painter& context::current_message_box_painter() const noexcept {
        return m_message_box_painter != nullptr ? *m_message_box_painter : default_message_box_painter();
    }

    const control_painter& context::current_control_painter() const noexcept {
        return m_control_painter != nullptr ? *m_control_painter : default_control_painter();
    }

    const window_painter& context::current_window_painter() const noexcept {
        return m_window_painter != nullptr ? *m_window_painter : default_window_painter();
    }

    const widget_painter& context::current_widget_painter() const noexcept {
        return m_widget_painter != nullptr ? *m_widget_painter : default_widget_painter();
    }

    const scrollbar_painter& context::current_scrollbar_painter() const noexcept {
        return m_scrollbar_painter != nullptr ? *m_scrollbar_painter : default_scrollbar_painter();
    }

    void context::key_escape() noexcept {
        key_event(key::escape, true);
        key_event(key::escape, false);
    }

    void context::key_event(key k, bool down, modifiers mods, char32_t ch, char32_t latin) {
        m_keys->event(k, down, mods, ch, latin);
    }

    void context::key_event(const nkx::ui::keys& combination) {
        key_event(combination.k, true, combination.mods, combination.ch);
        key_event(combination.k, false, combination.mods, combination.ch);
    }

    bool context::wants_escape() const noexcept {
        return m_layer->wants_escape();
    }

    std::optional<nkx::ui::text_focus> context::text_focus() const noexcept {
        return m_keys->text_focus();
    }

    const menu_painter& context::current_menu_painter() const noexcept {
        return m_menu_painter != nullptr ? *m_menu_painter : default_menu_painter();
    }

    void context::set_theme_overrides(const theme& overrides) {
        m_themes.front() = overrides;
    }

    const theme& context::theme_overrides() const noexcept {
        return m_themes.back();
    }

    resolved_theme context::current_theme() const {
        // (inside a framed window, from the style as it was before the frame hid Nuklear's header for its own)
        struct nk_style style = m_ctx->style;
        windows().unframed_style(style);
        return resolve_style(m_themes.back(), style);
    }

    void context::push_theme(const theme& over) {
        m_themes.push_back(m_themes.back().merged(over));
    }

    void context::pop_theme() {
        DEBUG_ENFORCE(m_themes.size() > 1 && "nkx::ui::context::pop_theme: no override to pop");
        if (m_themes.size() > 1) {
            m_themes.pop_back();
        }
    }
}
