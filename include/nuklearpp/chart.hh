//
// Created by igor on 04/10/2026.
//

#pragma once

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
    /// How a series is drawn
    enum class chart_kind {
        lines   = NK_CHART_LINES,
        columns = NK_CHART_COLUMN
    };

    /// Options of one series: `nkx::lines(values, {.min = -1, .max = 1, .color = nk_rgb(0, 0, 255)})`
    struct series_options {
        std::optional <float> min{};     ///< bottom of the scale; default: the smallest value (0 or less for columns)
        std::optional <float> max{};     ///< top of the scale; default: the largest value (0 or more for columns)
        nkx::optional<nkx::color> color{};     ///< default: the style's chart color
        nkx::optional<nkx::color> highlight{}; ///< the hovered point; default: the style's selected color
    };

    namespace detail {
        /// Values of a series from a random-access range of numbers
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

        /// Values of a series from a range it keeps: one passed as a temporary (a container moved in, a span)
        template<typename Range>
        struct owned_values {
            Range range;

            [[nodiscard]] std::size_t size() const { return static_cast <std::size_t>(std::ranges::size(range)); }

            [[nodiscard]] float at(std::size_t i) const {
                const auto first = std::ranges::begin(range);
                return static_cast <float>(first[static_cast <std::ranges::range_difference_t <const Range>>(i)]);
            }
        };

        /// Values of a series from a function of the index
        template<typename Function>
        struct function_values {
            std::size_t count;
            Function function;

            [[nodiscard]] std::size_t size() const { return count; }

            [[nodiscard]] float at(std::size_t i) const { return static_cast <float>(function(i)); }
        };

        template<typename Range>
        concept number_range = std::ranges::random_access_range <const Range> &&
                               std::ranges::sized_range <const Range> &&
                               std::is_arithmetic_v <std::ranges::range_value_t <const Range>>;

        template<typename Function>
        concept value_function = std::invocable <const Function&, std::size_t> &&
                                 std::is_arithmetic_v <std::invoke_result_t <const Function&, std::size_t>>;
    }

    /// One series of a chart; made by nkx::lines and nkx::columns
    template<typename Values>
    struct chart_series {
        chart_kind kind;
        Values values;
        series_options options;
    };

    /// A line series from any random-access range of numbers (it points to the range: keep it while the series is used)
    template<detail::number_range Range>
    [[nodiscard]] chart_series <detail::range_values <Range>> lines(const Range& values, series_options options = {}) {
        return {chart_kind::lines, {&values}, options};
    }

    /// A line series from a temporary range: it keeps it (a container is moved in), so the series may outlive the
    /// expression (§31.13)
    template<detail::number_range Range>
        requires (!std::is_lvalue_reference_v <Range>)
    [[nodiscard]] chart_series <detail::owned_values <std::remove_cvref_t <Range>>> lines(Range&& values,
                                                                                         series_options options = {}) {
        return {chart_kind::lines, {std::forward <Range>(values)}, options};
    }

    /// A line series of `count` points from `value(i)`
    template<detail::value_function Function>
    [[nodiscard]] chart_series <detail::function_values <Function>> lines(std::size_t count, Function value,
                                                                         series_options options = {}) {
        return {chart_kind::lines, {count, std::move(value)}, options};
    }

    /// A column series from any random-access range of numbers (it points to the range, as lines does)
    template<detail::number_range Range>
    [[nodiscard]] chart_series <detail::range_values <Range>> columns(const Range& values, series_options options = {}) {
        return {chart_kind::columns, {&values}, options};
    }

    /// A column series from a temporary range: it keeps it (a container is moved in), so the series may outlive the
    /// expression (§31.13)
    template<detail::number_range Range>
        requires (!std::is_lvalue_reference_v <Range>)
    [[nodiscard]] chart_series <detail::owned_values <std::remove_cvref_t <Range>>> columns(Range&& values,
                                                                                         series_options options = {}) {
        return {chart_kind::columns, {std::forward <Range>(values)}, options};
    }

    /// A column series of `count` points from `value(i)`
    template<detail::value_function Function>
    [[nodiscard]] chart_series <detail::function_values <Function>> columns(std::size_t count, Function value,
                                                                           series_options options = {}) {
        return {chart_kind::columns, {count, std::move(value)}, options};
    }

    /// A point of a chart: which series, which index, and its value
    struct chart_point {
        std::size_t series;
        std::size_t index;
        float value;
    };

    /// What happened to a chart this frame. Tests as "a point was clicked".
    struct chart_result {
        bool hovered{false};                         ///< the mouse is over the chart's visible part (§25.6)
        std::optional <chart_point> hovered_point{}; ///< the point under the mouse
        std::optional <chart_point> clicked_point{}; ///< the point clicked this frame (following the button trigger)
        nkx::rect bounds{};               ///< the chart's cell

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked_point.has_value();
        }
    };

    /// Options of nkx::chart
    struct chart_options {
        std::optional <bool> markers{}; ///< draw markers on line points; default: the style's (style.chart.show_markers)
    };

    namespace detail {
        template<typename T>
        inline constexpr bool is_chart_series_v = false;

        template<typename Values>
        inline constexpr bool is_chart_series_v <chart_series <Values>> = true;

        /// The scale of a series: the given min/max, or the data's; a flat range is widened to avoid dividing by 0.
        /// Nuklear draws columns from a zero baseline (their height is value / range), so a column scale includes 0.
        template<typename Values>
        [[nodiscard]] std::pair <float, float> series_range(const chart_series <Values>& s) {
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
            const float min = s.options.min.value_or(low);
            float max = s.options.max.value_or(high);
            DEBUG_ENFORCE(min <= max && "nkx::chart: a series' min must not exceed its max");
            DEBUG_ENFORCE((!columns || min <= 0.0f) &&
                          "nkx::chart: columns grow from 0, so their min must be 0 or less (Nuklear draws them wrong otherwise)");
            if (!(max - min > 0.0f)) {
                max = min + 1.0f;
            }
            return {min, max};
        }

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
     * const auto r = nkx::chart(ctx, nkx::columns(values),
     *                               nkx::lines(32, [](std::size_t i) { return std::cos(0.2 * i); }, {.min = -1, .max = 1}));
     * if (r.hovered_point) nkx::tooltip(ctx, "Value: ", nkx::fixed(r.hovered_point->value, 2));
     * if (r) app.selected = r.clicked_point->index;
     * @endcode
     *
     * - Each series has its own number of points (the x step) and scale (min/max, from the data unless given).
     *   Values outside the scale are clamped, so nothing is drawn outside the cell. Columns grow from 0: their
     *   scale always includes it.
     * - A line point is hovered within a few pixels of it, a column over its whole bar. Clicks follow the button
     *   trigger (release by default) for both.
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
        if (!in_panel || !sized) {
            if (in_panel) {
                nk_spacer(ctx.native()); // (its cell left empty)
            }
            return {}; // (a release build: nothing done, §31.15)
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

    /// nkx::chart with the default options
    template<typename... Series>
        requires (sizeof...(Series) > 0) && (detail::is_chart_series_v <Series> && ...)
    chart_result chart(context_ref ctx, const Series&... series) {
        return chart(ctx, chart_options{}, series...);
    }
}
