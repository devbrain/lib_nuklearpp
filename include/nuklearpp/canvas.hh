//
// Created by igor on 04/10/2026.
//

#pragma once

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string_view>
#include <type_traits>
#include <vector>

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// Options of rectangles: `c.stroke_rect(r, blue, {.thickness = 3, .rounding = 10})`
    struct shape_options {
        float thickness = 1.0f; ///< outlines only
        float rounding = 0.0f;  ///< corner radius
    };

    /// Options of the strokes that aren't rectangles (lines, curves, circles, arcs, triangles, polylines): as
    /// shape_options without the rounding (§25.5)
    struct stroke_options {
        float thickness = 1.0f;
    };

    /// Options of nkx::canvas::text
    struct canvas_text_options {
        font_ref font{}; ///< default: the style's font (Nuklear's, by reference or pointer, or a backend's)
        nkx::optional<nkx::color> background{};   ///< default: transparent
        /// Where in `rect` the text goes (an axis left out: left, top: as Nuklear draws it); §30.6
        flags<nkx::align> align{};
    };

    namespace detail {
        /// A reused buffer of x, y pairs for polylines and polygons
        [[nodiscard]] inline std::vector <float>& point_buffer() {
            thread_local std::vector <float> points;
            return points;
        }

        /// A range of points (any point type; not rectangles: §23.1)
        template<typename Range>
        concept point_range = std::ranges::input_range <const Range> &&
                              std::convertible_to <std::ranges::range_value_t <const Range>, nkx::point>;
    }

    /**
     * @brief A scissor that limits the canvas's drawing to a rectangle, restoring the previous one at the end of the scope.
     *
     * The rectangle replaces the current clip: it can be smaller than the panel, or larger (to draw over a panel's edge).
     */
    class [[nodiscard]] clip_scope {
        public:
            clip_scope(struct nk_command_buffer* buffer, struct nk_rect clip)
                : m_buffer(buffer),
                  m_saved(buffer->clip) {
                nk_push_scissor(m_buffer, clip);
            }

            ~clip_scope() {
                nk_push_scissor(m_buffer, m_saved);
            }

            clip_scope(const clip_scope&) = delete;
            clip_scope& operator =(const clip_scope&) = delete;

        private:
            struct nk_command_buffer* m_buffer;
            struct nk_rect m_saved;
    };

    /**
     * @brief Draws shapes, text and images on the current window (or the group being built, which clips them).
     *
     * @code
     * nkx::canvas c(ctx, origin);                 // coordinates relative to `origin`; nkx::canvas(ctx): screen coordinates
     * c.fill_rect({15, 15, 210, 210}, nk_rgb(247, 230, 154), {.rounding = 5});
     * c.fill_circle({70, 300}, 50, nk_rgb(255, 0, 0));
     * c.line({15, 10}, {200, 10}, nk_rgb(189, 45, 75), {.thickness = 2});
     * c.text({30, 30, 150, 20}, nk_rgb(0, 0, 0), "Score: ", score);
     * @endcode
     *
     * A light handle: copy it freely. Points, rectangles and colors are any geometry or color type. Drawing doesn't
     * take a layout cell; to draw inside a cell use nkx::custom_widget, or nkx_space for free placement. Shapes entirely
     * outside the clip are skipped.
     */
    class canvas {
        public:
            /// Screen coordinates
            explicit canvas(context_ref ctx)
                : canvas(ctx, nk_vec2(0, 0)) {
            }

            /// Coordinates relative to `origin`
            canvas(context_ref ctx, nkx::point origin)
                : m_ctx(ctx),
                  m_buffer(begin_canvas(ctx)),
                  m_origin(origin) {
            }

            /// Coordinates relative to a rectangle's top-left corner (a cell's, a space's)
            canvas(context_ref ctx, nkx::rect area)
                : canvas(ctx, area.position()) {
            }

            [[nodiscard]] struct nk_command_buffer* native() const noexcept { return m_buffer; }
            [[nodiscard]] nkx::point origin() const noexcept { return m_origin; }

            // ---------------------------------------------------------------- rectangles

            template<detail::color_like C>
            void fill_rect(nkx::rect rect, const C& color, const shape_options& options = {}) const {
                nk_fill_rect(m_buffer, screen(rect), options.rounding, detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void stroke_rect(nkx::rect rect, const C& color, const shape_options& options = {}) const {
                nk_stroke_rect(m_buffer, screen(rect), options.rounding, options.thickness, detail::to_nk_color(color));
            }

            /// A rectangle shaded between a color for each side
            template<detail::color_like C1, detail::color_like C2, detail::color_like C3, detail::color_like C4>
            void fill_rect_gradient(nkx::rect rect, const C1& left, const C2& top, const C3& right,
                                    const C4& bottom) const {
                nk_fill_rect_multi_color(m_buffer, screen(rect), detail::to_nk_color(left), detail::to_nk_color(top),
                                         detail::to_nk_color(right), detail::to_nk_color(bottom));
            }

            // ---------------------------------------------------------------- circles and ellipses

            template<detail::color_like C>
            void fill_circle(nkx::point center, float radius, const C& color) const {
                nk_fill_circle(m_buffer, circle_box(center, radius), detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void stroke_circle(nkx::point center, float radius, const C& color, const stroke_options& options = {}) const {
                nk_stroke_circle(m_buffer, circle_box(center, radius), options.thickness, detail::to_nk_color(color));
            }

            /// The ellipse inside `rect` (Nuklear's own form of a circle)
            template<detail::color_like C>
            void fill_ellipse(nkx::rect rect, const C& color) const {
                nk_fill_circle(m_buffer, screen(rect), detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void stroke_ellipse(nkx::rect rect, const C& color, const stroke_options& options = {}) const {
                nk_stroke_circle(m_buffer, screen(rect), options.thickness, detail::to_nk_color(color));
            }

            /// A pie slice from angle `from` to `to`, in radians
            template<detail::color_like C>
            void fill_arc(nkx::point center, float radius, float from, float to, const C& color) const {
                const struct nk_vec2 c = screen_point(center);
                nk_fill_arc(m_buffer, c.x, c.y, radius, from, to, detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void stroke_arc(nkx::point center, float radius, float from, float to, const C& color,
                            const stroke_options& options = {}) const {
                const struct nk_vec2 c = screen_point(center);
                nk_stroke_arc(m_buffer, c.x, c.y, radius, from, to, options.thickness, detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- lines and triangles

            template<detail::color_like C>
            void line(nkx::point from, nkx::point to, const C& color, const stroke_options& options = {}) const {
                const struct nk_vec2 a = screen_point(from);
                const struct nk_vec2 b = screen_point(to);
                nk_stroke_line(m_buffer, a.x, a.y, b.x, b.y, options.thickness, detail::to_nk_color(color));
            }

            /// A Bezier curve from `from` to `to`, shaped by two control points
            template<detail::color_like C>
            void curve(nkx::point from, nkx::point control0, nkx::point control1, nkx::point to, const C& color,
                       const stroke_options& options = {}) const {
                const struct nk_vec2 a = screen_point(from);
                const struct nk_vec2 c0 = screen_point(control0);
                const struct nk_vec2 c1 = screen_point(control1);
                const struct nk_vec2 b = screen_point(to);
                nk_stroke_curve(m_buffer, a.x, a.y, c0.x, c0.y, c1.x, c1.y, b.x, b.y, options.thickness,
                                detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void fill_triangle(nkx::point a, nkx::point b, nkx::point c, const C& color) const {
                const struct nk_vec2 p0 = screen_point(a);
                const struct nk_vec2 p1 = screen_point(b);
                const struct nk_vec2 p2 = screen_point(c);
                nk_fill_triangle(m_buffer, p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, detail::to_nk_color(color));
            }

            template<detail::color_like C>
            void stroke_triangle(nkx::point a, nkx::point b, nkx::point c, const C& color, const stroke_options& options = {}) const {
                const struct nk_vec2 p0 = screen_point(a);
                const struct nk_vec2 p1 = screen_point(b);
                const struct nk_vec2 p2 = screen_point(c);
                nk_stroke_triangle(m_buffer, p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, options.thickness, detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- polylines and polygons

            /// Connected lines through `points` (any range of points)
            template<detail::point_range Points, detail::color_like C>
            void polyline(const Points& points, const C& color, const stroke_options& options = {}) const {
                const auto& xy = flatten(points);
                nk_stroke_polyline(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), options.thickness,
                                   detail::to_nk_color(color));
            }

            /// The closed outline through `points`
            template<detail::point_range Points, detail::color_like C>
            void stroke_polygon(const Points& points, const C& color, const stroke_options& options = {}) const {
                const auto& xy = flatten(points);
                nk_stroke_polygon(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), options.thickness,
                                  detail::to_nk_color(color));
            }

            template<detail::point_range Points, detail::color_like C>
            void fill_polygon(const Points& points, const C& color) const {
                const auto& xy = flatten(points);
                nk_fill_polygon(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- text and images

            /// Text in `rect`, joined as in nkx::label (no wrapping; cut at the rectangle's width)
            template<detail::color_like C, typename... Args>
                requires (sizeof...(Args) > 0)
            void text(const canvas_text_options& options, nkx::rect rect, const C& color, const Args&... args) const {
                const struct nk_user_font* font = options.font != nullptr ? options.font.native() : m_ctx.native()->style.font;
                DEBUG_ENFORCE(font != nullptr && "nkx::canvas::text needs a font (the style's, or options.font)");
                const std::string_view content = detail::to_text(args...);
                struct nk_rect at = screen(rect);
                if (!options.align.empty()) {
                    // (text wider or taller than the rectangle starts at its left or top: cut there, never outside)
                    const float w = std::min(at.w, font->width(font->userdata, font->height, detail::text_data(content),
                                                               detail::text_length(content)));
                    const float h = std::min(at.h, font->height);
                    if (options.align.has(nkx::align::center)) {
                        at.x += std::floor((at.w - w) / 2);
                    } else if (options.align.has(nkx::align::right)) {
                        at.x += at.w - w;
                    }
                    if (options.align.has(nkx::align::middle)) {
                        at.y += std::floor((at.h - h) / 2);
                    } else if (options.align.has(nkx::align::bottom)) {
                        at.y += at.h - h;
                    }
                }
                nk_draw_text(m_buffer, at, detail::text_data(content), detail::text_length(content), font,
                             options.background.value_or(nk_rgba(0, 0, 0, 0)), detail::to_nk_color(color));
            }

            template<detail::color_like C, typename... Args>
                requires (sizeof...(Args) > 0)
            void text(nkx::rect rect, const C& color, const Args&... args) const {
                text(canvas_text_options{}, rect, color, args...);
            }

            /// An image stretched to `rect`, tinted by any color (white = as is)
            template<detail::color_like C = struct nk_color>
            void image(nkx::rect rect, const struct nk_image& img, const C& tint = nk_rgb(255, 255, 255)) const {
                nk_draw_image(m_buffer, screen(rect), &img, detail::to_nk_color(tint));
            }

            /// A nine-slice image stretched to `rect`, tinted by any color (white = as is)
            template<detail::color_like C = struct nk_color>
            void nine_slice(nkx::rect rect, const struct nk_nine_slice& slice, const C& tint = nk_rgb(255, 255, 255)) const {
                nk_draw_nine_slice(m_buffer, screen(rect), &slice, detail::to_nk_color(tint));
            }

            // ---------------------------------------------------------------- clipping and coordinates

            /// Limits drawing to `rect` until the returned scope ends
            [[nodiscard]] clip_scope clip(nkx::rect rect) const {
                return clip_scope(m_buffer, screen(rect));
            }

            /// A rectangle in this canvas's coordinates, in screen coordinates
            [[nodiscard]] nkx::rect screen(nkx::rect rect) const noexcept {
                const struct nk_rect r = detail::to_nk_rect(rect);
                return nk_rect(r.x + m_origin.x, r.y + m_origin.y, r.w, r.h);
            }

            /// A point in this canvas's coordinates, in screen coordinates
            [[nodiscard]] nkx::point screen_point(nkx::point point) const noexcept {
                return nk_vec2(point.x + m_origin.x, point.y + m_origin.y);
            }

        private:
            static struct nk_command_buffer* begin_canvas(context_ref ctx) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::canvas must be used inside a window");
                return nk_window_get_canvas(ctx.native());
            }

            [[nodiscard]] struct nk_rect circle_box(nkx::point center, float radius) const noexcept {
                const struct nk_vec2 c = screen_point(center);
                return nk_rect(c.x - radius, c.y - radius, 2 * radius, 2 * radius);
            }

            template<typename Points>
            [[nodiscard]] const std::vector <float>& flatten(const Points& points) const {
                std::vector <float>& xy = detail::point_buffer();
                xy.clear();
                for (const auto& point : points) {
                    const struct nk_vec2 p = screen_point(point);
                    xy.push_back(p.x);
                    xy.push_back(p.y);
                }
                DEBUG_ENFORCE(xy.size() >= 4 && "nkx::canvas: a polyline or polygon needs at least two points");
                return xy;
            }

            context_ref m_ctx;
            struct nk_command_buffer* m_buffer;
            struct nk_vec2 m_origin;
    };

    // =========================================================================
    // nkx::custom_widget
    // =========================================================================

    namespace detail {
        /// Moves the left button's press position (and, in release-trigger builds, the down position) by `offset`,
        /// so a widget moved by `offset` still has the press inside it
        inline void move_press(nk_context* ctx, struct nk_vec2 offset) noexcept {
            struct nk_mouse& mouse = ctx->input.mouse;
            mouse.buttons[NK_BUTTON_LEFT].clicked_pos.x += offset.x;
            mouse.buttons[NK_BUTTON_LEFT].clicked_pos.y += offset.y;
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
            mouse.down_pos.x += offset.x;
            mouse.down_pos.y += offset.y;
#endif
        }
    }

    /// A cell reserved for drawing, and the mouse's interaction with it this frame. Tests as `clicked`.
    struct custom_widget_result {
        nkx::rect bounds{};  ///< the cell
        bool visible = false;     ///< false when the cell is scrolled out of view: skip drawing
        bool hovered = false;     ///< the mouse is over the visible part of the cell
        bool entered = false;     ///< the mouse moved onto it this frame
        bool exited = false;        ///< the mouse moved off it this frame
        bool active = false;      ///< pressed: the left button went down over it and is still held
        bool clicked = false;     ///< a click completed this frame (following the button trigger)
        nkx::point drag{};    ///< the mouse movement this frame while active (e.g. for splitters, dragging)
        nk_context* context = nullptr;

        /// A canvas with its origin at the cell's top-left corner
        [[nodiscard]] nkx::canvas canvas() const {
            DEBUG_ENFORCE(context != nullptr && "nkx::custom_widget_result::canvas: no widget was placed");
            return nkx::canvas(context_ref(context), bounds);
        }

        /**
         * @brief Keeps hold of a widget you moved by `offset` this frame (e.g. `drag`, clamped or snapped): the
         * press position moves with it, so the drag goes on next frame. Does nothing unless `active`.
         *
         * @code
         * if (handle.active) {
         *     const struct nk_vec2 before{b.x, b.y};
         *     b.x = std::clamp(b.x + handle.drag.x, 0.0f, area.w - b.w);
         *     b.y = std::clamp(b.y + handle.drag.y, 0.0f, area.h - b.h);
         *     handle.moved_by(nk_vec2(b.x - before.x, b.y - before.y));
         * }
         * @endcode
         *
         * For a move that is always exactly `drag`, {.drag_moves = true} does this for you; don't combine the two.
         */
        void moved_by(nkx::point offset) const {
            DEBUG_ENFORCE(context != nullptr && "nkx::custom_widget_result::moved_by: no widget was placed");
            if (active) {
                detail::move_press(context, offset);
            }
        }

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked;
        }
    };

    /// Options of nkx::custom_widget
    struct custom_widget_options {
        /// The widget follows the mouse while dragged (you move it by `drag` each frame): its press position moves
        /// with it, so the drag keeps hold however far it goes, as Nuklear does for movable windows. For a
        /// constrained move (clamped, snapped), call moved_by on the result instead.
        bool drag_moves = false;
    };

    /**
     * @brief Reserves the next cell of the row for your own drawing and reports the mouse over it.
     *
     * @code
     * const auto w = nkx::custom_widget(ctx);
     * if (w.visible) {
     *     auto c = w.canvas();
     *     c.fill_rect({0, 0, w.bounds.w, w.bounds.h}, w.active ? dark : face);
     *     c.text({0, 0, w.bounds.w, w.bounds.h}, black, "OK");
     * }
     * if (w) on_click();
     * @endcode
     *
     * The interaction follows the same rules as nkx::button: clicks complete on release after a press inside (or on
     * press, per the build), and a disabled or read-only window gives no input. `active` and `drag` keep tracking while
     * the button is held, even when the mouse leaves the cell; for a widget that moves with the mouse (a drag handle),
     * use {.drag_moves = true}, or report a constrained move with moved_by.
     */
    [[nodiscard]] inline custom_widget_result custom_widget(context_ref ctx, const custom_widget_options& options) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::custom_widget must be used inside a window or group");
        nk_context* native = ctx.native();
        custom_widget_result widget;
        widget.context = native;
        if (detail::current_panel(ctx) == nullptr) {
            return widget; // (a release build: not visible, nothing done, §31.15)
        }
        const struct nk_rect panel_clip = detail::current_panel(ctx)->clip;
        struct nk_rect cell{};
        const nk_widget_layout_states state = nk_widget(&cell, native);
        widget.bounds = cell;
        widget.visible = state != NK_WIDGET_INVALID;

        const bool takes_input = widget.visible && state != NK_WIDGET_DISABLED &&
                                 (native->current->layout->flags & NK_WINDOW_ROM) == 0;
        if (!takes_input) {
            return widget;
        }
        const struct nk_input* in = &native->input;
        const bool over = nk_input_is_mouse_hovering_rect(in, widget.bounds) && nk_input_is_mouse_hovering_rect(in, panel_clip);
        // The visible part on both frames, as labels test it (§24.7)
        const bool was_over = nk_input_is_mouse_prev_hovering_rect(in, widget.bounds) &&
                              nk_input_is_mouse_prev_hovering_rect(in, panel_clip);
        widget.hovered = over;
        widget.entered = over && !was_over;
        widget.exited = !over && was_over;
        widget.active = nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_LEFT, widget.bounds, nk_true) != 0;
        widget.clicked = over && detail::click_fired(native, widget.bounds);
        if (widget.active) {
            widget.drag = in->mouse.delta;
            if (options.drag_moves) {
                detail::move_press(native, widget.drag);
            }
        }
        return widget;
    }

    /// nkx::custom_widget with the default options
    [[nodiscard]] inline custom_widget_result custom_widget(context_ref ctx) {
        return custom_widget(ctx, custom_widget_options{});
    }
}
