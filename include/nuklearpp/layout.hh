//
// Created by igor on 03/10/2026.
//

#pragma once

/**
 * @file layout.hh
 * @brief Layout: rows, widths, grids, groups, list views and layout spaces, and helpers for cells of one's own.
 *
 * Nuklear places widgets in rows: each widget takes the next cell of the current row. This header wraps Nuklear's
 * row layouts as RAII scopes, each with a block macro:
 * - nkx_row / nkx::row: one line of widgets, with equal columns or a column list of nkx::px, nkx::ratio and
 *   nkx::fill widths; nkx_width / nkx::width changes the width of the widgets inside it.
 * - nkx_grid / nkx::grid: rows that repeat, wrapping onto new lines with the same columns.
 * - nkx_group / nkx::group: a panel inside a cell, with its own rows, scrollbar and clipping; nkx::list_view, a
 *   group that builds only its visible rows.
 * - nkx_space / nkx::space with nkx_at / nkx::at: widgets placed at rectangles of their own.
 * - nkx_min_row_height / nkx::min_row_height: a minimum height for rows of automatic height.
 *
 * For drawing of one's own, nkx::cell takes the next cell and nkx::reserve a row of one cell; nkx::remaining_height,
 * nkx::next_widget_bounds and nkx::group_header_height measure the panel.
 *
 * @code
 * nkx_row(ctx, 25, nkx::px(80), nkx::fill, nkx::px(50)) {     // label | slider fills | value
 *     nkx::label(ctx, "Volume");
 *     nkx::slider(ctx, app.volume, 0, 100, 1);
 *     nkx::label(ctx, nkx::fixed(app.volume, 0));
 * }
 * nkx_row(ctx, 200, 1) {
 *     nkx_group(ctx, "log", nkx::group_flags::border) { ... }
 * }
 * @endcode
 *
 * Misuse (a layout outside a window or group, invalid sizes, a row with more widgets than columns) traps in a debug
 * build. In a release build the misused call does nothing: a row or grid lays out empty cells (zero wide, so the
 * widgets in it draw and take nothing and later rows stay where they were), and a group or list view doesn't open.
 */

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/id.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>

namespace nkx {
    namespace detail {
        // =====================================================================
        // Runtime layout checks. They read Nuklear's public panel state
        // (ctx->current->layout) and are kept as predicates so they can be tested
        // without triggering the asserts that use them.
        // =====================================================================

        /// Tolerance for float rounding when summing dynamic row ratios
        inline constexpr float ratio_epsilon = 1e-4f;

        /// Layout state of the panel being built (window, group, popup...), or nullptr outside any panel
        [[nodiscard]] inline const nk_panel* current_panel(const nk_context* ctx) noexcept {
            return (ctx != nullptr && ctx->current != nullptr) ? ctx->current->layout : nullptr;
        }

        /// nkx::is_disabled on Nuklear's context (the toolkit asks it there): true inside a disabled scope
        [[nodiscard]] inline bool is_disabled(const nk_context* ctx) noexcept {
            return ctx != nullptr && ctx->current != nullptr && ctx->current->widgets_disabled != 0;
        }

        /// True inside an nkx::row with a column count (Nuklear's begin/push/end row), where nkx::width applies
        [[nodiscard]] inline bool in_builder_row(const nk_context* ctx) noexcept {
            const nk_panel* panel = current_panel(ctx);
            return panel != nullptr &&
                   (panel->row.type == NK_LAYOUT_DYNAMIC_ROW || panel->row.type == NK_LAYOUT_STATIC_ROW);
        }

        /// False if pushing `value` into the current dynamic row would exceed the row (beyond rounding).
        /// Values <= 0 mean "the rest of the row" and always fit; static rows have no such limit.
        [[nodiscard]] inline bool width_fits(const nk_context* ctx, float value) noexcept {
            const nk_panel* panel = current_panel(ctx);
            if (panel == nullptr || panel->row.type != NK_LAYOUT_DYNAMIC_ROW || value <= 0.0f) {
                return true;
            }
            return value + panel->row.filled <= 1.0f + ratio_epsilon;
        }

        /// True if the widgets placed since the row started at `start_y` no longer fit on one line:
        /// a static row wrapped to a new line, or a dynamic row's widths add up to more than the row
        [[nodiscard]] inline bool row_overflowed(const nk_context* ctx, float start_y) noexcept {
            const nk_panel* panel = current_panel(ctx);
            if (panel == nullptr) {
                return false;
            }
            const bool wrapped = panel->at_y > start_y || panel->at_y < start_y;
            const bool overfilled = panel->row.type == NK_LAYOUT_DYNAMIC_ROW &&
                                    panel->row.filled > 1.0f + ratio_epsilon;
            return wrapped || overfilled;
        }

        /// Width the current panel gives the widgets of a row with `columns` columns: the panel width minus the
        /// spacing between columns. Mirrors Nuklear's nk_layout_row_calculate_usable_space, which isn't public API.
        [[nodiscard]] inline float usable_row_width(const nk_context* ctx, int columns) noexcept {
            const nk_panel* panel = current_panel(ctx);
            if (panel == nullptr) {
                return 0.0f;
            }
            const int gaps = columns > 1 ? columns - 1 : 0;
            return panel->bounds.w - static_cast <float>(gaps) * ctx->style.window.spacing.x;
        }

        /// True inside an nkx::space (Nuklear's layout space in pixel mode), where nkx::at applies
        [[nodiscard]] inline bool in_space(const nk_context* ctx) noexcept {
            const nk_panel* panel = current_panel(ctx);
            return panel != nullptr && panel->row.type == NK_LAYOUT_STATIC_FREE;
        }

        /// Ends the current row. Begin/push rows end with nk_layout_row_end. Template rows have no end in Nuklear
        /// and would keep repeating, so their column widths are zeroed instead: as after nk_layout_row_end,
        /// widgets placed without a new layout call get zero width.
        inline void end_row(nk_context* ctx) {
            nk_panel* panel = (ctx != nullptr && ctx->current != nullptr) ? ctx->current->layout : nullptr;
            if (panel != nullptr && panel->row.type == NK_LAYOUT_TEMPLATE) {
                for (int i = 0; i < panel->row.columns; ++i) {
                    panel->row.templates[i] = 0.0f;
                }
            } else {
                nk_layout_row_end(ctx);
            }
        }
    }

    /**
     * @brief A width for nkx::row and nkx::grid column lists and nkx::width blocks; made by nkx::px, nkx::ratio and
     * nkx::fill.
     *
     * - nkx::px(w)       w pixels
     * - nkx::ratio(r)    the fraction r (0 < r <= 1) of the row's usable width (the row's width minus the spacing
     *                    between its columns)
     * - nkx::fill        the space that is left. In a column list, fill columns share it equally;
     *                    in nkx::width, the widget takes the rest of the row.
     * - nkx::fill(min)   column lists only: fill, but at least `min` pixels (min > 1). Nuklear's rule: when the
     *                    equal share is less than the largest minimum, every fill(min) column gets exactly its
     *                    minimum and plain fill columns share what is left, possibly nothing.
     */
    struct column_width {
        /// The kind of width.
        enum class unit : unsigned char {
            px,    ///< A width in pixels.
            ratio, ///< A fraction of the row's usable width.
            fill   ///< The space that is left, optionally with a minimum.
        };

        unit kind; ///< What `value` means.
        float value; ///< Pixels for px, the fraction for ratio, the minimum in pixels for fill (0 = none).
    };

    /// A width of `pixels` pixels (positive).
    [[nodiscard]] constexpr column_width px(float pixels) noexcept {
        return {column_width::unit::px, pixels};
    }

    /// A width of `fraction` (0 < fraction <= 1) of the row's usable width; in a column list, the ratios add up to at
    /// most 1.
    [[nodiscard]] constexpr column_width ratio(float fraction) noexcept {
        return {column_width::unit::ratio, fraction};
    }

    /// Type of nkx::fill: a width by itself (`nkx::fill`), or called with a minimum (`nkx::fill(80)`).
    struct fill_width {
        /// Plain fill: the space that is left, with no minimum.
        constexpr operator column_width() const noexcept {
            return {column_width::unit::fill, 0.0f};
        }

        /// Fill with a minimum of `min_pixels` (more than 1 pixel); for column lists only, not for nkx::width.
        [[nodiscard]] constexpr column_width operator()(float min_pixels) const noexcept {
            return {column_width::unit::fill, min_pixels};
        }
    };

    /// The width of the space that is left: `nkx::fill`, or `nkx::fill(min_pixels)` in a column list.
    inline constexpr fill_width fill{};

    namespace detail {
        /// A column width as written: nkx::px, nkx::ratio, nkx::fill or nkx::fill(min)
        template<typename T>
        concept column_width_like = std::convertible_to <const T&, column_width>;

        /// The tallest list view Nuklear is given, in pixels: 2^24, the range in which a float holds every integer.
        /// Nuklear keeps the total height in an int and passes it through floats (the panel's layout, its offsets),
        /// so capping it there keeps the rows exact and far from int's limit, whatever the row count
        inline constexpr long long list_view_max_height = 1LL << 24;

        /// The rows Nuklear's list view can be given: their total height, row_count times the stride (the row height
        /// plus the window's vertical spacing, which Nuklear adds), at most list_view_max_height
        [[nodiscard]] inline int list_view_rows(context_ref ctx, int row_height, std::size_t count) noexcept {
            const int spacing = std::max(0, static_cast <int>(ctx.native()->style.window.spacing.y));
            const long long stride = std::max(1LL, static_cast <long long>(row_height) + spacing);
            const auto most = static_cast <std::size_t>(list_view_max_height / stride);
            return static_cast <int>(std::min(count, most));
        }

