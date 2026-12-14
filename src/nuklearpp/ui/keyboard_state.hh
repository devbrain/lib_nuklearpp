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
            /// A text field of the toolkit's, control `owner`, has the keyboard of Nuklear window `w`, the one being
            /// built (its edit state names the field): the toolkit's while Nuklear's state holds it and the control
            /// is there. Not in a Nuklear popup (its keys aren't its window's)
            void own_field(const struct nk_window& w, nk_hash window, std::uint64_t owner) {
                if (w.parent == nullptr && w.edit.active != 0) {
                    owned_keys& o = m_owned[w.name];
                    o.field = w.edit.name;
                    o.field_owner = {window, owner};
                }
            }
            /// A property of the toolkit's (a property grid's number row) is typed into or dragged in Nuklear window
            /// `w`, the one being built: the toolkit's while Nuklear's state holds it (as own_field's field)
            void own_property(const struct nk_window& w) {
                if (w.parent == nullptr && w.property.active != 0) {
                    m_owned[w.name].property = w.property.name;
                }
            }
            /// Nuklear window `w` has its keyboard on a core widget: a text field or a property the toolkit didn't
            /// place (a click on it took the keys, or the application gave them)
            [[nodiscard]] bool core_has_keys(const struct nk_window& w) const noexcept;
            /// The focus leaves `window`'s controls, the window keeping it (a core widget there took the keys): a
            /// click, Tab, a mnemonic or set_focus focuses one again
            void drop_focus(nk_hash window) noexcept {
                if (m_focus.window == window && window != 0) {
                    m_focus.id = no_control;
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
            /// What has the keys in the window with the keyboard uses Enter itself: its focused control
            /// (focus_options::takes_enter), or a core field typed into that told it does (a multi-line nkx::edit)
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
            /// What holds a Nuklear window's keys: its text field, its property (Nuklear's identities)
            struct key_holder {
                std::optional<nk_hash> field;
                std::optional<nk_hash> property;
                friend bool operator==(const key_holder&, const key_holder&) = default;
            };
            /// What the toolkit placed with a Nuklear window's keys (and its text field's control)
            struct owned_keys {
                std::optional<nk_hash> field;
                target field_owner;
                std::optional<nk_hash> property;
            };
            std::unordered_map<nk_hash, owned_keys> m_owned; ///< a Nuklear window's
            /// The control a request focused since settle_core_keys ran last (Tab, a mnemonic, a click, focus())
            target m_chosen;
            /// A request for a window's control while the window hadn't the keyboard (focus() then, or one parked
            /// before it settled): it counts once the window has it, unless a core widget took the window's keys
            /// since (`core`: the core widget with them when it was made)
            struct later_request {
                std::uint64_t id{0};
                key_holder core;
            };
            std::unordered_map<nk_hash, later_request> m_chosen_later;

            /// The focus of a window none of whose controls has it: a core widget there took the keys
            static constexpr std::uint64_t no_control = ~std::uint64_t{0};

            /// navigate() without the core widgets: a window's focus kept, restored, moved by Tab or a mnemonic
            void move_focus(context& ui);
            /// At the end of navigate(): while a core widget has a window's keys, the window's controls haven't the
            /// focus (it stays on none, remembered so), unless a request focused one since (Tab, a mnemonic, a click,
            /// focus()): it takes the keys back from the core widget (a property typed into ends, its text committed)
            void settle_core_keys(context& ui);
            /// A core widget has the keys of `window` (a logical window, shown)
            [[nodiscard]] bool core_typing(context& ui, nk_hash window) const;
            /// What of Nuklear window `w`'s holds its keys that the toolkit didn't place
            [[nodiscard]] key_holder core_keys(const struct nk_window& w) const noexcept;
            /// `id`, a request for a control of `window`, counts once the window has the keyboard
            void choose_later(context& ui, nk_hash window, std::uint64_t id);
            /// The focus leaves its window, which remembers its control (none focused: the one it had before stays)
            /// and a request for it not settled yet
            void park_focus(context& ui);
            nk_hash m_key_window{0};  ///< the window last pressed or activated
            nk_hash m_seen_active{0}; ///< the framed window active at the last frame's start
            nk_hash m_last_scope{0};  ///< the window keys went to last frame
            nk_hash m_restore_pending{0}; ///< the scope whose remembered focus waits for its widget
    };
}
