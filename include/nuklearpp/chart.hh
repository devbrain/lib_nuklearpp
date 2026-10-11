//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file chart.hh
 * @brief nkx::chart: line and column charts of one to four series, with the hovered and clicked point.
 *
 * A series is made by nkx::lines or nkx::columns from a random-access range of numbers, or from a count and a
 * function of the index. nkx::chart draws up to four series over one another in the next cell, each with its own
 * scale and number of points, and reports which point is under the mouse and which was clicked.
 *
 * @code
 * std::vector<float> samples = ...;
 * nkx_row(ctx, 120, 1) {
 *     const auto r = nkx::chart(ctx, nkx::lines(samples, {.min = 0, .max = 1}));
 *     if (r.hovered_point) nkx::tooltip(ctx, "Sample ", r.hovered_point->index);
 * }
 * @endcode
 */

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// How a series is drawn.
    enum class chart_kind {
        lines   = NK_CHART_LINES,  ///< Points joined by lines (with markers if the chart shows them).
        columns = NK_CHART_COLUMN  ///< A column (bar) per point, growing from 0.
    };

    /// Options of one series: `nkx::lines(values, {.min = -1, .max = 1, .color = nk_rgb(0, 0, 255)})`.
    struct series_options {
        /// The bottom of the scale; by default the smallest value (for columns, 0 if no value is below it).
        std::optional <float> min{};
        /// The top of the scale; by default the largest value (for columns, 0 if no value is above it).
        std::optional <float> max{};
        nkx::optional<nkx::color> color{};     ///< The series' color; by default the style's chart color.
        nkx::optional<nkx::color> highlight{}; ///< The hovered point's color; by default the style's selected color.
    };

    namespace detail {
        /// Values of a series from a random-access range of numbers it points to.
        template<typename Range>
        struct range_values {
            const Range* range;

            [[nodiscard]] std::size_t size() const {
                return static_cast <std::size_t>(std::ranges::size(*range));
            }

            [[nodiscard]] float at(std::size_t i) const {
                const auto first = std::ranges::begin(*range);
                return static_cast <float>(first[static_cast <std::ranges::range_difference_t <const Range>>(i)]);
            }
        };

        /// Values of a series from a range it keeps: one passed as a temporary (a container moved in, a span).
        template<typename Range>
        struct owned_values {
            Range range;

            [[nodiscard]] std::size_t size() const { return static_cast <std::size_t>(std::ranges::size(range)); }

            [[nodiscard]] float at(std::size_t i) const {
                const auto first = std::ranges::begin(range);
                return static_cast <float>(first[static_cast <std::ranges::range_difference_t <const Range>>(i)]);
            }
        };

        /// Values of a series from a function of the index.
        template<typename Function>
        struct function_values {
            std::size_t count;
            Function function;

            [[nodiscard]] std::size_t size() const { return count; }

            [[nodiscard]] float at(std::size_t i) const { return static_cast <float>(function(i)); }
        };

        /// A random-access, sized range of arithmetic values.
        template<typename Range>
        concept number_range = std::ranges::random_access_range <const Range> &&
                               std::ranges::sized_range <const Range> &&
                               std::is_arithmetic_v <std::ranges::range_value_t <const Range>>;

        /// A function of a std::size_t index returning an arithmetic value.
        template<typename Function>
        concept value_function = std::invocable <const Function&, std::size_t> &&
                                 std::is_arithmetic_v <std::invoke_result_t <const Function&, std::size_t>>;
    }

    /**
     * @brief One series of a chart; made by nkx::lines and nkx::columns.
     * @tparam Values Where the values come from (a range pointed to, a range kept, or a function).
     */
    template<typename Values>
    struct chart_series {
        chart_kind kind;        ///< Lines or columns.
        Values values;          ///< The values.
        series_options options; ///< The scale and colors.
    };

    /**
     * @brief A line series from any random-access range of numbers.
     * @param values The values; the series points to the range, so keep it alive while the series is used.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::number_range Range>
    [[nodiscard]] chart_series <detail::range_values <Range>> lines(const Range& values, series_options options = {}) {
        return {chart_kind::lines, {&values}, options};
    }

    /**
     * @brief A line series from a temporary range, which the series keeps (a container is moved in), so the series
     * may outlive the expression: `nkx::lines(std::array{1, 4, 2})`.
     * @param values The values, moved into the series.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::number_range Range>
        requires (!std::is_lvalue_reference_v <Range>)
    [[nodiscard]] chart_series <detail::owned_values <std::remove_cvref_t <Range>>> lines(Range&& values,
                                                                                         series_options options = {}) {
        return {chart_kind::lines, {std::forward <Range>(values)}, options};
    }

    /**
     * @brief A line series of `count` points, the value of point `i` being `value(i)`.
     * @param count The number of points.
     * @param value A function of the index (std::size_t) returning a number; kept in the series and called while
     *        the chart is drawn.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::value_function Function>
    [[nodiscard]] chart_series <detail::function_values <Function>> lines(std::size_t count, Function value,
                                                                         series_options options = {}) {
        return {chart_kind::lines, {count, std::move(value)}, options};
    }

    /**
     * @brief A column series from any random-access range of numbers.
     * @param values The values; the series points to the range, so keep it alive while the series is used.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::number_range Range>
    [[nodiscard]] chart_series <detail::range_values <Range>> columns(const Range& values, series_options options = {}) {
        return {chart_kind::columns, {&values}, options};
    }

    /**
     * @brief A column series from a temporary range, which the series keeps (a container is moved in), so the series
     * may outlive the expression.
     * @param values The values, moved into the series.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::number_range Range>
        requires (!std::is_lvalue_reference_v <Range>)
    [[nodiscard]] chart_series <detail::owned_values <std::remove_cvref_t <Range>>> columns(Range&& values,
                                                                                         series_options options = {}) {
        return {chart_kind::columns, {std::forward <Range>(values)}, options};
    }

    /**
     * @brief A column series of `count` points, the value of point `i` being `value(i)`.
     * @param count The number of points.
     * @param value A function of the index (std::size_t) returning a number; kept in the series.
     * @param options The scale and colors.
     * @return The series, for nkx::chart.
     */
    template<detail::value_function Function>
    [[nodiscard]] chart_series <detail::function_values <Function>> columns(std::size_t count, Function value,
                                                                           series_options options = {}) {
        return {chart_kind::columns, {count, std::move(value)}, options};
    }

    /// A point of a chart: which series, which index, and its value.
    struct chart_point {
        std::size_t series; ///< The series' position among nkx::chart's arguments, from 0.
        std::size_t index;  ///< The point's index in its series.
        float value;        ///< The point's value (not clamped to the scale).
    };

    /// What happened to a chart this frame. Tests as "a point was clicked".
    struct chart_result {
        /// The mouse is over the chart's visible part (false when its widgets are disabled or its window read-only).
        bool hovered{false};
        /// The point under the mouse, if any; with several, the first series' first.
        std::optional <chart_point> hovered_point{};
        /// The point clicked this frame, if any: the click completed on release after a press inside the chart, or on
        /// the press, following the build's button trigger.
        std::optional <chart_point> clicked_point{};
        nkx::rect bounds{};               ///< The chart's cell, in screen coordinates.

        /// True when a point was clicked this frame (`clicked_point` has a value).
        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked_point.has_value();
        }
    };

    /// Options of nkx::chart.
    struct chart_options {
        /// Whether to draw markers on line points; by default the style's choice (style.chart.show_markers).
        std::optional <bool> markers{};
    };

    namespace detail {
        /// True for nkx::chart_series types.
        template<typename T>
        inline constexpr bool is_chart_series_v = false;

        /// True for nkx::chart_series types.
        template<typename Values>
        inline constexpr bool is_chart_series_v <chart_series <Values>> = true;

        /// The scale of a series as given: the given min/max, or the data's. Nuklear draws columns from a zero
        /// baseline (their height is value / range), so a column scale includes 0.
        template<typename Values>
        [[nodiscard]] std::pair <float, float> series_bounds(const chart_series <Values>& s) {
            const bool columns = s.kind == chart_kind::columns;
            float low = columns ? 0.0f : std::numeric_limits <float>::max();
            float high = columns ? 0.0f : std::numeric_limits <float>::lowest();
            if (!s.options.min || !s.options.max) {
                for (std::size_t i = 0; i < s.values.size(); ++i) {
                    const float v = s.values.at(i);
                    low = std::min(low, v);
                    high = std::max(high, v);
                }
            }
            return {s.options.min.value_or(low), s.options.max.value_or(high)};
        }

        /// A series' scale can be drawn: `min <= max`, and a column series' `min <= 0`. A debug build traps on a
        /// broken one.
        template<typename Values>
        [[nodiscard]] bool series_valid(const chart_series <Values>& s) {
            const auto [min, max] = series_bounds(s);
            const bool ordered = min <= max;
            const bool baseline = s.kind != chart_kind::columns || min <= 0.0f;
            DEBUG_ENFORCE(ordered && "nkx::chart: a series' min must not exceed its max");
            DEBUG_ENFORCE(baseline &&
                          "nkx::chart: columns grow from 0, so their min must be 0 or less (Nuklear draws them wrong otherwise)");
            return ordered && baseline;
        }

        /// The scale a series is drawn with: series_bounds, a flat range widened to avoid dividing by 0.
        template<typename Values>
        [[nodiscard]] std::pair <float, float> series_range(const chart_series <Values>& s) {
            auto [min, max] = series_bounds(s);
            if (!(max - min > 0.0f)) {
                max = min + 1.0f;
            }
            return {min, max};
        }

        /// Pushes a series' values (clamped to its scale) into Nuklear's chart slot `slot`, recording the first
        /// hovered and clicked point in `out`.
        template<typename Values>
        void push_series(nk_context* native, const chart_series <Values>& s, int slot, float min, float max,
                         chart_result& out, struct nk_rect bounds) {
            for (std::size_t i = 0; i < s.values.size(); ++i) {
                const float value = s.values.at(i);
                const nk_flags flags = nk_chart_push_slot(native, std::clamp(value, min, max), slot);
                if ((flags & NK_CHART_HOVERING) != 0) {
                    const chart_point point{static_cast <std::size_t>(slot), i, value};
                    if (!out.hovered_point) {
                        out.hovered_point = point;
                    }
                    if (!out.clicked_point && click_fired(native, bounds)) {
                        out.clicked_point = point;
                    }
                }
            }
        }
    }

    /**
     * @brief A chart of 1 to 4 series in the next cell; reports the point under the mouse and the point clicked.
     *
     * @code
     * const auto wave = [](std::size_t i) { return std::cos(0.2 * i); };
     * const auto r = nkx::chart(ctx, nkx::columns(values), nkx::lines(32, wave, {.min = -1, .max = 1}));
     * if (r.hovered_point) nkx::tooltip(ctx, "Value: ", nkx::fixed(r.hovered_point->value, 2));
     * if (r) app.selected = r.clicked_point->index;
     * @endcode
     *
     * - Each series has its own number of points (the x step) and scale (min/max, from the data unless given).
     *   Values outside the scale are clamped, so nothing is drawn outside the cell. Columns grow from 0: their
     *   scale always includes it.
     * - A line point is hovered within a few pixels of it, a column over its whole bar. Clicks follow the button
     *   trigger (release by default) for both.
     * - Nothing is drawn, and no point reported, while the cell is scrolled out of view.
     *
     * @tparam Series nkx::chart_series types, from nkx::lines and nkx::columns.
     * @param ctx The context.
     * @param options Whether line points show markers.
     * @param series One to four series (NK_CHART_MAX_SLOT), drawn in order; each has at least one point.
     * @return The hover state, the hovered and clicked points, and the cell.
     * @pre Called inside a window or group; every series has at least one point (and at most INT_MAX); each
     *      series' `min <= max`, and a column series' `min <= 0`. A debug build traps otherwise; a release build
     *      does nothing (inside a window the cell is left empty) and returns an empty result.
     */
    template<typename... Series>
        requires (sizeof...(Series) > 0) && (detail::is_chart_series_v <Series> && ...)
    chart_result chart(context_ref ctx, const chart_options& options, const Series&... series) {
        static_assert(sizeof...(Series) <= NK_CHART_MAX_SLOT, "nkx::chart: at most NK_CHART_MAX_SLOT (4) series");
        const bool in_panel = detail::current_panel(ctx) != nullptr;
        const bool sized = ((series.values.size() > 0 &&
                             series.values.size() <= static_cast <std::size_t>(std::numeric_limits <int>::max())) && ...);
        DEBUG_ENFORCE(in_panel && "nkx::chart must be used inside a window or group");
        DEBUG_ENFORCE(sized && "nkx::chart: every series needs at least one point");
        if (!in_panel || !sized || !(detail::series_valid(series) && ...)) {
            if (in_panel) {
                nk_spacer(ctx.native()); // (its cell left empty)
            }
            return {}; // (a release build: nothing done)
        }

        nk_context* native = ctx.native();
        chart_result outcome;
        outcome.bounds = next_widget_bounds(ctx);
        {
            const struct nk_input* in = &native->input;
            const struct nk_rect clip = detail::current_panel(ctx)->clip;
            outcome.hovered = !native->current->widgets_disabled &&
                              (native->current->layout->flags & NK_WINDOW_ROM) == 0 &&
                              nk_input_is_mouse_hovering_rect(in, outcome.bounds) &&
                              nk_input_is_mouse_hovering_rect(in, clip);
        }

        style_scope markers;
        if (options.markers) {
            markers.set(native->style.chart.show_markers, *options.markers);
        }

        const std::array ranges{detail::series_range(series)...};
        const struct nk_color default_color = native->style.chart.color;
        const struct nk_color default_highlight = native->style.chart.selected_color;

        int slot = 0;
        bool begun = false;
        const auto add = [&](const auto& s) {
            const auto [min, max] = ranges[static_cast <std::size_t>(slot)];
            const auto kind = static_cast <nk_chart_type>(s.kind);
            const auto count = static_cast <int>(s.values.size());
            const struct nk_color color = s.options.color.value_or(default_color);
            const struct nk_color highlight = s.options.highlight.value_or(default_highlight);
            if (slot == 0) {
                begun = nk_chart_begin_colored(native, kind, color, highlight, count, min, max) != 0;
            } else if (begun) {
                nk_chart_add_slot_colored(native, kind, color, highlight, count, min, max);
            }
            ++slot;
        };
        (add(series), ...);
        if (!begun) {
            return outcome; // clipped out of view
        }

        slot = 0;
        const auto push = [&](const auto& s) {
            const auto [min, max] = ranges[static_cast <std::size_t>(slot)];
            detail::push_series(native, s, slot, min, max, outcome, outcome.bounds);
            ++slot;
        };
        (push(series), ...);
        nk_chart_end(native);
        return outcome;
    }

    /**
     * @brief nkx::chart with the default options (markers as the style says).
     * @param ctx The context.
     * @param series One to four series, drawn in order.
     * @return The hover state, the hovered and clicked points, and the cell.
     */
    template<typename... Series>
        requires (sizeof...(Series) > 0) && (detail::is_chart_series_v <Series> && ...)
    chart_result chart(context_ref ctx, const Series&... series) {
        return chart(ctx, chart_options{}, series...);
    }
}