        /// A row or grid whose arguments a release build can't use (a debug build traps): `columns` empty cells (at
        /// least one), zero wide, on one line `height` tall (0 if negative), so the widgets in it draw and take
        /// nothing and the rows after it stay where they were. Returns false: the layout didn't begin as asked
        inline bool empty_cells(context_ref ctx, float height, int columns) {
            nk_layout_row_begin(ctx.native(), NK_STATIC, std::max(height, 0.0f), std::max(columns, 1));
            nk_layout_row_push(ctx.native(), 0.0f);
            return false;
        }

        /// Where the current panel's next row starts (0 outside a panel)
        [[nodiscard]] inline float panel_y(context_ref ctx) noexcept {
            const nk_panel* panel = current_panel(ctx);
            return panel != nullptr ? panel->at_y : 0.0f;
        }

        /// Starts a Nuklear template row for a column list (nkx::row and nkx::grid): px is a static column, fill a
        /// dynamic one, fill(min) a variable one, and ratio a static column of that fraction of the usable width
        inline bool begin_column_list(context_ref ctx, float height, std::span <const column_width> columns) {
            const bool in_panel = current_panel(ctx) != nullptr;
            DEBUG_ENFORCE(in_panel && "nkx::row / nkx::grid must be used inside a window or group");
            if (!in_panel) {
                return false;
            }
            const bool counted = !columns.empty() && columns.size() <= NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS;
            DEBUG_ENFORCE(height >= 0 && "nkx::row / nkx::grid: height must be >= 0 (0 = automatic)");
            DEBUG_ENFORCE(counted && "nkx::row / nkx::grid: 1 to NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS columns");
            bool widths = true;
            float ratio_sum = 0.0f;
            for (const column_width& column : columns) {
                switch (column.kind) {
                    case column_width::unit::px:
                        DEBUG_ENFORCE(column.value > 0 && "nkx::row / nkx::grid: nkx::px widths must be positive");
                        widths = widths && column.value > 0;
                        break;
                    case column_width::unit::ratio:
                        DEBUG_ENFORCE(column.value > 0 && column.value <= 1 &&
                                      "nkx::row / nkx::grid: nkx::ratio must be in (0, 1]");
                        widths = widths && column.value > 0 && column.value <= 1;
                        ratio_sum += column.value;
                        break;
                    case column_width::unit::fill:
                        DEBUG_ENFORCE(column.value >= 0 && "nkx::row / nkx::grid: nkx::fill minimum must not be negative");
                        DEBUG_ENFORCE((column.value <= 0 || column.value > 1) &&
                            "nkx::row / nkx::grid: nkx::fill minimum must be > 1 pixel (Nuklear treats smaller ones as plain fill)");
                        widths = widths && column.value >= 0 && (column.value <= 0 || column.value > 1);
                        break;
                }
            }
            DEBUG_ENFORCE(ratio_sum <= 1.0f + ratio_epsilon && "nkx::row / nkx::grid: nkx::ratio columns add up to more than 1");
            if (height < 0 || !counted || !widths || ratio_sum > 1.0f + ratio_epsilon) {
                return empty_cells(ctx, height, static_cast <int>(std::min(columns.size(),
                                                                           std::size_t{NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS})));
            }

            const float usable = usable_row_width(ctx, static_cast <int>(columns.size()));
            nk_layout_row_template_begin(ctx.native(), height);
            for (const column_width& column : columns) {
                switch (column.kind) {
                    case column_width::unit::px:
                        nk_layout_row_template_push_static(ctx.native(), column.value);
                        break;
                    case column_width::unit::ratio:
                        nk_layout_row_template_push_static(ctx.native(), usable > 0.0f ? column.value * usable : 0.0f);
                        break;
                    case column_width::unit::fill:
                        if (column.value > 0) {
                            nk_layout_row_template_push_variable(ctx.native(), column.value);
                        } else {
                            nk_layout_row_template_push_dynamic(ctx.native());
                        }
                        break;
                }
            }
            nk_layout_row_template_end(ctx.native());
            return true;
        }

        /// Ends a layout space. Nuklear leaves the row marked as a free space after nk_layout_space_end; marking it
        /// as an ended row instead keeps in_space() accurate (widgets after it get zero size either way)
        inline void end_space(nk_context* ctx) {
            nk_layout_space_end(ctx);
            nk_panel* panel = (ctx != nullptr && ctx->current != nullptr) ? ctx->current->layout : nullptr;
            if (panel != nullptr && panel->row.type == NK_LAYOUT_STATIC_FREE) {
                panel->row.type = NK_LAYOUT_DYNAMIC_ROW;
                panel->row.item_width = 0.0f;
            }
        }

        /// Ends a grid. Nuklear's repeating rows have no end, so widgets placed after it without a new layout call
        /// would keep filling it; as after nkx::row they get zero width instead
        inline void end_grid(nk_context* ctx) {
            nk_panel* panel = (ctx != nullptr && ctx->current != nullptr) ? ctx->current->layout : nullptr;
            if (panel == nullptr) {
                return;
            }
            switch (panel->row.type) {
                case NK_LAYOUT_TEMPLATE:
                    for (int i = 0; i < panel->row.columns; ++i) {
                        panel->row.templates[i] = 0.0f;
                    }
                    break;
                case NK_LAYOUT_STATIC_FIXED:
                    panel->row.item_width = 0.0f;
                    break;
                case NK_LAYOUT_DYNAMIC_FIXED:
                    // equal columns are computed from the panel width; an ended single-width row draws nothing
                    panel->row.type = NK_LAYOUT_DYNAMIC_ROW;
                    panel->row.item_width = 0.0f;
                    break;
                default: // a layout call inside the grid already replaced it
                    break;
            }
        }
    }

    /**
     * @brief One line of widgets: the row's layout starts on construction and ends on destruction.
     *
     * - row(ctx, columns)                      equal columns that share the row, automatic height
     * - row(ctx, height, columns)              equal columns that share the row; height 0 = automatic
     * - row(ctx, height, columns, item_width)  equal columns of item_width pixels
     * - row(ctx, column...)                    one column per nkx::px / nkx::ratio / nkx::fill, automatic height
     * - row(ctx, height, column...)            one column per nkx::px / nkx::ratio / nkx::fill
     *
     * The column list is for rows that mix widths, like a fill column between fixed ones:
     * @code
     * nkx_row(ctx, 25, nkx::px(80), nkx::fill, nkx::px(50)) { label; slider; value; }
     * @endcode
     * It sets every column's width, so nkx::width can't be used in it; in rows with a column count,
     * nkx::width changes the width of the widgets inside it.
     *
     * A row never wraps: place as many widgets as it has columns (Nuklear also sizes the gaps between columns
     * from that count); a debug build checks this when the row ends. Widgets placed after the row ends, without a
     * new layout call, get zero width. Rows don't nest inside one panel; nest them through groups.
     *
     * Every constructor requires an open window or group (DEBUG_ENFORCE). Heights are in pixels; 0 means automatic:
     * one text line, or the current nkx::min_row_height.
     */
    class [[nodiscard]] row : public detail::scope_guard <detail::end_rule::always, detail::end_row> {
        public:
            /// Deleted: a floating-point number isn't a column count; a height comes with the columns:
            /// `row(ctx, h, n)`.
            template<std::floating_point F>
            row(context_ref ctx, F not_columns) = delete;

            /// Equal columns that share the row's width, automatic height.
            /// @param ctx The context. @param num_columns The number of columns (positive).
            row(context_ref ctx, int num_columns)
                : scope_guard(ctx,
                              init_nk_dynamic(ctx, 0, num_columns)
                  ),
                  m_start_y(detail::panel_y(ctx)) {
            }

            /**
             * @brief Equal columns that share the row's width.
             * @param ctx The context.
             * @param item_height The row's height in pixels; 0 = automatic (must not be negative).
             * @param num_columns The number of columns (positive).
             */
            row(context_ref ctx, float item_height, int num_columns)
                : scope_guard(ctx,
                              init_nk_dynamic(ctx, item_height, num_columns)
                  ),
                  m_start_y(detail::panel_y(ctx)) {
            }

            /**
             * @brief Equal columns of a fixed width.
             * @param ctx The context.
             * @param item_height The row's height in pixels (positive: no automatic height here).
             * @param num_columns The number of columns (positive).
             * @param item_width Every column's width in pixels (positive).
             */
            row(context_ref ctx, float item_height, int num_columns, float item_width)
                : scope_guard(ctx,
                              init_nk_static(ctx, item_height, num_columns, item_width)
                  ),
                  m_start_y(detail::panel_y(ctx)) {
            }

            /// A column list with automatic height: one column per nkx::px / nkx::ratio / nkx::fill argument.
            /// @param ctx The context. @param columns The columns' widths (1 to NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS).
            template<detail::column_width_like... Columns>
                requires (sizeof...(Columns) > 0)
            row(context_ref ctx, const Columns&... columns)
                : row(ctx, 0.0f, columns...) {
            }

            /**
             * @brief A column list: one column per nkx::px / nkx::ratio / nkx::fill argument.
             * @param ctx The context.
             * @param item_height The row's height in pixels; 0 = automatic (must not be negative).
             * @param columns The columns' widths: 1 to NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS of them (checked at compile
             *        time), px widths positive, ratios in (0, 1] adding up to at most 1, fill minimums 0 or above 1.
             */
            template<detail::column_width_like... Columns>
                requires (sizeof...(Columns) > 0)
            row(context_ref ctx, float item_height, const Columns&... columns)
                : scope_guard(ctx,
                              init_nk_template(ctx,
                                               item_height,
                                               std::array <column_width, sizeof...(Columns)>{
                                                   static_cast <column_width>(columns)...
                                               })
                  ),
                  m_start_y(detail::panel_y(ctx)) {
                static_assert(sizeof...(Columns) <= NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS,
                              "nkx::row: too many columns (Nuklear's NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS)");
            }

