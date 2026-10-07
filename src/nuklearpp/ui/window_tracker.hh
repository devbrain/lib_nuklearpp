#pragma once

/**
 * @file window_tracker.hh
 * @brief Framed windows (internal): which is active, the drag going on, the move outline, the cursor hint; the
 * windows kept on top and those a press doesn't activate
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/window.hh>
#include <nuklearpp/widget.hh>

#include "common.hh"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace nkx::ui {
    /// A window above `win` covers `p`. From the window itself: a lookup by name fails for a name longer than
    /// Nuklear keeps (NK_WINDOW_MAX_NAME)
    [[nodiscard]] bool covered_above(const nk_context* ctx, const struct nk_window* win, struct nk_vec2 p) noexcept;
    /// A window's open Nuklear popup (a core combo's list, a contextual menu, nk_popup_begin's), as Nuklear's own
    /// hover test counts it; or null
    [[nodiscard]] const struct nk_window* open_popup_of(const struct nk_window* w) noexcept;
    /// The topmost shown window at `p` (its bounds, a minimized window's title bar, or its open Nuklear popup), windows
    /// without input included; null over none
    [[nodiscard]] const struct nk_window* window_at(const nk_context* ctx, struct nk_vec2 p) noexcept;
    /// The toolkit's hit test (docs/design/toolkit.md §16.1): `p` is in `r`, in the visible part of the panel being
    /// built (its clip), in a window that takes input, and no window above covers it
    [[nodiscard]] bool hits(const nk_context* ctx, struct nk_rect r, struct nk_vec2 p) noexcept;
    /// The mouse over `r`, as core's results report it: in the window's visible part, not under another window
    /// (a menu, a drop-down list, a window above); `active`, a press that began on it still held. Nothing when
    /// `off` (a disabled control). The toolkit's controls and tool buttons report it (§21.4)
    [[nodiscard]] nkx::widget_result observed(const context& ui, struct nk_rect r, bool off);

    /// Moves `win` to the top of Nuklear's stacking order without focusing it (Nuklear's own way, as
    /// nk_window_set_focus does, also makes it the window Nuklear's input goes to)
    void raise_window(nk_context* ctx, struct nk_window* win) noexcept;

    class window_tracker {
        public:
            /// Saves the style a frame changes (§19.1); restore_frame_style puts it back after its nk_end. Frames are
            /// top-level only, so one is saved at a time
            void save_frame_style(const nk_context* ctx) {
                DEBUG_ENFORCE(!m_frame_style && "nkx::ui: a frame's style saved twice (a frame left unended)");
                const struct nk_style_window& w = ctx->style.window;
                m_frame_style = frame_style{w.padding, w.header.padding, w.header.label_padding, w.header.normal,
                                            w.header.hover, w.header.active};
            }
            void restore_frame_style(nk_context* ctx) noexcept {
                DEBUG_ENFORCE(m_frame_style && "nkx::ui: a frame's style restored but never saved");
                if (!m_frame_style) {
                    return;
                }
                const frame_style& f = *m_frame_style;
                struct nk_style_window& w = ctx->style.window;
                w.padding = f.padding;
                w.header.padding = f.header_padding;
                w.header.label_padding = f.label_padding;
                w.header.normal = f.normal;
                w.header.hover = f.hover;
                w.header.active = f.active;
                m_frame_style.reset();
            }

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

            /// Records a window shown this frame above the others (`on_top`), or that a press doesn't make active
            /// (`activates` false), or both
            void add_layered(nk_hash window, bool on_top, bool activates) {
                m_layered.push_back({window, on_top, activates});
            }
            /// `window` is kept on top (this frame or last)
            [[nodiscard]] bool on_top(nk_hash window) const noexcept;
            /// A press on `window` leaves the active window active (this frame or last)
            [[nodiscard]] bool activates(nk_hash window) const noexcept;
            /// No window above `win` but bars and windows kept on top (and hidden ones): Nuklear's read-only mark,
            /// which it puts on every window under the top one, comes only from them
            [[nodiscard]] bool under_layered_only(const struct nk_window* win) const noexcept;
            /// Takes Nuklear's read-only mark off `win` (being begun, under layered windows only), and hides from its
            /// widgets the mouse where a window above covers it (the pointer, a held button's press) until
            /// unmask_covered: a click on a bar doesn't reach the window under it
            void unmark_covered(nk_context* ctx, struct nk_window* win);
            void unmask_covered(nk_context* ctx) noexcept;
            /// Brings this frame's on-top windows above the others, in the order shown; Nuklear's input focus goes
            /// back to the active window if a window that doesn't activate took it
            void raise_on_top(nk_context* ctx) const;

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
            struct layered {
                nk_hash window{0};
                bool on_top{false};
                bool activates{true};
            };
            [[nodiscard]] const layered* find_layered(nk_hash window) const noexcept;

            /// The mouse as it was before unmark_covered hid parts of it
            struct saved_mouse {
                struct nk_vec2 pos{}, prev{};
                bool pos_hidden{false};
                std::array<struct nk_vec2, NK_BUTTON_MAX> clicked{};
                std::array<bool, NK_BUTTON_MAX> clicked_hidden{};
            };
            std::optional<saved_mouse> m_saved_mouse;
            /// The style a frame changes, saved to be restored after its nk_end (one at a time: frames are top-level only)
            struct frame_style {
                struct nk_vec2 padding, header_padding, label_padding;
                struct nk_style_item normal, hover, active;
            };
            std::optional<frame_style> m_frame_style;
            nk_hash m_capture{0}; ///< the window a held left press began in (it keeps the mouse: §17.1)
            bool m_capture_held{false}; ///< the left button was down last frame

            std::vector<record> m_frames, m_prev_frames;
            std::vector<layered> m_layered, m_prev_layered;
            nk_hash m_active{0};
            drag m_drag;
            bool m_cancelled{false};
            cursor_shape m_cursor{cursor_shape::arrow};
    };
}
