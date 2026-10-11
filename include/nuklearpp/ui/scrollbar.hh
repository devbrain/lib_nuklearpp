#pragma once

/**
 * @file scrollbar.hh
 * @brief Scroll bars: two arrows, a track and a thumb, with the behavior in the toolkit and the drawing in a
 * painter.
 *
 * The arrows scroll by a line and the track by a page; both repeat while held with the mouse over them (after 12
 * frames, then every 3 frames). The thumb can be dragged; the position follows it live, or only when it is let go
 * (scrollbar_options::live_thumb). A look differs in its metrics (the thickness, the thumb's length, how far the
 * thumb overlaps the arrows) and in its scrollbar_painter.
 *
 * The bar's range and position are a scrollbar_state the caller keeps. There are two ways to use it:
 * - the widget, inside a window: nkx::ui::scrollbar(ui, state, bounds) reads the mouse and paints;
 * - the parts, for applications that read the mouse and paint at different times (a window manager):
 *   scrollbar_state::update, then scrollbar_state::paint.
 *
 * @code
 * nkx::ui::scrollbar_state bar{nkx::ui::scroll_axis::vertical};   // kept by the caller
 * bar.set_range(0, content_h - view_h, view_h, line_h);              // minimum, maximum, page, line
 * if (nkx::ui::scrollbar(ui, bar, nkx::rect{x, y, 16, view_h})) {   // inside a window
 *     scroll_y = bar.position();
 * }
 * @endcode
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <cstdint>

namespace nkx::ui {
    /**
     * @brief The direction a scroll bar runs in.
     *
     * `vertical`: the back arrow is at the top and the forward arrow at the bottom. `horizontal`: the back arrow is
     * at the left and the forward arrow at the right.
     */
    enum class scroll_axis : std::uint8_t { vertical, horizontal };

    /// What a look sets about its scroll bars' geometry (scrollbar_painter::metrics returns it).
    struct scrollbar_metrics {
        float thickness{16};      ///< The bar's width across, in pixels; also the length of each arrow along it.
        /// The thumb's length in pixels: 0 makes it proportional to the page (Windows 95); any other value fixes it
        /// (Windows 3.1 uses the thickness).
        float thumb_length{0};
        float min_thumb{8};       ///< The shortest a proportional thumb gets, in pixels.
        /// How far the thumb's track extends over the arrows' inner ends, in pixels (Windows 3.1's thumb covers the
        /// arrows' 1-pixel edges).
        float overlap{0};
    };

    /**
     * @brief The parts of a scroll bar, as the mouse finds them and the painter is told which is held.
     *
     * `none`: no part (outside the bar, or the track when there is no thumb). `back` and `forward`: the arrows.
     * `page_back` and `page_forward`: the track before and after the thumb. `thumb`: the thumb.
     */
    enum class scroll_part : std::uint8_t { none, back, forward, page_back, page_forward, thumb };

    /// What a scroll bar painter is told to draw a bar (scrollbar_state::view computes it).
    struct scrollbar_view {
        nkx::rect bounds{};                     ///< The whole bar, in screen coordinates.
        scroll_axis axis{scroll_axis::vertical}; ///< The direction the bar runs in.
        bool enabled{false};          ///< There is something to scroll (the range is not empty).
        /// The back arrow. When the bar is shorter than two thicknesses, each arrow takes half of it.
        nkx::rect back{};
        nkx::rect forward{};          ///< The forward arrow, sized as `back` is.
        nkx::rect thumb{};       ///< The thumb; empty when there is none (nothing to scroll, or no room for it).
        /// The arrow or track part held with the mouse, while the mouse is over it; scroll_part::none otherwise
        /// (and while the thumb is held: see `dragging`).
        scroll_part pressed{scroll_part::none};
        bool dragging{false};         ///< The thumb is held with the mouse.
    };

    /**
     * @brief Draws scroll bars for a look; the default implementation draws a flat bar.
     *
     * A look derives from it, overrides what differs and installs it with context::set_scrollbar_painter. The
     * toolkit's bars (nkx::ui::scrollbar, icon views, MDI areas) draw through the context's painter.
     */
    class NKX_UI_EXPORT scrollbar_painter {
        public:
            virtual ~scrollbar_painter();
            /**
             * @brief Returns the look's scroll bar geometry.
             * @param theme The theme in effect.
             * @return The metrics; the default implementation returns a default-constructed scrollbar_metrics.
             */
            [[nodiscard]] virtual scrollbar_metrics metrics(const resolved_theme& theme) const;
            /**
             * @brief Draws one bar.
             *
             * The default draws a flat track, the arrows and the thumb as boxes in the theme's thumb color (a held
             * part in the selection color) and the arrows' triangles (grayed when the bar is not enabled).
             * @param c The canvas to draw on.
             * @param v The bar's parts and state.
             * @param theme The theme in effect.
             */
            virtual void paint(const nkx::canvas& c, const scrollbar_view& v, const resolved_theme& theme) const;
            /**
             * @brief Draws the square corner between a vertical and a horizontal bar.
             * @param c The canvas to draw on.
             * @param bounds The corner, in screen coordinates.
             * @param theme The theme in effect.
             */
            virtual void corner(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& theme) const;
    };

    /// Returns the toolkit's default scroll bar painter (a static object, valid for the program's lifetime).
    [[nodiscard]] NKX_UI_EXPORT const scrollbar_painter& default_scrollbar_painter();

    /// How a scroll bar reacts to the mouse.
    struct scrollbar_options {
        /// The position follows a dragged thumb while it moves; false sets the position only when the thumb is let
        /// go, as Program Manager's bars do.
        bool live_thumb{true};
    };

    /**
     * @brief A scroll bar's state: its range, page, line and position, and what the mouse holds. Plain data the
     * caller keeps (a window's two bars, a list's one).
     *
     * Positions are integers in the caller's units (usually pixels of content). The range is
     * [minimum, maximum]: the position is the first unit shown, so `maximum` is the content's length less the
     * page's.
     */
    class NKX_UI_EXPORT scrollbar_state {
        public:
            /// Makes a bar along `axis`, with an empty range at position 0.
            explicit scrollbar_state(scroll_axis axis = scroll_axis::vertical) noexcept
                : m_axis(axis) {
            }

            /**
             * @brief Sets the range of positions, the page and the line; the position is clamped into the new
             * range.
             * @param minimum The first position.
             * @param maximum The last position; a value below `minimum` is taken as `minimum` (nothing to scroll).
             * @param page What the track scrolls, and the part of the content shown (it sizes a proportional
             * thumb); at least 1.
             * @param line What an arrow scrolls; at least 1.
             */
            void set_range(int minimum, int maximum, int page, int line) noexcept;
            /// Returns the current position, within [minimum, maximum].
            [[nodiscard]] int position() const noexcept { return m_position; }
            /// Sets the position, clamped to the range.
            void set_position(int p) noexcept;
            /// Scrolls by `n` lines (negative: back), as the arrows and the wheel do; the position stays in range.
            void scroll_lines(int n) noexcept { set_position(m_position + n * m_line); }
            /**
             * @brief Scrolls by the least amount that shows [position, position + length) within the page, as a
             * list scrolls its selected row into view.
             *
             * When the span starts before the page, it scrolls back to `position`; when it ends after the page, it
             * scrolls forward until its end shows; otherwise the position stays.
             * @param position The span's start, in positions.
             * @param length The span's length; 1 by default.
             */
            void scroll_into_view(int position, int length = 1) noexcept {
                if (position < m_position) {
                    set_position(position);
                } else if (position + length > m_position + m_page) {
                    set_position(position + length - m_page);
                }
            }
            /// Returns true if there is something to scroll (maximum > minimum).
            [[nodiscard]] bool enabled() const noexcept { return m_maximum > m_minimum; }
            /// Returns true while a press that started on the bar is held.
            [[nodiscard]] bool captured() const noexcept { return m_hold != scroll_part::none; }
            /**
             * @brief Lets a held press go without its release.
             *
             * Nothing more happens for it: a thumb dragged with scrollbar_options::live_thumb off keeps the
             * position it had before the drag, and scrolling already done by a live thumb, an arrow or the track
             * stays. The widget forms call it while disabled or under a modal.
             */
            void cancel() noexcept { m_hold = scroll_part::none; }
            /// Returns the direction the bar runs in.
            [[nodiscard]] scroll_axis axis() const noexcept { return m_axis; }

            /**
             * @brief Feeds the mouse to the bar at `bounds`, with no rules applied: the caller decides what the bar
             * may see.
             *
             * A press on an arrow or the track scrolls at once and then repeats while held over that part; a press
             * on the thumb starts a drag. Call it every frame while the bar shows: held parts repeat by frames, and
             * a release is seen as `down` turning false.
             * @param bounds The bar, in screen coordinates.
             * @param m The look's metrics.
             * @param mouse The mouse position, in screen coordinates.
             * @param pressed The left button went down this frame (ignored outside the bar or when not enabled).
             * @param down The left button is held.
             * @param options How a dragged thumb moves the position.
             * @return True if the position changed.
             */
            bool update(nkx::rect bounds, const scrollbar_metrics& m, nkx::point mouse, bool pressed,
                        bool down, const scrollbar_options& options = {});
            /**
             * @brief Feeds the mouse to the bar at `bounds` through the toolkit's input rules, inside the window
             * being built; nkx::ui::scrollbar is this followed by paint.
             *
             * A left press counts only where the window's visible part is and no other window covers it, and not
             * in a read-only window (under a popup or modal). In a disabled scope, or when a modal is open over the
             * window, a held press is cancelled (see cancel()). Uses the context's scroll bar painter's metrics.
             * @param ui The toolkit context.
             * @param bounds The bar, in screen coordinates.
             * @param options How a dragged thumb moves the position.
             * @return True if the position changed.
             * @pre A window is being built: a debug build fails a check; a release build returns false.
             */
            bool update(context& ui, nkx::rect bounds, const scrollbar_options& options = {});
            /**
             * @brief As above, with metrics of the caller's (a look of its own).
             * @param ui The toolkit context.
             * @param bounds The bar, in screen coordinates.
             * @param m The metrics to lay the bar out with.
             * @param options How a dragged thumb moves the position.
             * @return True if the position changed.
             * @pre A window is being built: a debug build fails a check; a release build returns false.
             */
            bool update(context& ui, nkx::rect bounds, const scrollbar_metrics& m, const scrollbar_options& options = {});

            /**
             * @brief Scrolls the bar by the mouse wheel while the mouse is over `area` (the view the bar scrolls),
             * by the toolkit's input rules, inside the window being built.
             *
             * The wheel counts only over the window's visible part where no other window covers it, not in a
             * disabled scope and not under a modal. Turning the wheel up scrolls back. A vertical bar follows the
             * wheel's vertical turns; a horizontal one its horizontal turns, else its vertical ones. Fractions of a
             * line (a touchpad's small turns) add up across frames until they make a whole line; turning the other
             * way drops what was left over.
             * @param ui The toolkit context.
             * @param area The region the wheel acts over, in screen coordinates.
             * @param lines The lines a notch scrolls.
             * @return True if the position changed.
             * @pre A window is being built: a debug build fails a check; a release build returns false.
             */
            bool wheel(context& ui, nkx::rect area, int lines = 3);

            /**
             * @brief Returns the bar's parts at `bounds`, as the painter gets them.
             * @param bounds The bar, in screen coordinates.
             * @param m The look's metrics.
             */
            [[nodiscard]] scrollbar_view view(nkx::rect bounds, const scrollbar_metrics& m) const;

            /**
             * @brief Paints the bar at `bounds` with the context's scroll bar painter, its theme and its metrics.
             * @param ui The toolkit context.
             * @param c The canvas: the window being built's, or any other.
             * @param bounds The bar, in screen coordinates.
             */
            void paint(const context& ui, const nkx::canvas& c, nkx::rect bounds) const;
            /**
             * @brief Paints the bar with a painter, theme and metrics of the caller's (a look painting outside a
             * frame).
             * @param painter The painter to draw with.
             * @param theme The theme to draw with.
             * @param c The canvas to draw on.
             * @param bounds The bar, in screen coordinates.
             * @param metrics The metrics to lay the bar out with.
             */
            void paint(const scrollbar_painter& painter, const resolved_theme& theme, const nkx::canvas& c,
                       nkx::rect bounds, const scrollbar_metrics& metrics) const;

        private:
            [[nodiscard]] float length(struct nk_rect r) const noexcept;
            [[nodiscard]] float along(struct nk_rect r, struct nk_vec2 p) const noexcept;
            [[nodiscard]] float arrow_length(struct nk_rect r, const scrollbar_metrics& m) const noexcept;
            [[nodiscard]] float thumb_size(struct nk_rect r, const scrollbar_metrics& m) const noexcept; ///< 0: none
            [[nodiscard]] float thumb_start(struct nk_rect r, const scrollbar_metrics& m) const noexcept;
            [[nodiscard]] float thumb_room(struct nk_rect r, const scrollbar_metrics& m) const noexcept;
            [[nodiscard]] float thumb_offset(struct nk_rect r, const scrollbar_metrics& m) const noexcept;
            [[nodiscard]] int position_for(struct nk_rect r, const scrollbar_metrics& m, float offset) const noexcept;
            [[nodiscard]] scroll_part part_at(struct nk_rect r, const scrollbar_metrics& m, float a) const noexcept;
            void step(scroll_part part) noexcept;

            scroll_axis m_axis;
            float m_wheel_rest{0}; ///< the wheel's turns not yet a whole line (wheel), in lines
            int m_minimum{0};
            int m_maximum{0};
            int m_page{1};
            int m_line{1};
            int m_position{0};
            scroll_part m_hold{scroll_part::none};
            bool m_inside{false};    ///< the held arrow or track part is under the mouse
            int m_repeat{0};         ///< frames until the next repeat
            float m_drag_offset{0};  ///< the mouse's offset into the thumb
            float m_thumb_at{0};     ///< a thumb dragged with live_thumb off: its offset, until the release
            bool m_live{true};
    };

    /// Returns the metrics of the context's scroll bar painter, for its current theme.
    [[nodiscard]] NKX_UI_EXPORT scrollbar_metrics current_scrollbar_metrics(const context& ui);

    /**
     * @brief The scroll bar widget: a bar at `bounds` in the window being built, reading the mouse and painting.
     *
     * It is scrollbar_state::update(ui, bounds, options) followed by scrollbar_state::paint(ui, ...): it takes a
     * press only where the window shows, no window above covers it and the window is not read-only (under a popup
     * or modal), and it cancels a held press while disabled or under a modal. It does not handle the wheel: see
     * scrollbar_state::wheel.
     * @param ui The toolkit context.
     * @param state The bar's state, kept by the caller.
     * @param bounds The bar, in screen coordinates.
     * @param options How a dragged thumb moves the position.
     * @return True if the position changed.
     * @pre A window is being built: a debug build fails a check; a release build returns false and paints nothing.
     */
    NKX_UI_EXPORT bool scrollbar(context& ui, scrollbar_state& state, nkx::rect bounds,
                                 const scrollbar_options& options = {});
}