            /// A column list computed at run time, automatic height (see the overload with a height).
            row(context_ref ctx, std::span <const column_width> columns)
                : row(ctx, 0.0f, columns) {
            }

            /**
             * @brief A column list computed at run time: `nkx::row r(ctx, 25, std::span(app.column_widths));`
             * @param ctx The context.
             * @param item_height The row's height in pixels; 0 = automatic (must not be negative).
             * @param columns The columns' widths, read during the call only: 1 to
             *        NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS of them, with the same rules as the variadic form.
             */
            row(context_ref ctx, float item_height, std::span <const column_width> columns)
                : scope_guard(ctx, init_nk_template(ctx, item_height, columns)),
                  m_start_y(detail::panel_y(ctx)) {
            }

            /// Ends the row; a debug build checks that its widgets fit on one line.
            ~row() {
                DEBUG_ENFORCE(!detail::row_overflowed(context(), m_start_y) &&
                    "nkx::row: more widgets (or wider ones) than fit in one row; check the columns and nkx::width values");
            }

        private:
            static bool init_nk_dynamic(context_ref ctx, float height, int columns) {
                const bool in_panel = detail::current_panel(ctx) != nullptr;
                DEBUG_ENFORCE(in_panel && "nkx::row must be used inside a window or group");
                DEBUG_ENFORCE(columns > 0 && "nkx::row: columns must be positive");
                DEBUG_ENFORCE(height >= 0 && "nkx::row: height must be >= 0 (0 = automatic)");
                if (!in_panel) {
                    return false;
                }
                if (columns <= 0 || height < 0) {
                    return detail::empty_cells(ctx, height, columns);
                }
                nk_layout_row_begin(ctx.native(), NK_DYNAMIC, height, columns);
                nk_layout_row_push(ctx.native(), 1.0f / static_cast <float>(columns));
                return true;
            }

            static bool init_nk_static(context_ref ctx, float height, int columns, float item_width) {
                const bool in_panel = detail::current_panel(ctx) != nullptr;
                DEBUG_ENFORCE(in_panel && "nkx::row must be used inside a window or group");
                DEBUG_ENFORCE(columns > 0 && "nkx::row: columns must be positive");
                DEBUG_ENFORCE(height > 0 && "nkx::row: height of a static row must be positive");
                DEBUG_ENFORCE(item_width > 0 && "nkx::row: item_width must be positive");
                if (!in_panel) {
                    return false;
                }
                if (columns <= 0 || height <= 0 || item_width <= 0) {
                    return detail::empty_cells(ctx, height, columns);
                }
                nk_layout_row_begin(ctx.native(), NK_STATIC, height, columns);
                nk_layout_row_push(ctx.native(), item_width);
                return true;
            }

            static bool init_nk_template(context_ref ctx, float height, std::span <const column_width> columns) {
                return detail::begin_column_list(ctx, height, columns);
            }

            float m_start_y;
    };

    /**
     * @brief Width block: gives the widgets placed inside it a different width, then restores the previous one.
     *
     * Only valid inside an nkx::row with a column count (a column list already sets every width).
     * `value` is nkx::px, nkx::ratio of the row's usable width, or nkx::fill for the rest of the row.
     * A px width wider than the rest of a row with shared columns takes the rest; that can happen when the panel
     * is narrow, so it isn't treated as an error. Blocks nest; each restores the width that was active before it.
     */
    class [[nodiscard]] width {
        public:
            /**
             * @brief Sets the width of the widgets placed while this scope lives.
             * @param ctx The context.
             * @param value nkx::px (positive), nkx::ratio (in (0, 1], fitting in the rest of a row with shared
             *        columns) or plain nkx::fill; nkx::fill(min) is not allowed.
             * @pre Inside an nkx::row with a column count (DEBUG_ENFORCE; in a release build the scope does nothing).
             */
            width(context_ref ctx, column_width value)
                : m_ctx(ctx),
                  m_saved_width(begin_width(ctx, value)) {
            }

            /// Restores the width that was active before the scope.
            ~width() {
                if (m_saved_width) {
                    nk_layout_row_push(m_ctx.native(), *m_saved_width);
                }
            }

            width(const width&) = delete; ///< Not copyable: a scope.
            width& operator =(const width&) = delete; ///< Not copyable: a scope.

        private:
            /// Validates, pushes `value` and returns the width to restore (none for a release build's misuse, which
            /// does nothing)
            static std::optional <float> begin_width(context_ref ctx, column_width value) {
                DEBUG_ENFORCE(detail::in_builder_row(ctx) &&
                    "nkx::width must be used inside an nkx::row with a column count (a column list already sets every width)");
                DEBUG_ENFORCE(!(value.kind == column_width::unit::fill && value.value > 0) &&
                    "nkx::width: nkx::fill(min) is only for nkx::row column lists; use nkx::fill");
                if (!detail::in_builder_row(ctx) || (value.kind == column_width::unit::fill && value.value > 0)) {
                    return std::nullopt;
                }

                const nk_panel* panel = detail::current_panel(ctx);
                const float saved = panel->row.item_width;
                nk_layout_row_push(ctx.native(), panel->row.type == NK_LAYOUT_DYNAMIC_ROW
                                                     ? to_dynamic_row(ctx, value)
                                                     : to_static_row(ctx, value));
                return saved;
            }

            /// The ratio to push in a dynamic row; 0 means the rest of the row
            static float to_dynamic_row(context_ref ctx, column_width value) {
                const nk_panel* panel = detail::current_panel(ctx);
                float pushed = 0.0f;
                switch (value.kind) {
                    case column_width::unit::ratio:
                        DEBUG_ENFORCE(value.value > 0 && value.value <= 1 && "nkx::width: nkx::ratio must be in (0, 1]");
                        DEBUG_ENFORCE(detail::width_fits(ctx, value.value) &&
                            "nkx::width: the value does not fit in the rest of the row");
                        pushed = value.value;
                        break;
                    case column_width::unit::px: {
                        DEBUG_ENFORCE(value.value > 0 && "nkx::width: nkx::px widths must be positive");
                        const float usable = detail::usable_row_width(ctx, panel->row.columns);
                        pushed = usable > 0.0f ? value.value / usable : 0.0f;
                        break;
                    }
                    case column_width::unit::fill:
                        break;
                }
                // Nuklear silently ignores a push that exceeds the row, with no rounding tolerance;
                // a value within rounding of the remaining space (or a px value wider than it) takes the rest
                if (pushed > 0.0f && pushed + panel->row.filled > 1.0f) {
                    pushed = 0.0f;
                }
                return pushed;
            }

            /// The pixel width to push in a static row
            static float to_static_row(context_ref ctx, column_width value) {
                const nk_panel* panel = detail::current_panel(ctx);
                const float usable = detail::usable_row_width(ctx, panel->row.columns);
                switch (value.kind) {
                    case column_width::unit::px:
                        DEBUG_ENFORCE(value.value > 0 && "nkx::width: nkx::px widths must be positive");
                        return value.value;
                    case column_width::unit::ratio:
                        DEBUG_ENFORCE(value.value > 0 && value.value <= 1 && "nkx::width: nkx::ratio must be in (0, 1]");
                        return usable > 0.0f ? value.value * usable : 0.0f;
                    case column_width::unit::fill:
                        return usable > panel->row.item_offset ? usable - panel->row.item_offset : 0.0f;
                }
                return 0.0f;
            }

            context_ref m_ctx;
            std::optional <float> m_saved_width;
    };

    /**
     * @brief Rows that repeat: widgets fill the columns, then wrap onto a new line with the same columns.
     *
     * - grid(ctx, columns)                      equal columns that share the row, automatic height
     * - grid(ctx, height, columns)              equal columns that share the row; height 0 = automatic
     * - grid(ctx, height, columns, item_width)  equal columns of item_width pixels
     * - grid(ctx, [height,] column...)          one column per nkx::px / nkx::ratio / nkx::fill, as nkx::row
     *
     * @code
     * nkx_grid(ctx, 30, 2) { eight checkboxes }               // four lines of two
     * nkx_grid(ctx, 25, nkx::px(120), nkx::fill) { label; value; label; value; }
     * @endcode
     *
     * Every line has the grid's height. Unlike nkx::row it may wrap, so there is no overflow check, and nkx::width
     * doesn't apply (each column has a fixed width). The grid's widgets are its direct content: a row, grid or
     * tree inside it replaces it. Widgets placed after it ends, without a new layout call, get zero width.
     *
     * Every constructor requires an open window or group (DEBUG_ENFORCE). Heights are in pixels; 0 means automatic.
     */
    class [[nodiscard]] grid : public detail::scope_guard <detail::end_rule::always, detail::end_grid> {
        public:
            /// Deleted: a floating-point number isn't a column count; a height comes with the columns:
            /// `grid(ctx, h, n)`.
            template<std::floating_point F>
            grid(context_ref ctx, F not_columns) = delete;

            /// Equal columns that share the width, automatic height.
            /// @param ctx The context. @param num_columns Widgets per line (positive).
            grid(context_ref ctx, int num_columns)
                : grid(ctx, 0.0f, num_columns) {
            }

            /**
             * @brief Equal columns that share the width.
             * @param ctx The context.
             * @param item_height Every line's height in pixels; 0 = automatic (must not be negative).
             * @param num_columns Widgets per line (positive).
             */
            grid(context_ref ctx, float item_height, int num_columns)
                : scope_guard(ctx, init_dynamic(ctx, item_height, num_columns)) {
            }

