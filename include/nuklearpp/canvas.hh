//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file canvas.hh
 * @brief Free drawing on a window (nkx::canvas, nkx::clip_scope) and nkx::custom_widget, a cell drawn by the program.
 *
 * nkx::canvas draws shapes, text and images into the current window's command buffer, in screen coordinates or
 * relative to an origin. It takes no layout cell: it draws wherever it is told, clipped to the window (or group)
 * being built. To draw inside a cell of the layout, reserve the cell with nkx::custom_widget, which also reports the
 * mouse over it (hover, press, click, drag) and hands out a canvas whose origin is the cell's corner.
 *
 * Points, rectangles and colors are taken as nkx::point, nkx::rect and any color type, so braces work:
 * `c.fill_rect({0, 0, 10, 10}, nkx::color{255, 0, 0})`. Shape options come last: rectangles take
 * nkx::shape_options (thickness and rounding), every other stroke nkx::stroke_options (thickness).
 *
 * @code
 * const auto w = nkx::custom_widget(ctx);
 * if (w.visible) {
 *     auto c = w.canvas();
 *     c.fill_rect({0, 0, w.bounds.w, w.bounds.h}, nkx::color{230, 230, 230}, {.rounding = 4});
 *     c.text({.align = nkx::align::center | nkx::align::middle}, {0, 0, w.bounds.w, w.bounds.h},
 *            nkx::color{0, 0, 0}, "Clicks: ", clicks);
 * }
 * if (w) ++clicks;
 * @endcode
 */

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
#include <nuklearpp/image_ref.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// Options of the canvas's rectangles: `c.stroke_rect(r, blue, {.thickness = 3, .rounding = 10})`.
    struct shape_options {
        float thickness = 1.0f; ///< Line width of an outline, in pixels; fills ignore it.
        float rounding = 0.0f;  ///< Corner radius, in pixels; 0 (the default) gives square corners.
    };

    /// Options of the canvas's strokes other than rectangles (lines, curves, circles, ellipses, arcs, triangles,
    /// polylines, polygons): as nkx::shape_options without the rounding.
    struct stroke_options {
        float thickness = 1.0f; ///< Line width, in pixels.
    };

    /// Options of nkx::canvas::text.
    struct canvas_text_options {
        /// The font; by default (empty) the style's font. Takes Nuklear's font by reference or pointer, or a
        /// backend's font.
        font_ref font{};
        nkx::optional<nkx::color> background{};   ///< A color filled behind the text; transparent by default.
        /**
         * Where in the rectangle the text goes: any of left, center, right and top, middle, bottom. An axis left
         * out is left or top, as Nuklear draws. Text wider or taller than the rectangle starts at its left or top
         * and is cut at its right; it is never drawn outside.
         */
        flags<nkx::align> align{};
    };

    namespace detail {
        /// A per-thread buffer of x, y pairs, reused by polylines and polygons.
        [[nodiscard]] inline std::vector <float>& point_buffer() {
            thread_local std::vector <float> points;
            return points;
        }

        /// An input range whose elements convert to nkx::point (rectangles don't).
        template<typename Range>
        concept point_range = std::ranges::input_range <const Range> &&
                              std::convertible_to <std::ranges::range_value_t <const Range>, nkx::point>;
    }

    /**
     * @brief A scissor that limits a command buffer's drawing to a rectangle until the end of the scope, then
     * restores the previous one.
     *
     * The rectangle replaces the current clip rather than intersecting with it: it can be smaller than the panel, or
     * larger (to draw over a panel's edge). Usually made by nkx::canvas::clip.
     *
     * @code
     * {
     *     const auto clipped = c.clip({0, 0, 100, 20});
     *     c.text({0, 0, 400, 20}, black, long_text);  // drawn only within the first 100 pixels
     * }
     * @endcode
     */
    class [[nodiscard]] clip_scope {
        public:
            /**
             * @brief Sets `clip` as the buffer's scissor, remembering the current one.
             * @param buffer The command buffer to clip (a window's canvas); it must outlive the scope. Null (a canvas
             *        made outside a window): the scope does nothing.
             * @param clip The new clip rectangle, in screen coordinates.
             */
            clip_scope(struct nk_command_buffer* buffer, struct nk_rect clip)
                : m_buffer(buffer),
                  m_saved(buffer != nullptr ? buffer->clip : nk_rect(0, 0, 0, 0)) {
                if (m_buffer != nullptr) {
                    nk_push_scissor(m_buffer, clip);
                }
            }

            /// Restores the clip that was current when the scope began.
            ~clip_scope() {
                if (m_buffer != nullptr) {
                    nk_push_scissor(m_buffer, m_saved);
                }
            }

            clip_scope(const clip_scope&) = delete;            ///< Not copyable: one scope restores the clip once.
            clip_scope& operator =(const clip_scope&) = delete; ///< Not copyable.

        private:
            struct nk_command_buffer* m_buffer;
            struct nk_rect m_saved;
    };

    /**
     * @brief Draws shapes, text and images on the current window (or the group being built, which clips them).
     *
     * @code
     * nkx::canvas c(ctx, origin);   // coordinates relative to `origin`; nkx::canvas(ctx): screen coordinates
     * c.fill_rect({15, 15, 210, 210}, nk_rgb(247, 230, 154), {.rounding = 5});
     * c.fill_circle({70, 300}, 50, nk_rgb(255, 0, 0));
     * c.line({15, 10}, {200, 10}, nk_rgb(189, 45, 75), {.thickness = 2});
     * c.text({30, 30, 150, 20}, nk_rgb(0, 0, 0), "Score: ", score);
     * @endcode
     *
     * A light handle: copy it freely, but use it only during the frame (and inside the window) it was made in.
     * Points, rectangles and colors are any geometry or color type. Drawing doesn't take a layout cell; to draw
     * inside a cell use nkx::custom_widget, or nkx_space for free placement. Shapes entirely outside the clip are
     * skipped.
     *
     * Angles are in radians. Every `color` parameter takes any color type.
     */
    class canvas {
        public:
            /**
             * @brief A canvas on the current window, in screen coordinates.
             * @param ctx The context.
             * @pre Called inside a window. A debug build traps otherwise; in a release build the canvas
             *      draws nothing.
             */
            explicit canvas(context_ref ctx)
                : canvas(ctx, nk_vec2(0, 0)) {
            }

            /**
             * @brief A canvas on the current window, with coordinates relative to `origin`.
             * @param ctx The context.
             * @param origin The screen position that the canvas's (0, 0) maps to.
             * @pre Called inside a window. A debug build traps otherwise; in a release build the canvas
             *      draws nothing.
             */
            canvas(context_ref ctx, nkx::point origin)
                : m_ctx(ctx),
                  m_buffer(begin_canvas(ctx)),
                  m_origin(origin) {
            }

            /**
             * @brief A canvas on the current window, with coordinates relative to a rectangle's top-left corner (a
             * cell's, a space's). The rectangle doesn't clip.
             * @param ctx The context.
             * @param area The rectangle, in screen coordinates; only its position is used.
             * @pre Called inside a window. A debug build traps otherwise; in a release build the canvas
             *      draws nothing.
             */
            canvas(context_ref ctx, nkx::rect area)
                : canvas(ctx, area.position()) {
            }

            /// Returns the window's Nuklear command buffer, for drawing calls the canvas doesn't wrap.
            [[nodiscard]] struct nk_command_buffer* native() const noexcept { return m_buffer; }
            /// Returns the screen position of the canvas's (0, 0).
            [[nodiscard]] nkx::point origin() const noexcept { return m_origin; }

            // ---------------------------------------------------------------- rectangles

            /**
             * @brief Fills a rectangle.
             * @param rect The rectangle, in canvas coordinates.
             * @param color The fill color.
             * @param options The corner rounding (the thickness is ignored).
             */
            template<detail::color_like C>
            void fill_rect(nkx::rect rect, const C& color, const shape_options& options = {}) const {
                nk_fill_rect(m_buffer, screen(rect), options.rounding, detail::to_nk_color(color));
            }

            /**
             * @brief Outlines a rectangle.
             * @param rect The rectangle, in canvas coordinates.
             * @param color The line color.
             * @param options The line thickness and corner rounding.
             */
            template<detail::color_like C>
            void stroke_rect(nkx::rect rect, const C& color, const shape_options& options = {}) const {
                nk_stroke_rect(m_buffer, screen(rect), options.rounding, options.thickness, detail::to_nk_color(color));
            }

            /**
             * @brief Fills a rectangle with a gradient between four colors (Nuklear's multi-color rectangle).
             * @param rect The rectangle, in canvas coordinates.
             * @param top_left The top-left corner's color.
             * @param top_right The top-right corner's color.
             * @param bottom_right The bottom-right corner's color.
             * @param bottom_left The bottom-left corner's color.
             */
            template<detail::color_like C1, detail::color_like C2, detail::color_like C3, detail::color_like C4>
            void fill_rect_gradient(nkx::rect rect, const C1& top_left, const C2& top_right, const C3& bottom_right,
                                    const C4& bottom_left) const {
                // (Nuklear names its corners left, top, right, bottom, clockwise from the top left)
                nk_fill_rect_multi_color(m_buffer, screen(rect), detail::to_nk_color(top_left),
                                         detail::to_nk_color(top_right), detail::to_nk_color(bottom_right),
                                         detail::to_nk_color(bottom_left));
            }

            // ---------------------------------------------------------------- circles and ellipses

            /**
             * @brief Fills a circle.
             * @param center The center, in canvas coordinates.
             * @param radius The radius, in pixels.
             * @param color The fill color.
             */
            template<detail::color_like C>
            void fill_circle(nkx::point center, float radius, const C& color) const {
                nk_fill_circle(m_buffer, circle_box(center, radius), detail::to_nk_color(color));
            }

            /**
             * @brief Outlines a circle.
             * @param center The center, in canvas coordinates.
             * @param radius The radius, in pixels.
             * @param color The line color.
             * @param options The line thickness.
             */
            template<detail::color_like C>
            void stroke_circle(nkx::point center, float radius, const C& color, const stroke_options& options = {}) const {
                nk_stroke_circle(m_buffer, circle_box(center, radius), options.thickness, detail::to_nk_color(color));
            }

            /**
             * @brief Fills the ellipse inscribed in `rect` (Nuklear's own form of a circle).
             * @param rect The bounding rectangle, in canvas coordinates.
             * @param color The fill color.
             */
            template<detail::color_like C>
            void fill_ellipse(nkx::rect rect, const C& color) const {
                nk_fill_circle(m_buffer, screen(rect), detail::to_nk_color(color));
            }

            /**
             * @brief Outlines the ellipse inscribed in `rect`.
             * @param rect The bounding rectangle, in canvas coordinates.
             * @param color The line color.
             * @param options The line thickness.
             */
            template<detail::color_like C>
            void stroke_ellipse(nkx::rect rect, const C& color, const stroke_options& options = {}) const {
                nk_stroke_circle(m_buffer, screen(rect), options.thickness, detail::to_nk_color(color));
            }

            /**
             * @brief Fills a pie slice.
             * @param center The center, in canvas coordinates.
             * @param radius The radius, in pixels.
             * @param from The start angle, in radians (0 points right; angles grow clockwise on screen, y down).
             * @param to The end angle, in radians.
             * @param color The fill color.
             */
            template<detail::color_like C>
            void fill_arc(nkx::point center, float radius, float from, float to, const C& color) const {
                const struct nk_vec2 c = screen_point(center);
                nk_fill_arc(m_buffer, c.x, c.y, radius, from, to, detail::to_nk_color(color));
            }

            /**
             * @brief Strokes an arc: the outline of the pie slice that fill_arc fills.
             * @param center The center, in canvas coordinates.
             * @param radius The radius, in pixels.
             * @param from The start angle, in radians.
             * @param to The end angle, in radians.
             * @param color The line color.
             * @param options The line thickness.
             */
            template<detail::color_like C>
            void stroke_arc(nkx::point center, float radius, float from, float to, const C& color,
                            const stroke_options& options = {}) const {
                const struct nk_vec2 c = screen_point(center);
                nk_stroke_arc(m_buffer, c.x, c.y, radius, from, to, options.thickness, detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- lines and triangles

            /**
             * @brief Draws a straight line.
             * @param from The start point, in canvas coordinates.
             * @param to The end point, in canvas coordinates.
             * @param color The line color.
             * @param options The line thickness.
             */
            template<detail::color_like C>
            void line(nkx::point from, nkx::point to, const C& color, const stroke_options& options = {}) const {
                const struct nk_vec2 a = screen_point(from);
                const struct nk_vec2 b = screen_point(to);
                nk_stroke_line(m_buffer, a.x, a.y, b.x, b.y, options.thickness, detail::to_nk_color(color));
            }

            /**
             * @brief Draws a cubic Bezier curve from `from` to `to`, shaped by two control points.
             * @param from The start point, in canvas coordinates.
             * @param control0 The first control point.
             * @param control1 The second control point.
             * @param to The end point.
             * @param color The line color.
             * @param options The line thickness.
             */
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

            /**
             * @brief Fills a triangle.
             * @param a The first corner, in canvas coordinates.
             * @param b The second corner.
             * @param c The third corner.
             * @param color The fill color.
             */
            template<detail::color_like C>
            void fill_triangle(nkx::point a, nkx::point b, nkx::point c, const C& color) const {
                const struct nk_vec2 p0 = screen_point(a);
                const struct nk_vec2 p1 = screen_point(b);
                const struct nk_vec2 p2 = screen_point(c);
                nk_fill_triangle(m_buffer, p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, detail::to_nk_color(color));
            }

            /**
             * @brief Outlines a triangle.
             * @param a The first corner, in canvas coordinates.
             * @param b The second corner.
             * @param c The third corner.
             * @param color The line color.
             * @param options The line thickness.
             */
            template<detail::color_like C>
            void stroke_triangle(nkx::point a, nkx::point b, nkx::point c, const C& color, const stroke_options& options = {}) const {
                const struct nk_vec2 p0 = screen_point(a);
                const struct nk_vec2 p1 = screen_point(b);
                const struct nk_vec2 p2 = screen_point(c);
                nk_stroke_triangle(m_buffer, p0.x, p0.y, p1.x, p1.y, p2.x, p2.y, options.thickness, detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- polylines and polygons

            /**
             * @brief Draws connected lines through `points`, open at the ends.
             * @param points Any input range of points (in canvas coordinates); at least two.
             * @param color The line color.
             * @param options The line thickness.
             * @pre At least two points (a debug build traps otherwise).
             */
            template<detail::point_range Points, detail::color_like C>
            void polyline(const Points& points, const C& color, const stroke_options& options = {}) const {
                const auto& xy = flatten(points);
                nk_stroke_polyline(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), options.thickness,
                                   detail::to_nk_color(color));
            }

            /**
             * @brief Outlines the closed polygon through `points`.
             * @param points Any input range of points (in canvas coordinates); at least two.
             * @param color The line color.
             * @param options The line thickness.
             * @pre At least two points (a debug build traps otherwise).
             */
            template<detail::point_range Points, detail::color_like C>
            void stroke_polygon(const Points& points, const C& color, const stroke_options& options = {}) const {
                const auto& xy = flatten(points);
                nk_stroke_polygon(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), options.thickness,
                                  detail::to_nk_color(color));
            }

            /**
             * @brief Fills the polygon through `points` (Nuklear fills convex polygons correctly).
             * @param points Any input range of points (in canvas coordinates); at least two.
             * @param color The fill color.
             * @pre At least two points (a debug build traps otherwise).
             */
            template<detail::point_range Points, detail::color_like C>
            void fill_polygon(const Points& points, const C& color) const {
                const auto& xy = flatten(points);
                nk_fill_polygon(m_buffer, xy.data(), static_cast <int>(xy.size() / 2), detail::to_nk_color(color));
            }

            // ---------------------------------------------------------------- text and images

            /**
             * @brief Draws text in `rect`: the arguments joined as in nkx::label, on one line.
             *
             * The text isn't wrapped: it is cut at the rectangle's width. Without an alignment it starts at the
             * rectangle's top-left corner.
             * @param options The font, background and alignment.
             * @param rect The rectangle, in canvas coordinates.
             * @param color The text color.
             * @param args One or more text parts (strings, numbers, formatters), joined.
             * @pre A font: the style's or `options.font`. A debug build traps otherwise; a release build draws
             *      nothing.
             */
            template<detail::color_like C, typename... Args>
                requires (sizeof...(Args) > 0)
            void text(const canvas_text_options& options, nkx::rect rect, const C& color, const Args&... args) const {
                const struct nk_user_font* font = options.font != nullptr ? options.font.native() : m_ctx.native()->style.font;
                DEBUG_ENFORCE(font != nullptr && "nkx::canvas::text needs a font (the style's, or options.font)");
                if (m_buffer == nullptr || font == nullptr || font->width == nullptr) {
                    return; // (a canvas made outside a window, or no font: nothing drawn)
                }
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

            /**
             * @brief As above, with the default options: the style's font, no background, top-left.
             * @param rect The rectangle, in canvas coordinates.
             * @param color The text color.
             * @param args One or more text parts, joined as in nkx::label.
             */
            template<detail::color_like C, typename... Args>
                requires (sizeof...(Args) > 0)
            void text(nkx::rect rect, const C& color, const Args&... args) const {
                text(canvas_text_options{}, rect, color, args...);
            }

            /**
             * @brief Draws an image stretched to `rect`.
             * @param rect The rectangle, in canvas coordinates.
             * @param img The image (or its sub-region, as Nuklear's image describes): an nk_image, or anything
             *            nkx::image_ref converts from.
             * @param tint A color multiplied into the image; white (the default) draws it as it is.
             */
            template<detail::color_like C = struct nk_color>
            void image(nkx::rect rect, image_ref img, const C& tint = nk_rgb(255, 255, 255)) const {
                nk_draw_image(m_buffer, screen(rect), &img.native(), detail::to_nk_color(tint));
            }

            /**
             * @brief Draws a nine-slice image stretched to `rect`: the corners keep their size, the edges and
             * center stretch.
             * @param rect The rectangle, in canvas coordinates.
             * @param slice The nine-slice image (nkx::nine_slice_image makes one from any image).
             * @param tint A color multiplied into the image; white (the default) draws it as it is.
             */
            template<detail::color_like C = struct nk_color>
            void nine_slice(nkx::rect rect, const struct nk_nine_slice& slice, const C& tint = nk_rgb(255, 255, 255)) const {
                nk_draw_nine_slice(m_buffer, screen(rect), &slice, detail::to_nk_color(tint));
            }

            // ---------------------------------------------------------------- clipping and coordinates

            /**
             * @brief Limits drawing to `rect` until the returned scope ends.
             *
             * The rectangle replaces the current clip (it isn't intersected with the window's).
             * @param rect The clip rectangle, in canvas coordinates.
             * @return The scope; keep it in a named variable for as long as the clip should last.
             */
            [[nodiscard]] clip_scope clip(nkx::rect rect) const {
                return clip_scope(m_buffer, screen(rect));
            }

            /**
             * @brief Converts a rectangle from this canvas's coordinates to screen coordinates.
             * @param rect The rectangle, relative to origin().
             * @return The same rectangle in screen coordinates.
             */
            [[nodiscard]] nkx::rect screen(nkx::rect rect) const noexcept {
                const struct nk_rect r = detail::to_nk_rect(rect);
                return nk_rect(r.x + m_origin.x, r.y + m_origin.y, r.w, r.h);
            }

            /**
             * @brief Converts a point from this canvas's coordinates to screen coordinates.
             * @param point The point, relative to origin().
             * @return The same point in screen coordinates.
             */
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
        /// so a widget moved by `offset` still has the press inside it.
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

    /**
     * @brief A cell reserved for drawing by nkx::custom_widget, and the mouse's interaction with it this frame.
     *
     * Tests as `clicked`. The mouse fields stay false (and `drag` zero) when the cell isn't visible, or its widgets
     * are disabled, or its window is read-only.
     */
    struct custom_widget_result {
        nkx::rect bounds{};  ///< The cell, in screen coordinates (also set when it is scrolled out of view).
        bool visible = false;     ///< False when the cell is scrolled out of view: skip drawing.
        bool hovered = false;     ///< The mouse is over the visible part of the cell.
        bool entered = false;     ///< The mouse moved onto the visible part of the cell this frame.
        bool exited = false;        ///< The mouse moved off the visible part of the cell this frame.
        /// Pressed: the left button went down over the cell and is still held (wherever the mouse is now).
        bool active = false;
        /// A left click on the cell completed this frame: on release after a press inside, or on the press,
        /// following the build's button trigger.
        bool clicked = false;
        /// The mouse movement this frame, in pixels, while `active` (zero otherwise); e.g. for splitters, dragging.
        nkx::point drag{};
        /// The context the widget was placed in; null in a default-constructed result.
        nk_context* context = nullptr;

        /**
         * @brief A canvas with its origin at the cell's top-left corner.
         * @return The canvas; valid during this frame.
         * @pre The result came from nkx::custom_widget (a debug build traps otherwise).
         */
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
         *
         * @param offset How far the program moved the widget this frame, in pixels.
         * @pre The result came from nkx::custom_widget (a debug build traps otherwise).
         */
        void moved_by(nkx::point offset) const {
            DEBUG_ENFORCE(context != nullptr && "nkx::custom_widget_result::moved_by: no widget was placed");
            if (active) {
                detail::move_press(context, offset);
            }
        }

        /// True when the cell was clicked this frame (`clicked`).
        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked;
        }
    };

    /// Options of nkx::custom_widget.
    struct custom_widget_options {
        /// The widget follows the mouse while dragged (the program moves it by `drag` each frame): its press
        /// position moves with it, so the drag keeps hold however far it goes, as Nuklear does for movable windows.
        /// For a constrained move (clamped, snapped), call custom_widget_result::moved_by instead. False by default.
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
     *
     * @param ctx The context.
     * @param options Whether the press position follows the drag.
     * @return The cell and the mouse's interaction with it.
     * @pre Called inside a window or group. A debug build traps otherwise; a release build places nothing and
     *      returns a result that isn't visible.
     */
    [[nodiscard]] inline custom_widget_result custom_widget(context_ref ctx, const custom_widget_options& options) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::custom_widget must be used inside a window or group");
        nk_context* native = ctx.native();
        custom_widget_result widget;
        widget.context = native;
        if (detail::current_panel(ctx) == nullptr) {
            return widget; // (a release build: not visible, nothing done)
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
        // The visible part on both frames, as labels test it, so `entered` and `exited` come in pairs even when the
        // cell is partly scrolled out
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

    /**
     * @brief nkx::custom_widget with the default options (the press position doesn't follow drags).
     * @param ctx The context.
     * @return The cell and the mouse's interaction with it.
     */
    [[nodiscard]] inline custom_widget_result custom_widget(context_ref ctx) {
        return custom_widget(ctx, custom_widget_options{});
    }
}
