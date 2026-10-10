#pragma once

/**
 * @file scrollbar.hh
 * @brief Scroll bars: two arrows, a track and a thumb; the toolkit does the behavior, a painter draws them
 * (docs/design/toolkit.md §7.6)
 *
 * The arrows scroll a line and repeat while held; the track pages and repeats; the thumb drags, the position
 * following it live or on release. A look's differences are metrics (thickness, the thumb's length, how far it
 * overlaps the arrows) and its painter.
 *
 * Two forms. The widget, inside a window: `nkx::ui::scrollbar(ui, state, bounds)` handles the mouse and paints.
 * The parts, for applications that handle the mouse and paint at different times (a window manager):
 * `state.update(...)`, then `state.paint(...)`.
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <cstdint>

namespace nkx::ui {
    enum class scroll_axis : std::uint8_t { vertical, horizontal };

    /// What a look sets about its scroll bars
    struct scrollbar_metrics {
        float thickness{16};      ///< the bar's width across, and the arrows' length along it
        float thumb_length{0};    ///< 0: proportional to the page (Windows 95); else fixed (Windows 3.1: the thickness)
        float min_thumb{8};       ///< a proportional thumb's shortest
        float overlap{0};         ///< the thumb over the arrows' ends (Windows 3.1: their 1-pixel edge)
    };

    /// The parts of a scroll bar
    enum class scroll_part : std::uint8_t { none, back, forward, page_back, page_forward, thumb };

    /// What a scroll bar painter is told
    struct scrollbar_view {
        nkx::rect bounds{};
        scroll_axis axis{scroll_axis::vertical};
        bool enabled{false};          ///< something to scroll
        nkx::rect back{};        ///< the arrows (halves of the bar when it is shorter than two of them)
        nkx::rect forward{};
        nkx::rect thumb{};       ///< empty: no thumb (disabled, or the bar too short)
        scroll_part pressed{scroll_part::none}; ///< the part held with the mouse over it
        bool dragging{false};         ///< the thumb is held
    };

    class NKX_UI_EXPORT scrollbar_painter {
        public:
            virtual ~scrollbar_painter();
            [[nodiscard]] virtual scrollbar_metrics metrics(const resolved_theme& theme) const;
            virtual void paint(const nkx::canvas& c, const scrollbar_view& v, const resolved_theme& theme) const;
            /// The corner between a vertical and a horizontal bar
            virtual void corner(const nkx::canvas& c, struct nk_rect bounds, const resolved_theme& theme) const;
    };

    [[nodiscard]] NKX_UI_EXPORT const scrollbar_painter& default_scrollbar_painter();

    struct scrollbar_options {
        bool live_thumb{true}; ///< the position follows a dragged thumb (false: on its release, as Program Manager)
    };

    /**
     * @brief A scroll bar's state: its range and position, and what the mouse holds. Plain data the caller keeps
     * (a window's two bars, a list's one).
     */
    class NKX_UI_EXPORT scrollbar_state {
        public:
            explicit scrollbar_state(scroll_axis axis = scroll_axis::vertical) noexcept
                : m_axis(axis) {
            }

            /// The positions [minimum, maximum] (maximum = minimum: nothing to scroll), a page and a line
            void set_range(int minimum, int maximum, int page, int line) noexcept;
            [[nodiscard]] int position() const noexcept { return m_position; }
            void set_position(int p) noexcept;
            /// Scrolls `n` lines (negative: back), as the arrows and the wheel do
            void scroll_lines(int n) noexcept { set_position(m_position + n * m_line); }
            /// Scrolls by the least so that [position, position + length) shows (a page holds it), as a list's
            /// selected row (§30.7)
            void scroll_into_view(int position, int length = 1) noexcept {
                if (position < m_position) {
                    set_position(position);
                } else if (position + length > m_position + m_page) {
                    set_position(position + length - m_page);
                }
            }
            [[nodiscard]] bool enabled() const noexcept { return m_maximum > m_minimum; }
            /// A press that started on the bar is held
            [[nodiscard]] bool captured() const noexcept { return m_hold != scroll_part::none; }
            /// Lets a held press go without its release: a thumb dragged with live_thumb off keeps the position it
            /// had (docs/design/toolkit.md §16.2)
            void cancel() noexcept { m_hold = scroll_part::none; }
            [[nodiscard]] scroll_axis axis() const noexcept { return m_axis; }

            /**
             * The mouse on the bar at `bounds`: `pressed` this frame, `down` held. Call it every frame while the bar
             * shows (held parts repeat by frames). True if the position changed.
             */
            bool update(nkx::rect bounds, const scrollbar_metrics& m, nkx::point mouse, bool pressed,
                        bool down, const scrollbar_options& options = {});
            /**
             * The mouse through the toolkit's rules (docs/design/toolkit.md §22.3), inside the window being built:
             * a press where the window shows and nothing covers it; a held press cancelled under a modal or in a
             * disabled scope. With the context's metrics, or the caller's (a look of its own). nkx::ui::scrollbar is
             * this and the paint
             */
            bool update(context& ui, nkx::rect bounds, const scrollbar_options& options = {});
            bool update(context& ui, nkx::rect bounds, const scrollbar_metrics& m, const scrollbar_options& options = {});

            /// The wheel over `area` (the view the bar scrolls) scrolls the bar by `lines` a notch, by the toolkit's rules
            /// (the hit test, a modal, a disabled scope), in the window being built (§26.3). True if it moved
            bool wheel(context& ui, nkx::rect area, int lines = 3);

            /// The bar's parts at `bounds`, as the painter gets them
            [[nodiscard]] scrollbar_view view(nkx::rect bounds, const scrollbar_metrics& m) const;

            /// Paints the bar at `bounds` with the context's scroll bar painter (in the window being built, or any
            /// canvas)
            void paint(const context& ui, const nkx::canvas& c, nkx::rect bounds) const;
            /// The same with a painter of one's own, its theme and metrics (a look painting outside a frame)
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

    /// The context's scroll bar painter's metrics
    [[nodiscard]] NKX_UI_EXPORT scrollbar_metrics current_scrollbar_metrics(const context& ui);

    /**
     * The widget: a scroll bar at `bounds` (screen coordinates) in the window being built. It takes the mouse
     * when the window does (not under a popup or modal, not outside the window's visible part), and paints. True
     * if the position changed.
     */
    NKX_UI_EXPORT bool scrollbar(context& ui, scrollbar_state& state, nkx::rect bounds,
                                 const scrollbar_options& options = {});
}