            /**
             * @brief Equal columns of a fixed width.
             * @param ctx The context.
             * @param item_height Every line's height in pixels (positive).
             * @param num_columns Widgets per line (positive).
             * @param item_width Every column's width in pixels, at least 1; rounded to a whole pixel.
             */
            grid(context_ref ctx, float item_height, int num_columns, float item_width)
                : scope_guard(ctx, init_static(ctx, item_height, num_columns, item_width)) {
            }

            /// A column list with automatic height, as for nkx::row.
            /// @param ctx The context. @param columns The columns' widths (1 to NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS).
            template<detail::column_width_like... Columns>
                requires (sizeof...(Columns) > 0)
            grid(context_ref ctx, const Columns&... columns)
                : grid(ctx, 0.0f, columns...) {
            }

            /**
             * @brief A column list, as for nkx::row: one column per nkx::px / nkx::ratio / nkx::fill argument.
             * @param ctx The context.
             * @param item_height Every line's height in pixels; 0 = automatic (must not be negative).
             * @param columns The columns' widths, with the same rules as nkx::row's column list.
             */
            template<detail::column_width_like... Columns>
                requires (sizeof...(Columns) > 0)
            grid(context_ref ctx, float item_height, const Columns&... columns)
                : scope_guard(ctx,
                              detail::begin_column_list(ctx, item_height,
                                                        std::array <column_width, sizeof...(Columns)>{
                                                            static_cast <column_width>(columns)...
                                                        })) {
                static_assert(sizeof...(Columns) <= NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS,
                              "nkx::grid: too many columns (Nuklear's NK_MAX_LAYOUT_ROW_TEMPLATE_COLUMNS)");
            }

            /// A column list computed at run time, automatic height (see nkx::row).
            grid(context_ref ctx, std::span <const column_width> columns)
                : grid(ctx, 0.0f, columns) {
            }

            /**
             * @brief A column list computed at run time (see nkx::row).
             * @param ctx The context.
             * @param item_height Every line's height in pixels; 0 = automatic (must not be negative).
             * @param columns The columns' widths, read during the call only.
             */
            grid(context_ref ctx, float item_height, std::span <const column_width> columns)
                : scope_guard(ctx, detail::begin_column_list(ctx, item_height, columns)) {
            }

        private:
            static bool init_dynamic(context_ref ctx, float height, int columns) {
                const bool in_panel = detail::current_panel(ctx) != nullptr;
                DEBUG_ENFORCE(in_panel && "nkx::grid must be used inside a window or group");
                DEBUG_ENFORCE(columns > 0 && "nkx::grid: columns must be positive");
                DEBUG_ENFORCE(height >= 0 && "nkx::grid: height must be >= 0 (0 = automatic)");
                if (!in_panel) {
                    return false;
                }
                if (columns <= 0 || height < 0) {
                    return detail::empty_cells(ctx, height, columns);
                }
                nk_layout_row_dynamic(ctx.native(), height, columns);
                return true;
            }

            static bool init_static(context_ref ctx, float height, int columns, float item_width) {
                const bool in_panel = detail::current_panel(ctx) != nullptr;
                DEBUG_ENFORCE(in_panel && "nkx::grid must be used inside a window or group");
                DEBUG_ENFORCE(columns > 0 && "nkx::grid: columns must be positive");
                DEBUG_ENFORCE(height > 0 && "nkx::grid: height of a grid with fixed widths must be positive");
                DEBUG_ENFORCE(item_width >= 1.0f && "nkx::grid: item_width must be at least one pixel");
                if (!in_panel) {
                    return false;
                }
                if (columns <= 0 || height <= 0 || item_width < 1.0f) {
                    return detail::empty_cells(ctx, height, columns);
                }
                nk_layout_row_static(ctx.native(), height, static_cast <int>(item_width + 0.5f), columns);
                return true;
            }
    };

