#pragma once

/**
 * @file keyboard_state.hh
 * @brief The toolkit's keyboard (internal): this frame's key presses, the focus, the Tab order, mnemonics
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/keyboard.hh>

#include <nuklearpp/layout.hh>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace nkx::ui {
    /// The window being built has its widgets disabled (nkx_disabled, or a control disabled by its options, which
    /// opens that scope): the toolkit's controls then take no mouse, keys or focus (docs/design/toolkit.md §15.3)
    [[nodiscard]] inline bool effectively_disabled(const nk_context* ctx) noexcept {
        return nkx::detail::is_disabled(ctx); // core's nkx::is_disabled (§22.1)
    }

    /// A modal is open and `root` (a window being built) is neither it nor an application popup above it: the popup
    /// layer hides the mouse from it (docs/design/toolkit.md §17.6)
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
            /// Before the popup layer: the window with the keyboard is held while its own Nuklear popup is open (§17.8)
            void hold(context& ui);
            /// `window` is held: its controls take no keys
            [[nodiscard]] bool held(nk_hash window) const noexcept { return window != 0 && window == m_held_window; }
            /// Tab, Shift+Tab and mnemonics, after the popup layer took the keys it wanted
            void navigate(context& ui);
            void end_frame();

            /// Keys have come from the backend or the application (else Enter falls back to Nuklear's)
            [[nodiscard]] bool fed() const noexcept { return m_fed; }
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
            /// another window is parked (docs/design/toolkit.md §17.2)
            void focus(context& ui, nk_hash window, std::uint64_t id);
            [[nodiscard]] bool focused(nk_hash window, std::uint64_t id) const noexcept {
                return m_focus == target{window, id} && !held(window);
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


            /// The window keys go to (docs/design/toolkit.md §16.1): the top modal, else an open application popup,
            /// else the window last pressed or activated, else (before any) Nuklear's active window
            [[nodiscard]] nk_hash scope(context& ui) const;

        private:
            std::vector<press> m_queue;
            std::vector<press> m_presses;
            bool m_fed{false};
            bool m_alt_alone{false};
            nk_hash m_held_window{0}; ///< the window with the keyboard, its own Nuklear popup open

            target m_focus;
            target m_frame_start_focus;
            target m_mnemonic;
            std::vector<entry> m_order;
            std::vector<entry> m_prev_order;
            std::unordered_map<nk_hash, std::uint64_t> m_remembered;
            nk_hash m_key_window{0};  ///< the window last pressed or activated
            nk_hash m_seen_active{0}; ///< the framed window active at the last frame's start
            nk_hash m_last_scope{0};  ///< the window keys went to last frame
    };
}
