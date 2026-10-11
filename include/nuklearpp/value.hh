//
// Created by igor on 04/10/2026.
//

#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    namespace detail {
        /// Value types of sliders, knobs and properties: any arithmetic type but bool
        template<typename T>
        concept number_value = (std::integral <T> && !std::same_as <T, bool>) || std::floating_point <T>;

        /**
         * The type Nuklear's call works on for a `T` value: int for integers, float for floating point; with
         * `with_double`, double for floating point types other than float (properties have a double version).
         */
        template<typename T, bool with_double>
        using native_number_t = std::conditional_t <std::integral <T>, int,
                                std::conditional_t <with_double && !std::same_as <T, float>, double, float>>;

        template<typename N, typename T>
        [[nodiscard]] constexpr N to_native_number(T v) noexcept {
            if constexpr (std::same_as <N, T>) {
                return v;
            } else {
                return static_cast <N>(v);
            }
        }

        template<typename T>
        void check_range([[maybe_unused]] context_ref ctx, [[maybe_unused]] T min, [[maybe_unused]] T max,
                         [[maybe_unused]] T step) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk value widgets must be used inside a window or group");
            DEBUG_ENFORCE(min <= max && "nk value widgets: min must not exceed max");
            DEBUG_ENFORCE(step > T{} && "nk value widgets: step must be positive");
            if constexpr (std::integral <T> && !std::same_as <T, int>) {
                DEBUG_ENFORCE(std::in_range <int>(min) && std::in_range <int>(max) && std::in_range <int>(step) &&
                              "nk value widgets: Nuklear works on int: the range must fit in an int");
            }
        }

        /**
         * Runs Nuklear's call on `value` converted to `N` (the call gets a pointer to it and the converted range),
         * and writes back only when Nuklear reports a change, so values Nuklear can't represent exactly (a double
         * in a float slider) don't drift on frames where nothing happened.
         */
        template<typename N, typename T, typename Call>
        [[nodiscard]] bool edit_number(T& value, T min, T max, T step, Call&& call) {
            if constexpr (std::same_as <N, T>) {
                return std::forward <Call>(call)(min, &value, max, step);
            } else {
                N native = to_native_number <N>(value);
                const bool changed = std::forward <Call>(call)(to_native_number <N>(min), &native,
                                                               to_native_number <N>(max), to_native_number <N>(step));
                if (changed) {
                    value = static_cast <T>(native);
                }
                return changed;
            }
        }
    }

    // =========================================================================
    // nkx::slider
    // =========================================================================

    /**
     * @brief A horizontal slider for `value` (any number type) between `min` and `max`, moving in `step`s.
     *
     * The range takes its type from `value`, so `nkx::slider(ctx, volume, 0, 100, 1)` works for a float volume.
     * Nuklear slides an int or a float: integers must stay within int's range, and other floating point types
     * (double) move with float precision; `value` is written only when it changes.
     */
    template<detail::number_value T>
    widget_result slider(context_ref ctx, T& value, std::type_identity_t <T> min, std::type_identity_t <T> max,
                         std::type_identity_t <T> step) {
        detail::check_range(ctx, min, max, step);
        using N = detail::native_number_t <T, false>;
        const auto [changed, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return detail::edit_number <N>(value, min, max, step, [c](N lo, N* v, N hi, N st) {
                if constexpr (std::same_as <N, float>) {
                    return nk_slider_float(c, lo, v, hi, st) != 0;
                } else {
                    return nk_slider_int(c, lo, v, hi, st) != 0;
                }
            });
        });
        return detail::make_result(changed, state);
    }

    // =========================================================================
    // nkx::knob
    // =========================================================================

    /// Where a knob's minimum points
    enum class heading {
        up    = NK_UP,
        right = NK_RIGHT,
        down  = NK_DOWN,
        left  = NK_LEFT
    };

    /// Options of nkx::knob: `nkx::knob(ctx, {.zero = nkx::heading::down, .dead_zone = 60.0f}, angle, 0.0f, 360.0f, 1.0f)`
    struct knob_options {
        heading zero = heading::up; ///< where the minimum points
        float dead_zone = 0.0f;     ///< degrees of the dial, around `zero`, that the knob doesn't cover
    };

    /// A round knob for `value` (any number type, as nkx::slider) between `min` and `max`, moving in `step`s; drag
    /// to turn it
    template<detail::number_value T>
    widget_result knob(context_ref ctx, const knob_options& options, T& value, std::type_identity_t <T> min,
                       std::type_identity_t <T> max, std::type_identity_t <T> step) {
        detail::check_range(ctx, min, max, step);
        DEBUG_ENFORCE(options.dead_zone >= 0.0f && options.dead_zone < 360.0f &&
                      "nkx::knob: the dead zone must be in [0, 360) degrees");
        const auto zero = static_cast <nk_heading>(options.zero);
        using N = detail::native_number_t <T, false>;
        const auto [changed, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return detail::edit_number <N>(value, min, max, step, [&](N lo, N* v, N hi, N st) {
                if constexpr (std::same_as <N, float>) {
                    return nk_knob_float(c, lo, v, hi, st, zero, options.dead_zone) != 0;
                } else {
                    return nk_knob_int(c, lo, v, hi, st, zero, options.dead_zone) != 0;
                }
            });
        });
        return detail::make_result(changed, state);
    }

    /// nkx::knob with the default options
    template<detail::number_value T>
    widget_result knob(context_ref ctx, T& value, std::type_identity_t <T> min, std::type_identity_t <T> max,
                       std::type_identity_t <T> step) {
        return knob(ctx, knob_options{}, value, min, max, step);
    }

    // =========================================================================
    // nkx::property
    // =========================================================================

    /// Options of nkx::property
    struct property_options {
        float drag_speed = 0.0f; ///< value change per pixel dragged; 0 = one step per pixel
    };

    /**
     * @brief A labeled number field for `value` (any number type: int, float and double natively, other integers
     * within int's range): drag it, click its arrows, or click to type.
     *
     * `name` is the label and also the field's identity while it is being edited, so it must be unique in the
     * window and must not change between frames (use a label next to it for changing text). Nuklear's convention:
     * a leading '#' is not shown and makes the field's identity its position among the window's '#' properties
     * instead, so "#Width" shows "Width" and may repeat; "##Width" shows no label at all.
     */
    template<detail::number_value T, detail::text_like Name>
    widget_result property(context_ref ctx, const property_options& options, const Name& name, T& value,
                           std::type_identity_t <T> min, std::type_identity_t <T> max, std::type_identity_t <T> step) {
        detail::check_range(ctx, min, max, step);
        DEBUG_ENFORCE(options.drag_speed >= 0.0f && "nkx::property: drag_speed must not be negative");
        const auto text = detail::to_null_terminated(name);
        DEBUG_ENFORCE(*text.c_str() != '\0' && "nkx::property: the name must not be empty (it identifies the field)");
        float per_pixel = options.drag_speed;
        if (per_pixel <= 0.0f) {
            per_pixel = static_cast <float>(step);
        }
        using N = detail::native_number_t <T, true>;
        const auto [changed, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return detail::edit_number <N>(value, min, max, step, [&](N lo, N* v, N hi, N st) {
                if constexpr (std::same_as <N, double>) {
                    return nk_property_double(c, text.c_str(), lo, v, hi, st, per_pixel) != 0;
                } else if constexpr (std::same_as <N, float>) {
                    return nk_property_float(c, text.c_str(), lo, v, hi, st, per_pixel) != 0;
                } else {
                    return nk_property_int(c, text.c_str(), lo, v, hi, st, per_pixel) != 0;
                }
            });
        });
        return detail::make_result(changed, state);
    }

    /// nkx::property with the default options
    template<detail::number_value T, detail::text_like Name>
    widget_result property(context_ref ctx, const Name& name, T& value, std::type_identity_t <T> min,
                           std::type_identity_t <T> max, std::type_identity_t <T> step) {
        return property(ctx, property_options{}, name, value, min, max, step);
    }

    // =========================================================================
    // nkx::progress
    // =========================================================================

    /// Options of nkx::progress
    struct progress_options {
        bool editable = false; ///< the user can drag the bar; needs a variable, not a temporary or const value
    };

    /**
     * @brief A progress bar for `value` out of `max` (any number type, as sliders take: an integer exactly, a floating
     * point value in ten thousand steps).
     *
     * @code
     * nkx::progress(ctx, done, total);                          // display
     * nkx::progress(ctx, {.editable = true}, app.level, 100);   // the user can drag it
     * @endcode
     */
    template<typename V>
        requires detail::number_value <std::remove_cvref_t <V>>
    widget_result progress(context_ref ctx, const progress_options& options, V&& value,
                           std::type_identity_t <std::remove_cvref_t <V>> max) {
        using T = std::remove_cvref_t <V>;
        constexpr bool writable = std::is_lvalue_reference_v <V> && !std::is_const_v <std::remove_reference_t <V>>;
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::progress must be used inside a window or group");
        DEBUG_ENFORCE((writable || !options.editable) && "nkx::progress: an editable bar needs a variable to change");
        DEBUG_ENFORCE(!(value < T{}) && !(max < T{}) && "nkx::progress: value and max must not be negative"); // (NaN: empty)

        // (a release build's misuse does nothing, its cell left empty: §31.15)
        if (detail::current_panel(ctx) == nullptr || (!writable && options.editable) || value < T{} || max < T{}) {
            if (detail::current_panel(ctx) != nullptr) {
                nk_spacer(ctx.native());
            }
            return {};
        }
        // (an empty range (max 0), or one that isn't finite, draws an empty bar that can't be changed, never handing
        // Nuklear a zero to divide by)
        bool empty = !(max > T{});
        if constexpr (std::is_floating_point_v <T>) {
            empty = empty || !std::isfinite(max);
        }
        // Nuklear counts in whole units: an integer is its own, a floating point value a fraction of `steps`
        constexpr nk_size steps = 10000;
        nk_size current = 0;
        nk_size limit = 1;
        if (!empty) {
            if constexpr (std::is_floating_point_v <T>) {
                const T v = static_cast <T>(value);
                const T clamped = std::isnan(v) ? T{} : std::clamp(v, T{}, max); // (NaN: nothing done)
                current = static_cast <nk_size>(std::lround(static_cast <double>(clamped / max) * steps));
                limit = steps;
            } else {
                current = static_cast <nk_size>(std::max(static_cast <T>(value), T{}));
                limit = static_cast <nk_size>(max);
            }
        }
        const bool editable = options.editable && !empty;
        const auto [changed, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return nk_progress(c, &current, limit, editable ? nk_true : nk_false) != 0;
        });
        if constexpr (writable) {
            if (changed) {
                if constexpr (std::is_floating_point_v <T>) {
                    value = static_cast <T>(static_cast <double>(max) * static_cast <double>(current) / steps);
                } else {
                    value = static_cast <T>(current);
                }
            }
        }
        return detail::make_result(changed, state);
    }

    /// nkx::progress with the default options: a display
    template<typename V>
        requires detail::number_value <std::remove_cvref_t <V>>
    widget_result progress(context_ref ctx, V&& value, std::type_identity_t <std::remove_cvref_t <V>> max) {
        return progress(ctx, progress_options{}, std::forward <V>(value), max);
    }
}