    /**
     * @brief Leaves `cells` cells of the current row empty.
     *
     * A skipped cell is an invisible widget: it takes the next column (or the current nkx::width) and counts
     * toward the row's columns.
     *
     * @code
     * nkx_row(ctx, 25, nkx::fill, nkx::px(80)) { nkx::spacing(ctx); (void)nkx::button(ctx, "OK"); }  // right-aligned
     * nkx_width(ctx, nkx::px(20)) nkx::spacing(ctx);                                       // a 20 px gap
     * @endcode
     *
     * @param ctx The context.
     * @param cells How many cells to skip (positive).
     * @pre Inside a window or group (DEBUG_ENFORCE).
     */
    inline void spacing(context_ref ctx, int cells = 1) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::spacing must be used inside a window or group");
        DEBUG_ENFORCE(cells > 0 && "nkx::spacing: cells must be positive");
        // nk_spacer takes exactly one cell; nk_spacing has its own wrap-around logic, which one-line rows don't need
        for (int i = 0; i < cells; ++i) {
            nk_spacer(ctx.native());
        }
    }

    namespace detail {
        /**
         * @brief The cell Nuklear will give the next widget of the panel being built, peeked without taking it, as
         * nk_panel_alloc_space gives it (unrounded: a group, a text or a spacer is placed so).
         *
         * nk_widget_bounds peeks a widget that starts the row's next line with the full line's item_offset, which
         * Nuklear resets when it starts the line (nk_panel_layout): the width of a ratio, dynamic-row or template
         * cell (nk_layout_row with NK_DYNAMIC, nk_layout_row_begin with NK_DYNAMIC, nk_layout_row_template) adds
         * its fraction, up to half a pixel off, and x, in every row that keeps an offset (the static ones too),
         * takes it back with a float's rounding. Peeked here as on the new line, the offset restored after. Outside
         * a window or group, the empty rectangle (as nk_widget_bounds gives).
         */
        [[nodiscard]] inline struct nk_rect peek_cell(const nk_context* ctx) noexcept {
            if (current_panel(ctx) == nullptr) {
                return nk_rect(0, 0, 0, 0);
            }
            nk_panel* layout = ctx->current->layout; // (Nuklear's own peek moves the panel's state and back alike)
            const float offset = layout->row.item_offset;
            if (layout->row.index >= layout->row.columns) {
                layout->row.item_offset = 0;
            }
            const struct nk_rect cell = nk_widget_bounds(ctx);
            layout->row.item_offset = offset;
            return cell;
        }

        /// The bounds Nuklear will give the next widget (peek_cell cut to whole pixels toward zero, as nk_widget
        /// does), as nkx::next_widget_bounds returns them.
        [[nodiscard]] inline struct nk_rect peek_widget_bounds(const nk_context* ctx) noexcept {
            const struct nk_rect cell = peek_cell(ctx);
            const auto whole = [](float v) { return static_cast <float>(static_cast <int>(v)); };
            return nk_rect(whole(cell.x), whole(cell.y), whole(cell.w), whole(cell.h));
        }
    }

    /**
     * @brief Returns the bounds the next widget will get, in screen coordinates, without taking its cell.
     *
     * Cut to whole pixels, as Nuklear does when it places a widget through nk_widget (a button, a field, a
     * slider...), so the result equals that widget's bounds exactly, on a row's next line too (nk_widget_bounds
     * alone returns the unrounded value, and there its width is off). A text or a group gets the cell unrounded.
     * Useful for custom drawing or placing a popup next to the widget.
     *
     * @pre Inside a window or group (DEBUG_ENFORCE).
     */
    [[nodiscard]] inline nkx::rect next_widget_bounds(context_ref ctx) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::next_widget_bounds must be used inside a window or group");
        return detail::peek_widget_bounds(ctx.native());
    }

    namespace detail {
        /// A popup's size by the rule shared by combos, dropdowns and menus: a zero width is the header's (the next
        /// cell's); the height is the most the popup gets (Nuklear's popups are as tall as their content up to it),
        /// and a zero height is `fit` (a combo's items) or, when `fit` is 0, the room from the header down to its
        /// window's bottom. (Never unlimited: Nuklear takes a popup's whole height as its window's, for the mouse too)
        [[nodiscard]] inline struct nk_vec2 popup_size(context_ref ctx, struct nk_vec2 size, float fit = 0) {
            const struct nk_rect header = next_widget_bounds(ctx);
            if (size.x == 0) {
                size.x = header.w;
            }
            if (size.y == 0) {
                const nk_window* win = ctx.native()->current;
                const float room = win != nullptr ? win->bounds.y + win->bounds.h - (header.y + header.h) : 0;
                size.y = fit > 0 ? fit : std::max(room, 1.0f);
            }
            return size;
        }
    }

    /**
     * @brief Minimum row height block: rows with automatic height that start inside it are at least `height` tall.
     *
     * Rows with an explicit height ignore it. At the end the previous minimum is restored (Nuklear's own reset
     * goes back to the font-based default instead). It applies to the current panel only; a group opened inside
     * starts with the default. Nuklear itself resets the minimum when a tree node is pushed and when the font
     * changes, so rows after those, inside the block, get the default.
     */
    class [[nodiscard]] min_row_height {
        public:
            /**
             * @brief Sets the minimum height of automatic-height rows while this scope lives.
             * @param ctx The context.
             * @param height The minimum in pixels (positive).
             * @pre Inside a window or group (DEBUG_ENFORCE; in a release build the scope does nothing).
             */
            min_row_height(context_ref ctx, float height)
                : m_ctx(ctx),
                  m_saved_height(begin_min_height(ctx, height)) {
            }

            /// Restores the minimum that was active before the scope.
            ~min_row_height() {
                if (m_saved_height) {
                    nk_layout_set_min_row_height(m_ctx.native(), *m_saved_height);
                }
            }

            min_row_height(const min_row_height&) = delete; ///< Not copyable: a scope.
            min_row_height& operator =(const min_row_height&) = delete; ///< Not copyable: a scope.

        private:
            /// Validates, sets `height` and returns the minimum to restore (none for a release build's misuse, which
            /// does nothing)
            static std::optional <float> begin_min_height(context_ref ctx, float height) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::min_row_height must be used inside a window or group");
                DEBUG_ENFORCE(height > 0 && "nkx::min_row_height: height must be positive");
                if (detail::current_panel(ctx) == nullptr || height <= 0) {
                    return std::nullopt;
                }
                const float saved = detail::current_panel(ctx)->row.min_height;
                nk_layout_set_min_row_height(ctx.native(), height);
                return saved;
            }

            context_ref m_ctx;
            std::optional <float> m_saved_height;
    };

    /**
     * @brief The geometry of a layout space: its bounds and conversions between space and screen coordinates.
     *
     * Obtained from an nkx::space scope (its methods or view()), or from nkx::current_space(ctx) inside one. A view
     * is a plain value: it stays valid after the space ends, describing where the space was.
     */
    class space_view {
        public:
            /**
             * @brief A space whose top-left corner is at `origin`.
             * @param origin The space's top-left corner in screen coordinates.
             * @param width The space's width in pixels.
             * @param height The space's height in pixels.
             */
            constexpr space_view(struct nk_vec2 origin, float width, float height) noexcept
                : m_origin(origin),
                  m_width(width),
                  m_height(height) {
            }

            /// Returns the space in screen coordinates (unlike Nuklear's nk_layout_space_bounds, which reports the
            /// panel's top instead of the space's and adds the row spacing to the height).
            [[nodiscard]] nkx::rect bounds() const noexcept {
                return nk_rect(m_origin.x, m_origin.y, m_width, m_height);
            }

            /// Converts a point from space coordinates (origin at the space's top-left corner) to screen coordinates.
            [[nodiscard]] nkx::point to_screen(nkx::point local) const noexcept {
                return {local.x + m_origin.x, local.y + m_origin.y};
            }

            /// Converts a rectangle from space coordinates to screen coordinates (its size is unchanged).
            [[nodiscard]] nkx::rect to_screen(nkx::rect local) const noexcept {
                return local.moved(m_origin.x, m_origin.y);
            }

            /// Converts a point from screen coordinates (e.g. the mouse position) to space coordinates.
            [[nodiscard]] nkx::point to_local(nkx::point screen) const noexcept {
                return {screen.x - m_origin.x, screen.y - m_origin.y};
            }

            /// Converts a rectangle from screen coordinates to space coordinates (its size is unchanged).
            [[nodiscard]] nkx::rect to_local(nkx::rect screen) const noexcept {
                return screen.moved(-m_origin.x, -m_origin.y);
            }

        private:
            struct nk_vec2 m_origin;
            float m_width;
            float m_height;
    };

    /**
     * @brief Returns the layout space being built (inside nkx_space, or a helper called there): its bounds and
     * coordinate conversions, as the nkx::space scope's methods give them.
     *
     * @pre Inside an nkx::space (DEBUG_ENFORCE; a release build returns an empty view at (0, 0)). Unlike the scope's
     * own methods, this is not available inside a group nested in the space: the group has its own layout.
     */
    [[nodiscard]] inline space_view current_space(context_ref ctx) {
        DEBUG_ENFORCE(detail::in_space(ctx) && "nkx::current_space must be used inside nkx::space");
        if (!detail::in_space(ctx)) {
            return space_view(nk_vec2(0.0f, 0.0f), 0.0f, 0.0f); // (a release build's misuse: an empty view)
        }
        const nk_panel* panel = detail::current_panel(ctx);
        // Nuklear's row height for a space is its height plus the vertical spacing
        const float height = panel->row.height - ctx.native()->style.window.spacing.y;
        return space_view(nk_layout_space_to_screen(ctx.native(), nk_vec2(0.0f, 0.0f)), panel->bounds.w, height);
    }

    /**
     * @brief Layout space: one line of the panel, as wide as the panel and `height` pixels tall, where each
     * widget is placed at its own rectangle with nkx::at.
     *
     * @code
     * nkx_space(ctx, 200) {
     *     nkx_at(ctx, {10, 10, 100, 30}) nk_button_label(ctx, "A");
     *     nkx_at(ctx, node.bounds) { nkx_group(ctx, node.name, nkx::group_flags::border) { ... } }
     * }
     * @endcode
     *
     * - Widgets may overlap. They are drawn in call order (later ones on top), and each one gets the input
     *   in its own bounds, so a click where two overlap reaches both.
     * - `height` only decides how far the parent moves down: widgets below it overlap the following rows.
     *   Widgets beyond the right edge widen the panel's content, so a horizontal scrollbar appears.
     * - Rows don't nest inside a space (one panel has one layout); nest them through a group placed with nkx::at.
     *
     * To use bounds() or the coordinate conversions, declare the scope instead of using the macro:
     * `nkx::space s(ctx, 200);`. They stay valid inside groups nested in the space.
     */
    class [[nodiscard]] space : public detail::scope_guard <detail::end_rule::always, detail::end_space> {
        public:
            /**
             * @brief Begins a layout space on the next line of the current panel.
             * @param ctx The context.
             * @param height The space's height in pixels (positive).
             * @pre Inside a window or group (DEBUG_ENFORCE; with a release build's misuse nkx::at in the space places
             *      nothing).
             */
            space(context_ref ctx, float height)
                : scope_guard(ctx,
                              init_nk_space(ctx, height)
                  ),
                  m_view(view_of(ctx, height)) {
            }

            /// Returns the space in screen coordinates (see nkx::space_view::bounds).
            [[nodiscard]] nkx::rect bounds() const noexcept { return m_view.bounds(); }

            /// Converts a point from space coordinates (origin at the space's top-left corner) to screen coordinates.
            [[nodiscard]] nkx::point to_screen(nkx::point local) const noexcept { return m_view.to_screen(local); }
            /// Converts a rectangle from space coordinates to screen coordinates.
            [[nodiscard]] nkx::rect to_screen(nkx::rect local) const noexcept { return m_view.to_screen(local); }

            /// Converts a point from screen coordinates (e.g. the mouse position) to space coordinates.
            [[nodiscard]] nkx::point to_local(nkx::point screen) const noexcept { return m_view.to_local(screen); }
            /// Converts a rectangle from screen coordinates to space coordinates.
            [[nodiscard]] nkx::rect to_local(nkx::rect screen) const noexcept { return m_view.to_local(screen); }

            /// Returns the geometry alone (what nkx::current_space gives inside the space).
            [[nodiscard]] const space_view& view() const noexcept { return m_view; }

        private:
            /// Always pixel mode (ratio mode measures heights including the row spacing, and doesn't grow the
            /// scrollable area) with no widget limit (Nuklear starts a second space below the first one after
            /// `widget_count` widgets)
            static bool init_nk_space(context_ref ctx, float height) {
                const bool in_panel = detail::current_panel(ctx) != nullptr;
                DEBUG_ENFORCE(in_panel && "nkx::space must be used inside a window or group");
                DEBUG_ENFORCE(height > 0 && "nkx::space: height must be positive");
                if (!in_panel) {
                    return false;
                }
                if (height <= 0) {
                    return detail::empty_cells(ctx, 0, 1); // (no space: nkx::at in it places nothing)
                }
                nk_layout_space_begin(ctx.native(), NK_STATIC, height, std::numeric_limits <int>::max());
                return true;
            }

            /// The space begun (an empty view when it wasn't: a release build's misuse)
            static space_view view_of(context_ref ctx, float height) {
                if (!detail::in_space(ctx)) {
                    return space_view(nk_vec2(0.0f, 0.0f), 0.0f, 0.0f);
                }
                return space_view(nk_layout_space_to_screen(ctx.native(), nk_vec2(0.0f, 0.0f)),
                                  detail::current_panel(ctx)->bounds.w, height);
            }

            space_view m_view;
    };

    /**
     * @brief Placement of one widget inside an nkx::space: `rect` is in pixels, relative to the space's top-left
     * corner.
     *
     * Nuklear keeps a placement for every following widget; nkx::at ends it at the end of the block, so a widget
     * placed without nkx::at gets zero size instead of silently landing on top of the previous one. A group counts
     * as one widget, so `nkx_at(ctx, r) { nkx_group(...) { ... } }` places a whole panel.
     */
    class [[nodiscard]] at {
        public:
            /**
             * @brief Places the next widget at `rect`.
             * @param ctx The context.
             * @param rect The widget's bounds in pixels, relative to the space's top-left corner; width and height
             *        must not be negative.
             * @pre Inside an nkx::space (DEBUG_ENFORCE; in a release build nothing is placed).
             */
            at(context_ref ctx, nkx::rect rect)
                : m_ctx(ctx),
                  m_start_index(begin_at(ctx, rect)) {
            }

            /// Ends the placement; a debug build checks that at most one widget used it.
            ~at() {
                if (!detail::in_space(m_ctx)) {
                    return; // (a release build's misuse: it placed nothing)
                }
                DEBUG_ENFORCE(detail::current_panel(m_ctx)->row.index - m_start_index <= 1 &&
                    "nkx::at places one widget; give each widget its own nkx::at (or put them in a group)");
                nk_layout_space_push(m_ctx.native(), nk_rect(0.0f, 0.0f, 0.0f, 0.0f));
            }

            at(const at&) = delete; ///< Not copyable: a scope.
            at& operator =(const at&) = delete; ///< Not copyable: a scope.

        private:
            /// Validates, places `rect` and returns the widget count so far, to check that one widget used it
            static int begin_at(context_ref ctx, struct nk_rect rect);

            context_ref m_ctx;
            int m_start_index;
    };

    /**
     * @brief Places the widgets that follow at `rect`, inside an nkx::space: nkx::at without its scope or its
     * one-widget check.
     *
     * Meant for a helper whose caller sets up the space (a function that places and draws its own widget). Nuklear
     * keeps the placement for every following widget until the next one; nkx::at ends its own instead.
     *
     * @param ctx The context.
     * @param rect_arg The bounds in pixels, relative to the space's top-left corner; width and height must not be
     *        negative.
     * @pre Inside an nkx::space (DEBUG_ENFORCE; in a release build nothing is placed).
     */
    inline void place(context_ref ctx, nkx::rect rect_arg) {
        const struct nk_rect rect = rect_arg;
        DEBUG_ENFORCE(detail::in_space(ctx) && "nkx::place must be used inside nkx::space");
        DEBUG_ENFORCE(rect.w >= 0 && rect.h >= 0 && "nkx::place: width and height must not be negative");
        if (!detail::in_space(ctx) || rect.w < 0 || rect.h < 0) {
            return; // (a release build's misuse: nothing placed)
        }
        nk_layout_space_push(ctx.native(), rect);
    }

    inline int at::begin_at(context_ref ctx, struct nk_rect rect) {
        DEBUG_ENFORCE(detail::in_space(ctx) && "nkx::at must be used inside nkx::space");
        if (!detail::in_space(ctx)) {
            return 0;
        }
        place(ctx, rect);
        return detail::current_panel(ctx)->row.index;
    }

    /// True if widgets built now are disabled: inside a disabled scope (nkx_disabled). A read-only window doesn't count
    /// (Nuklear makes every window under the top one read-only). False outside a window.
    [[nodiscard]] inline bool is_disabled(context_ref ctx) noexcept {
        return detail::is_disabled(ctx.native());
    }

    /// A layout cell taken by nkx::cell or nkx::reserve.
    struct cell_result {
        nkx::rect bounds{}; ///< The cell in screen coordinates.
        bool visible{false};     ///< Not clipped away: there is something to draw.
        bool disabled{false};    ///< Widgets built now are disabled (as nkx::is_disabled reports).
    };

    /**
     * @brief Takes the next cell of the row, as a widget would, for drawing of one's own.
     *
     * No input is read (nkx::custom_widget reads it).
     *
     * @return The cell's bounds, whether it is visible and whether widgets are disabled; an empty result (not
     *         visible) outside a window.
     * @pre Inside a window or group (DEBUG_ENFORCE).
     */
    [[nodiscard]] inline cell_result cell(context_ref ctx) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::cell must be used inside a window or group");
        cell_result r;
        if (detail::current_panel(ctx) == nullptr) {
            return r;
        }
        struct nk_rect bounds{};
        r.visible = nk_widget(&bounds, ctx.native()) != NK_WIDGET_INVALID;
        r.bounds = bounds;
        r.disabled = is_disabled(ctx);
        return r;
    }

    /**
     * @brief Starts a row `height` pixels tall with one column and takes its cell: an area claimed for drawing
     * (nkx::cell in a row of its own).
     *
     * @return As nkx::cell; an empty result outside a window.
     * @pre Inside a window or group (DEBUG_ENFORCE).
     */
    inline cell_result reserve(context_ref ctx, float height) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::reserve must be used inside a window or group");
        if (detail::current_panel(ctx) == nullptr) {
            return {};
        }
        nk_layout_row_dynamic(ctx.native(), height, 1);
        return cell(ctx);
    }

    /// Returns the height in pixels of a titled group's header (its title bar), as Nuklear sizes it from the current
    /// font and style: the group's content starts below it.
    [[nodiscard]] inline float group_header_height(context_ref ctx) noexcept {
        const nk_context* native = ctx.native();
        const float font = native->style.font != nullptr ? native->style.font->height : 0;
        return font + 2 * native->style.window.header.padding.y + 2 * native->style.window.header.label_padding.y;
    }

    /// Returns the height in pixels left in the current window or group below the rows so far (0 outside one), in
    /// whole pixels: the height to give a last row that fills the panel.
    [[nodiscard]] inline float remaining_height(context_ref ctx) noexcept {
        const nk_context* native = ctx.native();
        if (native->current == nullptr || native->current->layout == nullptr) {
            return 0;
        }
        // The next row starts after the current one (its height includes the row spacing); the panel's bounds run
        // to its bottom edge, its clip stops short of it by the panel's padding
        const struct nk_panel* p = native->current->layout;
        const struct nk_style_window& ws = native->style.window;
        float padding = ws.padding.y;
        switch (p->type) {
            case NK_PANEL_GROUP: padding = ws.group_padding.y; break;
            case NK_PANEL_POPUP: padding = ws.popup_padding.y; break;
            case NK_PANEL_CONTEXTUAL: padding = ws.contextual_padding.y; break;
            case NK_PANEL_COMBO: padding = ws.combo_padding.y; break;
            case NK_PANEL_MENU: padding = ws.menu_padding.y; break;
            case NK_PANEL_TOOLTIP: padding = ws.tooltip_padding.y; break;
            default: break;
        }
        const float next = p->at_y + p->row.height;
        const float bottom = p->bounds.y + p->bounds.h;
        return std::max(0.0f, std::floor(bottom - next - ws.spacing.y - padding));
    }

    /**
     * @brief Group flags: the subset of Nuklear's nk_panel_flags that is meaningful for a group.
     *
     * Omitted on purpose:
     * - movable, scalable, background, scale_left: a group's bounds come from its cell in the parent row.
     *   movable also disables the skip-when-clipped check, so the group would be built even when off-screen.
     * - closable, minimizable: a group's flags are rebuilt from the arguments every frame, so a click
     *   would only last one frame.
     */
    enum class group_flags : nk_flags {
        border = NK_WINDOW_BORDER, ///< Draws a border around the group
        title = NK_WINDOW_TITLE, ///< Shows the title in a header
        no_scrollbar = NK_WINDOW_NO_SCROLLBAR, ///< Removes the scrollbar
        scroll_auto_hide = NK_WINDOW_SCROLL_AUTO_HIDE, ///< Hides the scrollbar after a period of inactivity
        no_input = NK_WINDOW_NO_INPUT ///< Ignores input (mouse, keyboard) for the group
    };

    /// Lets group_flags values combine into nkx::flags<group_flags> with |, &, ^ and ~.
    NKX_DECLARE_FLAGS(group_flags);

    /**
     * @brief Group scope: a panel inside the current panel, the only way to nest layouts.
     *
     * nk_group_*begin on construction; nk_group_end on destruction, only if the group opened. Use it through
     * the nkx_group macro, or test the scope before adding widgets:
     * @code
     * nkx_row(ctx, 200, 2) {
     *     nkx_group(ctx, "sidebar", nkx::group_flags::border) { ... }
     *     nkx_group(ctx, log_scroll) { ... }
     * }
     * @endcode
     *
     * - A group is one widget of the parent row: it takes the row's next cell and gets that cell's size.
     *   The cell is taken even when the group is scrolled or clipped out of view and its body is skipped.
     * - Its height is the row's height, so put it in a row with an explicit height: in an automatic-height
     *   row it is one text line tall.
     * - Inside, the group has its own rows, scrollbar and clipping. Window queries still describe the
     *   enclosing window, and a read-only window makes its groups read-only.
     * - Plain and titled groups keep their scroll position in the enclosing window, keyed by `name`: the
     *   name must be stable across frames and unique within the whole window, nested groups included.
     *   The titled form separates that name from a displayed title that may change every frame.
     * - Scrolled groups keep their scroll position in the caller's nk_scroll instead: Nuklear reads it at
     *   begin and writes it back while the group is open, so it must persist across frames (member,
     *   static...). Setting it between frames scrolls the group. The title is display-only, shown with
     *   group_flags::title, and need not be unique.
     *
     * Every constructor requires an open window or group (DEBUG_ENFORCE; in a release build the group doesn't
     * open).
     */
    class [[nodiscard]] group : public detail::scope_guard <detail::end_rule::if_open, nk_group_end> {
        public:
            /**
             * @brief A group identified by a name, which is also its title when group_flags::title is given.
             * @param ctx The context.
             * @param name The group's identity for its scroll state: non-empty, stable across frames and unique in
             *        the window (the same identity as nkx::id(name), for nkx::group_scroll).
             * @param gflags The group's flags.
             */
            template<detail::text_like Name>
            group(context_ref ctx, const Name& name, flags <group_flags> gflags = {})
                : scope_guard(ctx, begin_named(ctx, detail::to_null_terminated(name).c_str(), gflags)) {
            }

            /**
             * @brief A group identified by a key, without a title (the titled form gives one).
             * @param ctx The context.
             * @param key The group's identity for its scroll state: a non-empty nkx::id, unique in the window.
             * @param gflags The group's flags; group_flags::title is not allowed (DEBUG_ENFORCE; in a release build
             *        the group doesn't open).
             */
            group(context_ref ctx, nkx::id key, flags <group_flags> gflags = {})
                : scope_guard(ctx, begin_plain(ctx, key, gflags)) {
            }

            /**
             * @brief A group with a stable identity and a separate displayed title.
             * @param ctx The context.
             * @param name The group's identity for its scroll state (a name or a key): non-empty and unique in the
             *        window.
             * @param title The text shown in the header with group_flags::title; it may change every frame.
             * @param gflags The group's flags.
             */
            template<detail::text_like Title>
            group(context_ref ctx, nkx::id name, const Title& title, flags <group_flags> gflags = {})
                : scope_guard(ctx,
                              begin_titled(ctx, name, detail::to_null_terminated(title).c_str(), gflags)) {
            }

            /**
             * @brief A group whose scroll position lives in the caller's `scroll`.
             * @param ctx The context.
             * @param[in,out] scroll The scroll offsets: read when the group begins and written while it is open.
             *        It must persist across frames; Nuklear keeps pointers into it until the group ends.
             * @param title The text shown with group_flags::title (display only, need not be unique).
             * @param gflags The group's flags.
             */
            template<detail::text_like Title>
            group(context_ref ctx, nk_scroll& scroll, const Title& title, flags <group_flags> gflags = {})
                : scope_guard(ctx,
                              begin_scrolled(ctx,
                                             scroll,
                                             detail::to_null_terminated(title).c_str(),
                                             gflags)) {
            }

            /// Deleted: Nuklear keeps pointers to the offsets until the group ends, so a temporary would dangle.
            template<detail::text_like Title>
            group(context_ref ctx, nk_scroll&& scroll, const Title& title, flags <group_flags> gflags = {}) = delete;

            /**
             * @brief A group whose scroll position lives in the caller's `scroll`, without a header.
             * @param ctx The context.
             * @param[in,out] scroll The scroll offsets, which must persist across frames (see the titled form).
             * @param gflags The group's flags; group_flags::title is not allowed (it would draw an empty header;
             *        DEBUG_ENFORCE).
             */
            group(context_ref ctx, nk_scroll& scroll, flags <group_flags> gflags = {})
                : scope_guard(ctx,
                              begin_untitled(ctx, scroll, gflags)) {
            }

            /// Deleted: a temporary nk_scroll would dangle (see above).
            group(context_ref ctx, nk_scroll&& scroll, flags <group_flags> gflags = {}) = delete;

        private:
            static bool begin_named(context_ref ctx, const char* name, flags <group_flags> gflags) {
                DEBUG_ENFORCE(*name != '\0' && "nkx::group: a name or a key identifies the group's scroll state");
                return begin_titled(ctx, nkx::id(std::string_view(name)), name, gflags);
            }

            static bool begin_plain(context_ref ctx, nkx::id key, flags <group_flags> gflags) {
                DEBUG_ENFORCE(!gflags.has(group_flags::title) &&
                              "nkx::group: a group identified by a key has no title to show; use group(ctx, key, title, flags)");
                if (gflags.has(group_flags::title)) {
                    return false; // (a release build's misuse: it doesn't open)
                }
                return begin_titled(ctx, key, "", gflags);
            }

            static bool begin_titled(context_ref ctx, nkx::id name, const char* title, flags <group_flags> gflags) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::group must be used inside a window or group");
                DEBUG_ENFORCE(!name.empty() && "nkx::group: a name or a key identifies the group's scroll state");
                if (detail::current_panel(ctx) == nullptr || name.empty()) {
                    return false;
                }
                return is_open(nk_group_begin_titled(ctx.native(), detail::id_text(name).c_str(), title,
                                                     detail::to_nk(gflags)));
            }

            static bool begin_scrolled(context_ref ctx, nk_scroll& scroll, const char* title,
                                       flags <group_flags> gflags) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::group must be used inside a window or group");
                return is_open(nk_group_scrolled_begin(ctx.native(), &scroll, title, detail::to_nk(gflags)));
            }

            static bool begin_untitled(context_ref ctx, nk_scroll& scroll, flags <group_flags> gflags) {
                DEBUG_ENFORCE(!gflags.has(group_flags::title) &&
                              "nkx::group: group_flags::title needs a title; use group(ctx, scroll, title, flags)");
                return begin_scrolled(ctx, scroll, "", gflags);
            }

            /// Only 1 means open: 0 = clipped, NK_WINDOW_CLOSED / NK_WINDOW_MINIMIZED = already ended by Nuklear
            static bool is_open(nk_bool rc) noexcept {
                return rc == 1;
            }
    };

    /**
     * @brief Returns the scroll offset in pixels of the group identified by `name` in the current window.
     *
     * For a group opened by a name or key (not one scrolled through an nk_scroll of yours), and for an
     * nkx::list_view by its name. Works before, inside or after the group, as long as its window is being built.
     *
     * @param ctx The context.
     * @param name The group's identity, as given to nkx::group.
     * @return The offset; zero if the group has no scroll state yet.
     * @pre A window is being built (DEBUG_ENFORCE; a release build returns zero).
     */
    [[nodiscard]] inline nkx::point group_scroll(context_ref ctx, nkx::id name) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::group_scroll must be used inside the group's window");
        nk_scroll offset{};
        if (ctx.native()->current == nullptr) {
            return {};
        }
        const std::string id = detail::id_text(name);
        // (a group with no scroll state yet: zero, without Nuklear's lookup, which would add the state to the window)
        const nk_hash key = nk_murmur_hash(id.data(), static_cast <int>(id.size()), NK_PANEL_GROUP);
        bool known = false;
        for (const nk_table* t = ctx.native()->current->tables; t != nullptr && !known; t = t->next) {
            known = std::find(t->keys, t->keys + t->size, key) != t->keys + t->size;
        }
        if (!known) {
            return {};
        }
        nk_group_get_scroll(ctx.native(), id.c_str(), &offset.x, &offset.y);
        return detail::from_scroll(offset.x, offset.y);
    }

    /**
     * @brief Scrolls the group identified by `name` in the current window to `offset` (pixels); takes effect when
     * the group is next built.
     *
     * @param ctx The context.
     * @param name The group's identity, as given to nkx::group or nkx::list_view.
     * @param offset The new scroll offset in pixels.
     * @pre A window is being built (DEBUG_ENFORCE; in a release build nothing happens).
     * @see nkx::group_scroll
     */
    inline void set_group_scroll(context_ref ctx, nkx::id name, nkx::point offset) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::set_group_scroll must be used inside the group's window");
        if (ctx.native()->current == nullptr) {
            return;
        }
        const nk_scroll s = detail::to_scroll(offset);
        nk_group_set_scroll(ctx.native(), detail::id_text(name).c_str(), s.x, s.y);
    }

    // =========================================================================
    // nkx::list_view
    // =========================================================================

    /// Options of nkx::list_view: `{.row_height = 20, .columns = 1, .flags = nkx::group_flags::border}`.
    struct list_view_options {
        float row_height = 0;       ///< Every row's height in pixels (required, positive; rounded to whole pixels).
        int columns = 1;            ///< Cells per row: each index fills one row of this many widgets (positive).
        nkx::flags <group_flags> flags{}; ///< As for a group, but without group_flags::title (its identity would show).
    };

    namespace detail {
        /// A list view's row height in whole pixels, as Nuklear lays the rows out: the option rounded, at least 1
        [[nodiscard]] inline int list_view_row_height(const list_view_options& options) {
            return std::max(1, static_cast <int>(std::lround(options.row_height)));
        }

        /// The distance between rows of a list view: its height plus the window's vertical spacing, as Nuklear counts
        [[nodiscard]] inline int list_view_stride(const nk_context* ctx, const list_view_options& options) {
            return list_view_row_height(options) +
                   std::max(0, static_cast <int>(ctx->style.window.spacing.y));
        }
    }

    /**
     * @brief A scrolled list that builds only the rows on screen, for any number of rows: loop over it to get the
     * visible indices.
     *
     * @code
     * nkx_row(ctx, 300, 1) {
     *     for (std::size_t i : nkx::list_view(ctx, {.row_height = 20}, "log", app.lines.size())) {
     *         nkx::label(ctx, app.lines[i]);        // the row layout (row_height, columns) is already set
     *     }
     * }
     * @endcode
     *
     * - It is a group underneath: it fills the next cell of the row, `name` is its identity in the window, and
     *   nkx::group_scroll / nkx::set_group_scroll work with the same name (nkx::scroll_list_view_to scrolls to a row).
     * - The loop gets nothing when the list is scrolled out of view or collapsed; the view ends after the loop (a
     *   temporary in a range-for lives until the loop ends). Declared (`nkx::list_view view(...)`), it also tells
     *   first(), count() and total().
     * - Lay out exactly one row (`columns` widgets) per index: the rows must all be `row_height` tall. The view
     *   scrolls by whole rows. If the list shrinks while scrolled past its new end, the loop gets nothing until
     *   the view is scrolled back (Nuklear would report a negative count).
     */
    class [[nodiscard]] list_view {
        public:
            /**
             * @brief Begins the list view and computes the visible rows.
             *
             * The options come right after the context, as for every widget.
             *
             * @param ctx The context.
             * @param options The row height (required), the columns and the flags.
             * @param name The view's identity in the window (a name or a key), as for a group.
             * @param count The number of rows (at most INT_MAX).
             * @pre Inside a window or group, with valid options and no group_flags::title (DEBUG_ENFORCE; in a
             *      release build the view doesn't open and the loop gets nothing).
             */
            list_view(context_ref ctx, const list_view_options& options, nkx::id name, std::size_t count)
                : m_total(count) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::list_view must be used inside a window or group");
                DEBUG_ENFORCE(options.row_height > 0 && "nkx::list_view: row_height is required");
                DEBUG_ENFORCE(options.columns > 0 && "nkx::list_view: columns must be positive");
                DEBUG_ENFORCE(count <= static_cast <std::size_t>(std::numeric_limits <int>::max()) &&
                              "nkx::list_view: too many rows for Nuklear (int)");
                DEBUG_ENFORCE(!options.flags.has(group_flags::title) &&
                              "nkx::list_view: no title (Nuklear would show its identity); put a label above it");
                if (detail::current_panel(ctx) == nullptr || !(options.row_height > 0) || options.columns <= 0 ||
                    count > static_cast <std::size_t>(std::numeric_limits <int>::max()) ||
                    options.flags.has(group_flags::title)) {
                    return; // (a release build's misuse: the view doesn't open)
                }
                const std::string id = detail::id_text(name);
                const int row_height = detail::list_view_row_height(options);
                const int columns = std::max(options.columns, 1);
                m_open = nk_list_view_begin(ctx.native(), &m_view, id.c_str(), detail::to_nk(options.flags), row_height,
                                            detail::list_view_rows(ctx, row_height, count)) != 0;
                if (m_open) {
                    const auto begin = static_cast <std::size_t>(std::max(m_view.begin, 0));
                    m_first = std::min(begin, count);
                    m_last = std::clamp(begin + static_cast <std::size_t>(std::max(m_view.count, 0)), m_first, count);
                    nk_layout_row_dynamic(ctx.native(), static_cast <float>(row_height), columns);
                }
            }

            /// Ends the view (and its group) if it opened.
            ~list_view() {
                if (m_open) {
                    nk_list_view_end(&m_view); // also ends the group: only when it opened
                }
            }

            list_view(const list_view&) = delete; ///< Not copyable: a scope.
            list_view& operator =(const list_view&) = delete; ///< Not copyable: a scope.

            /// Rejects testing a temporary: in `if (nkx::list_view(...))` the view would end before the body runs.
            /// Loop over it, or name it: `nkx::list_view view(...)`.
            explicit operator bool() && noexcept = delete;

            /// True if the view opened (it is visible and not collapsed).
            explicit operator bool() const & noexcept { return m_open; }

            /// Returns the index of the first visible row (0 when the view didn't open).
            [[nodiscard]] std::size_t first() const noexcept { return m_first; }
            /// Returns the number of visible rows to build (0 when the view didn't open).
            [[nodiscard]] std::size_t count() const noexcept { return m_last - m_first; }
            /// Returns the total number of rows, as given to the constructor.
            [[nodiscard]] std::size_t total() const noexcept { return m_total; }

            /// Returns an iterator to the first visible row index (a std::size_t).
            [[nodiscard]] auto begin() const { return std::views::iota(m_first, m_last).begin(); }
            /// Returns the iterator past the last visible row index.
            [[nodiscard]] auto end() const { return std::views::iota(m_first, m_last).end(); }

        private:
            struct nk_list_view m_view{};
            std::size_t m_total;
            std::size_t m_first = 0;
            std::size_t m_last = 0;
            bool m_open = false;
    };

    /**
     * @brief Scrolls the list view identified by `name` in the current window so that row `index` is the first one
     * shown; takes effect when the view is next built.
     *
     * @param ctx The context.
     * @param name The view's identity, as given to nkx::list_view.
     * @param index The row to show first (0-based).
     * @param row_height The view's row height (its list_view_options::row_height; positive, DEBUG_ENFORCE).
     * @pre A window is being built (see nkx::set_group_scroll).
     */
    inline void scroll_list_view_to(context_ref ctx, nkx::id name, std::size_t index, float row_height) {
        DEBUG_ENFORCE(row_height > 0 && "nkx::scroll_list_view_to: the view's row height is required");
        const auto stride = static_cast <std::size_t>(detail::list_view_stride(ctx.native(), {.row_height = row_height}));
        set_group_scroll(ctx, name, {0, static_cast <float>(index * stride)});
    }
}


