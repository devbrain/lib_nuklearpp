#pragma once

/**
 * @file window_tracker.hh
 * @brief Framed windows (internal): which is active, the drag going on, the move outline, the cursor hint
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/window.hh>

#include <cstdint>
#include <vector>

namespace nkx::ui {
    class window_tracker {
        public:
            /// Before the popup layer: a keyboard move or size takes Escape; the active window is kept valid
            void begin_frame(context& ui);
            /// Draws the outline of an outline drag
            void end_frame(context& ui);

            struct record {
                nk_hash window{0};
                struct nk_rect bounds{};
                struct nk_rect system_box{};
                bool outline{false}; ///< it moves by an outline
                bool sizable{false};
            };
            /// Records a framed window shown this frame
            void add(const record& r) { m_frames.push_back(r); }
            /// This frame's record of `window`, else last frame's, or null
            [[nodiscard]] const record* find(nk_hash window) const noexcept {
                for (const auto* list : {&m_frames, &m_prev_frames}) {
                    for (const record& r : *list) {
                        if (r.window == window) {
                            return &r;
                        }
                    }
                }
                return nullptr;
            }
            /// Last frame's framed windows (snapping targets)
            [[nodiscard]] const std::vector<record>& previous() const noexcept { return m_prev_frames; }

            [[nodiscard]] nk_hash active() const noexcept { return m_active; }
            void set_active(nk_hash window) noexcept { m_active = window; }

            enum class drag_kind : std::uint8_t { none, move, size, button, keyboard_move, keyboard_size };
            struct drag {
                drag_kind kind{drag_kind::none};
                nk_hash window{0};
                frame_part grip{frame_part::none}; ///< the border sized, or the button pressed
                struct nk_rect start{};            ///< the bounds at the press
                struct nk_vec2 press{};            ///< the mouse at the press
                struct nk_rect current{};          ///< where the drag has the window now
                bool inside{false};                ///< a button drag: the mouse is over the button
                bool outline{false};               ///< the window waits for the release; an outline shows `current`
                struct nk_vec2 last_mouse{};       ///< keyboard moves: the mouse moves it too
            };
            [[nodiscard]] drag& dragging() noexcept { return m_drag; }
            /// Escape was pressed during a keyboard move or size (it cancels)
            [[nodiscard]] bool cancelled() const noexcept { return m_cancelled; }

            void set_cursor(cursor_shape c) noexcept { m_cursor = c; }
            [[nodiscard]] cursor_shape cursor() const noexcept { return m_cursor; }

        private:
            std::vector<record> m_frames, m_prev_frames;
            nk_hash m_active{0};
            drag m_drag;
            bool m_cancelled{false};
            cursor_shape m_cursor{cursor_shape::arrow};
    };
}
