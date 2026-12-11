#pragma once

/**
 * @file keyboard_state.hh
 * @brief The toolkit's keyboard (internal): this frame's key presses, the focus, the Tab order, mnemonics
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/keyboard.hh>

#include <nuklearpp/layout.hh>

#include "internals.hh"
#include "common.hh"

#include <cstdint>
#include <unordered_map>
#include <optional>
#include <vector>

namespace nkx::ui {
    /// The window being built has its widgets disabled (nkx_disabled, or a control disabled by its options, which
    /// opens that scope): the toolkit's controls then take no mouse, keys or focus
    [[nodiscard]] inline bool effectively_disabled(const nk_context* ctx) noexcept {
        return nkx::detail::is_disabled(ctx); // core's nkx::is_disabled
    }

    /// The window the keyboard and the focus belong to (its logical window): the innermost child window
    /// being built, else the top-level one (root_window). Focus, Tab, has_keyboard, a context menu's identity ask it;
    /// what is Nuklear's (a window's lookup, its order, a press's reach) asks root_window
    [[nodiscard]] inline nk_hash logical_window(const context& ui) noexcept {
        const nk_hash child = internal::building(ui).child_window;
        return child != 0 ? child : root_window(ui.native());
    }

    /// At the frame's start, before the keyboard dispatches: a child an application activated since (activate, next,
    /// ... on an mdi_state outside its area) gets the keyboard, whichever area of its window had it
    void sync_mdi_activations(context& ui);

    /// The keyboard's child in Nuklear window `parent` becomes `child` (0: none): the one handoff every path takes
    /// (a press, a widget taking the focus, a child's menu title pressed, the frame's start, an area's end). A raw
    /// Nuklear field or property the child before left active lets go before it takes another's typing
    void hand_keyboard(context& ui, nk_hash parent, nk_hash child);

    /// A control's focus key: its identity (a name's hash, or a key) within the identity scopes open
    [[nodiscard]] std::uint64_t focus_key(const context& ui, id ident) noexcept;
    /// focusable() for a control that has its focus key already (the toolkit's own controls)
    focus_result register_focusable(context& ui, std::uint64_t key, nkx::rect bounds, const focus_options& options = {});

    /// Child window `child` is being built and isn't its area's active one: the area activates it when it ends
    /// (a widget of it took the focus)
    void activate_building_child(context& ui, nk_hash child);

    /// A modal is open and `root` (a window being built) is neither it nor an application popup above it: the popup
    /// layer hides the mouse from it
    [[nodiscard]] bool under_modal(const context& ui, const struct nk_window* root) noexcept;

    /// Enter this frame, used up: the toolkit's key when it is fed keys, else Nuklear's (left in place)
    [[nodiscard]] bool take_enter(context& ui);

    class keyboard {
        public:
            struct press {
                key k{key::none};
                char32_t ch{0};    ///< key::character's: the layout's character (upper case)
                modifiers mods{};
                bool used{false};
                char32_t latin{0}; ///< the Latin letter of the same key, on a layout of another script (or 0)
            };

            /// A key event, between frames
            void event(key k, bool down, modifiers mods, char32_t ch, char32_t latin);
            /// This frame's presses (the events since the last frame)
            void begin_frame();
            /// Before the popup layer: the window with the keyboard is held while its own Nuklear popup is open
            void hold(context& ui);
            /// `window` is held: its controls take no keys
            [[nodiscard]] bool held(nk_hash window) const noexcept { return window != 0 && window == m_held_window; }
            /// Tab, Shift+Tab and mnemonics, after the popup layer took the keys it wanted
            void navigate(context& ui);
            void end_frame();

            /// Keys have come from the backend or the application (else Enter falls back to Nuklear's)
            [[nodiscard]] bool fed() const noexcept { return m_fed; }
            /// `field` is the text field with the keyboard this frame
            void set_text_focus(const nkx::ui::text_focus& field) noexcept { m_text_focus = field; }
            /// The text field with the keyboard, this frame's (none until one is built)
            [[nodiscard]] std::optional<nkx::ui::text_focus> text_focus() const noexcept { return m_text_focus; }
            /// Uses up a press of `k` with exactly `mods` (and `ch`, for key::character: the layout's character or the
            /// key's Latin letter); false if there is none
            bool take(key k, modifiers mods = {}, char32_t ch = 0);
            [[nodiscard]] std::vector<press>& presses() noexcept { return m_presses; }

            /// Registers a focusable widget; `clicked`: a press landed in its bounds this frame. `disabled`: in order
            /// only (no Tab stop, mnemonic, click focus or default button), focus left on it not reported or
            /// remembered
            focus_result add(nk_hash window, std::uint64_t id, struct nk_rect bounds, const focus_options& options,
                             bool clicked, bool disabled = false);
            /// A widget takes the focus (from code, or a control's own logic): its window gets the keyboard, as on a
            /// click on it, unless it is a modal or an application popup (they have it while open); a focus left in
            /// another window is parked
            void focus(context& ui, nk_hash window, std::uint64_t id);
            /// What `window` gives the focus to when it gets the keyboard, the keyboard staying where it is (a window
            /// that comes up inactive: its initial focus)
            void remember(nk_hash window, std::uint64_t id) {
                if (window != 0 && !(m_focus.window == window)) {
                    m_remembered[window] = id;
                }
            }
            [[nodiscard]] bool focused(nk_hash window, std::uint64_t id) const noexcept {
                return m_focus == target{window, id} && !held(window);
            }
            /// Where the focused widget of `window` was registered last frame (none: no focus there)
            [[nodiscard]] std::optional<struct nk_rect> focused_bounds(nk_hash window) const noexcept {
                if (m_focus.window != window || held(window)) {
                    return std::nullopt;
                }
                for (const entry& e : m_prev_order) {
                    if (e.who == m_focus) {
                        return e.bounds;
                    }
                }
                return std::nullopt;
            }
            /// The focus is on a push button in `window` (it is then the default one)
            [[nodiscard]] bool button_focused(nk_hash window) const noexcept {
                if (m_focus.window != window || held(window)) {
                    return false;
                }
                for (const entry& e : m_prev_order) {
                    if (e.who == m_focus) {
                        return e.options.push_button;
                    }
                }
                return false;
            }

            struct target {
                nk_hash window{0};
                std::uint64_t id{0};
                friend bool operator==(const target&, const target&) = default;
            };
            struct entry {
                target who;
                struct nk_rect bounds{};
                focus_options options{};
            };


            /// The window keys go to: the top modal, else an open application popup,
            /// else the window last pressed or activated, else (before any) Nuklear's active window
            [[nodiscard]] nk_hash scope(context& ui) const;
            /// A control that takes text has the focus in the window with the keyboard
            [[nodiscard]] bool text_has_focus(context& ui) const;
            /// The focused control in the window with the keyboard uses Enter itself (focus_options::takes_enter)
            [[nodiscard]] bool enter_has_focus(context& ui) const;
            /// The Nuklear window keys go to (scope's, before its active child is asked)
            [[nodiscard]] nk_hash native_scope(context& ui) const;

        private:
            std::vector<press> m_queue;
            std::vector<press> m_presses;
            bool m_fed{false};
            bool m_alt_alone{false};
            nk_hash m_held_window{0}; ///< the window with the keyboard, its own Nuklear popup open

            target m_focus;
            target m_frame_start_focus;
            target m_mnemonic;
            std::optional<nkx::ui::text_focus> m_text_focus;
            std::vector<entry> m_order;
            std::vector<entry> m_prev_order;
            std::unordered_map<nk_hash, std::uint64_t> m_remembered;
            nk_hash m_key_window{0};  ///< the window last pressed or activated
            nk_hash m_seen_active{0}; ///< the framed window active at the last frame's start
            nk_hash m_last_scope{0};  ///< the window keys went to last frame
            nk_hash m_restore_pending{0}; ///< the scope whose remembered focus waits for its widget
    };
}