/**
 * @brief One row of widgets, ended at the closing brace. The body always runs.
 *
 * Forms (`height` in pixels, float, 0 = one text line; `columns` = how many widgets, int):
 * - `nkx_row(ctx, columns)`                  equal columns, automatic height
 * - `nkx_row(ctx, height, columns)`          equal columns sharing the row's width
 * - `nkx_row(ctx, height, columns, width)`   equal columns of `width` pixels each
 * - `nkx_row(ctx, [height,] column...)`      one column per nkx::px(pixels), nkx::ratio(0..1), nkx::fill,
 *                                            nkx::fill(min_pixels)
 * - `nkx_row(ctx, [height,] span)`           a column list built at run time: std::span<const nkx::column_width>
 *
 * Place exactly as many widgets as there are columns: a row never wraps (use nkx_grid for that).
 * @code
 * nkx_row(ctx, 28, 1) { nkx::label(ctx, "Title"); }                     // 28 px tall, one column
 * nkx_row(ctx, 30, 2) { if (nkx::button(ctx, "OK")) ...; if (nkx::button(ctx, "Cancel")) ...; }
 * nkx_row(ctx, 25, nkx::px(80), nkx::fill, nkx::px(50)) { label; slider; value; }
 * @endcode
 * @see nkx::row, nkx_width (one widget's width in a row with a column count)
 */
