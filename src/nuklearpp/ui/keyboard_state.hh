#pragma once

/**
 * @file keyboard_state.hh
 * @brief The toolkit's keyboard (internal): this frame's key presses, the focus, the Tab order, mnemonics
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/keyboard.hh>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace nkx::ui {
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
            /// Tab, Shift+Tab and mnemonics, after the popup layer took the keys it wanted
            void navigate(context& ui);
            void end_frame();

            /// Keys have come from the backend or the application (else Enter falls back to Nuklear's)
            [[nodiscard]] bool fed() const noexcept { return m_fed; }
            /// Uses up a press of `k` with exactly `mods` (and `ch`, for key::character: the layout's character or the
            /// key's Latin letter); false if there is none
            bool take(key k, modifiers mods = {}, char32_t ch = 0);
            [[nodiscard]] std::vector<press>& presses() noexcept { return m_presses; }

            /// Registers a focusable widget; `clicked`: a press landed in its bounds this frame
            focus_result add(nk_hash window, std::uint64_t id, struct nk_rect bounds, const focus_options& options,
                             bool clicked);
            void focus(nk_hash window, std::uint64_t id) noexcept { m_focus = {window, id}; }
            [[nodiscard]] bool focused(nk_hash window, std::uint64_t id) const noexcept {
                return m_focus == target{window, id};
            }
            /// The focus is on a push button in `window` (it is then the default one)
            [[nodiscard]] bool button_focused(nk_hash window) const noexcept {
                if (m_focus.window != window) {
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


            /// The window keys go to: the top modal's, else Nuklear's active window
            [[nodiscard]] static nk_hash scope(context& ui);

        private:
            std::vector<press> m_queue;
            std::vector<press> m_presses;
            bool m_fed{false};
            bool m_alt_alone{false};

            target m_focus;
            target m_frame_start_focus;
            target m_mnemonic;
            std::vector<entry> m_order;
            std::vector<entry> m_prev_order;
            std::unordered_map<nk_hash, std::uint64_t> m_remembered;
    };
}