#define nkx_row(...) \
    NKX_SCOPE_ALWAYS(::nkx::row, nkx_row_, __VA_ARGS__)

/**
 * @brief Gives the widgets inside a width, in a row made with a column count. The body always runs.
 *
 * Form: `nkx_width(ctx, value)`, `value` = nkx::px(pixels), nkx::ratio(0..1 of the row) or nkx::fill.
 * Works with a block or a single statement.
 * @code
 * nkx_row(ctx, 30, 3) {
 *     nkx_width(ctx, nkx::ratio(0.2f)) (void)nkx::button(ctx, "A");
 *     nkx_width(ctx, nkx::ratio(0.8f)) { (void)nkx::button(ctx, "B"); }
 * }
 * @endcode
 * @see nkx::width
 */
#define nkx_width(...) \
    NKX_SCOPE_ALWAYS(::nkx::width, nkx_width_, __VA_ARGS__)

/**
 * @brief Repeating rows: widgets fill the columns and wrap to a new line of the same height. The body always runs.
 *
 * Forms (`height` in pixels, float, 0 = one text line; `columns` = widgets per line, int):
 * - `nkx_grid(ctx, columns)`                 equal columns, automatic height
 * - `nkx_grid(ctx, height, columns)`         equal columns sharing the width
 * - `nkx_grid(ctx, height, columns, width)`  equal columns of `width` pixels each
 * - `nkx_grid(ctx, [height,] column...)`     one column per nkx::px / nkx::ratio / nkx::fill, as nkx_row
 * - `nkx_grid(ctx, [height,] span)`          a column list built at run time: std::span<const nkx::column_width>
 *
 * @code
 * nkx_grid(ctx, 30, 2) { eight checkboxes }                              // four lines of two
 * nkx_grid(ctx, 25, nkx::px(120), nkx::fill) { label; value; label; value; }
 * @endcode
 * @see nkx::grid
 */
#define nkx_grid(...) \
    NKX_SCOPE_ALWAYS(::nkx::grid, nkx_grid_, __VA_ARGS__)

/**
 * @brief Rows with automatic height inside are at least `height` pixels tall. The body always runs.
 *
 * Form: `nkx_min_row_height(ctx, height)`, `height` in pixels (float). Rows with an explicit height ignore it.
 * @code
 * nkx_min_row_height(ctx, 40) { nkx_row(ctx, 2) { (void)nkx::button(ctx, "Tall"); (void)nkx::button(ctx, "Too"); } }
 * @endcode
 * @see nkx::min_row_height
 */
#define nkx_min_row_height(...) \
    NKX_SCOPE_ALWAYS(::nkx::min_row_height, nkx_min_row_height_, __VA_ARGS__)

/**
 * @brief A layout space: an area `height` pixels tall where nkx_at places widgets anywhere. The body always runs.
 *
 * Form: `nkx_space(ctx, height)`, `height` in pixels (float); the space is as wide as the window or group.
 * Coordinates inside are relative to the space's top-left corner.
 * @code
 * nkx_space(ctx, 200) {
 *     nkx_at(ctx, {10, 10, 100, 30}) (void)nkx::button(ctx, "Here");
 *     nkx_at(ctx, {60, 80, 120, 30}) (void)nkx::button(ctx, "There");
 * }
 * @endcode
 * @see nkx::space (as an object, it also converts coordinates: to_local, bounds)
 */
#define nkx_space(...) \
    NKX_SCOPE_ALWAYS(::nkx::space, nkx_space_, __VA_ARGS__)

/**
 * @brief Places one widget (or one group) at `rect` inside an nkx_space. The body always runs.
 *
 * Form: `nkx_at(ctx, rect)`, `rect` = nk_rect or {x, y, w, h} in the space's coordinates.
 * Works with a block or a single statement; put exactly one widget in it.
 * @code
 * nkx_at(ctx, {0, 0, 150, 30}) (void)nkx::button(ctx, "button");
 * nkx_at(ctx, node.bounds) { nkx_group(ctx, "node") { ... } }
 * @endcode
 * @see nkx::at
 */
#define nkx_at(...) \
    NKX_SCOPE_ALWAYS(::nkx::at, nkx_at_, __VA_ARGS__)

/**
 * @brief A group: a panel with its own rows, scrollbar and clipping, taking one cell of the current row. The body
 * runs only if the group is visible; an `else` after the block doesn't compile.
 *
 * Forms (`flags` = nkx::group_flags::border | title | no_scrollbar | ..., optional):
 * - `nkx_group(ctx, name, [flags])`            `name` keys its scroll position: unique in the window, stable
 * - `nkx_group(ctx, name, title, [flags])`     the same, showing `title` (which may change every frame)
 * - `nkx_group(ctx, scroll, [flags])`          you own the scroll position: `nk_scroll&` that outlives the frame
 * - `nkx_group(ctx, scroll, title, [flags])`   the same, with a title
 *
 * The group is as tall as its row, so give the row an explicit height.
 * @code
 * nkx_row(ctx, 200, 2) {
 *     nkx_group(ctx, "sidebar", nkx::group_flags::border) { ... }
 *     nkx_group(ctx, app.log_scroll, "Log", nkx::group_flags::border | nkx::group_flags::title) { ... }
 * }
 * @endcode
 * @see nkx::group
 */
#define nkx_group(...) \
    NKX_SCOPE_IF_OPEN(::nkx::group, nkx_group_, __VA_ARGS__)
