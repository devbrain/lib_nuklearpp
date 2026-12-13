//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file value.hh
 * @brief Number widgets: nkx::slider, nkx::knob, nkx::property and nkx::progress.
 *
 * Each widget edits (or, for a progress bar, shows) a variable of any arithmetic type but bool, in the next cell of
 * the current row. The range and step take their type from the variable, so `nkx::slider(ctx, volume, 0, 100, 1)`
 * works whatever number type `volume` is. Nuklear itself works on int and float (properties on double too): other
 * integer types must stay within int's range, and other floating point types move with float precision. The
 * variable is written only in a frame where the user changes it, so a value Nuklear can't represent exactly isn't
 * rounded on frames where nothing happened.
 *
 * Each returns an nkx::widget_result, whose `changed` reports the user's change in this frame.
 *
 * @code
 * nkx_row(ctx, 25, 2) {
 *     nkx::slider(ctx, app.volume, 0.0f, 1.0f, 0.01f);
 *     nkx::property(ctx, "#Width", app.width, 1, 4096, 1);
 * }
 * nkx_row(ctx, 20, 1) { nkx::progress(ctx, app.done, app.total); }
 * @endcode
 */

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/callback_failure.hh>
#include <nuklearpp/detail/property_state.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    namespace detail {
        /// Value types of sliders, knobs, properties and progress bars: any arithmetic type but bool.
        template<typename T>
        concept number_value = (std::integral <T> && !std::same_as <T, bool>) || std::floating_point <T>;

        /**
         * The type Nuklear's call works on for a `T` value: int for integers, float for floating point; with
         * `with_double`, double for floating point types other than float (properties have a double version).
         */
        template<typename T, bool with_double>
        using native_number_t = std::conditional_t <std::integral <T>, int,
                                std::conditional_t <with_double && !std::same_as <T, float>, double, float>>;

        /// `v` converted to Nuklear's type `N` (no conversion when it already is one).
        template<typename N, typename T>
        [[nodiscard]] constexpr N to_native_number(T v) noexcept {
            if constexpr (std::same_as <N, T>) {
                return v;
            } else {
                return static_cast <N>(v);
            }
        }

        /// The checks shared by the value widgets: inside a window or group, `min <= max`, a positive `step`, and,
        /// for integer types other than int, a range that fits in an int. A debug build traps on a broken one; the
        /// result says whether the widget can be built (`extra`: the widget's own conditions).
        template<typename T>
        [[nodiscard]] bool check_range(context_ref ctx, T min, T max, T step, bool extra = true) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk value widgets must be used inside a window or group");
            DEBUG_ENFORCE(min <= max && "nk value widgets: min must not exceed max");
            DEBUG_ENFORCE(step > T{} && "nk value widgets: step must be positive");
            bool fits = true;
            if constexpr (std::integral <T> && !std::same_as <T, int>) {
                fits = std::in_range <int>(min) && std::in_range <int>(max) && std::in_range <int>(step);
                DEBUG_ENFORCE(fits && "nk value widgets: Nuklear works on int: the range must fit in an int");
            }
            return current_panel(ctx) != nullptr && min <= max && step > T{} && fits && extra;
        }

        /// A value widget that can't be built: inside a window its cell is left empty, so the layout doesn't shift
        [[nodiscard]] inline widget_result skip_value_widget(context_ref ctx) {
            if (current_panel(ctx) != nullptr) {
                nk_spacer(ctx.native());
            }
            return {};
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
     *
     * @tparam T The value's type: any arithmetic type but bool.
     * @param ctx The context.
     * @param[in,out] value The value; written only in a frame where the user moves the slider.
     * @param min The left end of the range.
     * @param max The right end of the range.
     * @param step The amount one notch of the slider moves the value; positive.
     * @return The slider's result: `changed` is true in a frame where the user changed the value.
     * @pre Called inside a window or group, `min <= max`, `step > 0`, and for integer types other than int, all
     *      three within int's range. A debug build traps otherwise; a release build does nothing (inside a window
     *      the cell is left empty), leaves `value` as it is and returns an empty result.
     */
    template<detail::number_value T>
    widget_result slider(context_ref ctx, T& value, std::type_identity_t <T> min, std::type_identity_t <T> max,
                         std::type_identity_t <T> step) {
        if (!detail::check_range(ctx, min, max, step)) {
            return detail::skip_value_widget(ctx);
        }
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

    /// A direction on the dial of a knob: where its minimum (and maximum) points.
    enum class heading {
        up    = NK_UP,    ///< Towards the top of the screen.
        right = NK_RIGHT, ///< Towards the right.
        down  = NK_DOWN,  ///< Towards the bottom of the screen.
        left  = NK_LEFT   ///< Towards the left.
    };

    /**
     * @brief Options of nkx::knob.
     *
     * @code
     * nkx::knob(ctx, {.zero = nkx::heading::down, .dead_zone = 60.0f}, angle, 0.0f, 360.0f, 1.0f);
     * @endcode
     */
    struct knob_options {
        heading zero = heading::up; ///< Where the dial's minimum and maximum meet; up by default.
        /// Degrees of the dial, centered on `zero`, that the knob doesn't cover; 0..360 (excluding 360), 0 by default.
        float dead_zone = 0.0f;
    };

    /**
     * @brief A round knob for `value` (any number type, as nkx::slider takes) between `min` and `max`, moving in
     * `step`s.
     *
     * Press the left button on the knob and move the mouse around its center: the value follows the mouse's angle,
     * rounded to the nearest step, with `min` and `max` on either side of `options.zero`.
     *
     * @tparam T The value's type: any arithmetic type but bool.
     * @param ctx The context.
     * @param options The dial's orientation and dead zone.
     * @param[in,out] value The value; written only in a frame where the user turns the knob.
     * @param min The value at the start of the dial.
     * @param max The value at the end of the dial.
     * @param step The amount the value moves in; positive.
     * @return The knob's result: `changed` is true in a frame where the user changed the value.
     * @pre As nkx::slider's, and `options.dead_zone` in [0, 360). A debug build traps otherwise; a release build
     *      does nothing (inside a window the cell is left empty) and returns an empty result.
     */
    template<detail::number_value T>
    widget_result knob(context_ref ctx, const knob_options& options, T& value, std::type_identity_t <T> min,
                       std::type_identity_t <T> max, std::type_identity_t <T> step) {
        const bool zone = options.dead_zone >= 0.0f && options.dead_zone < 360.0f;
        DEBUG_ENFORCE(zone && "nkx::knob: the dead zone must be in [0, 360) degrees");
        if (!detail::check_range(ctx, min, max, step, zone)) {
            return detail::skip_value_widget(ctx);
        }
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

    /**
     * @brief nkx::knob with the default options: the minimum up, no dead zone.
     * @param ctx The context.
     * @param[in,out] value The value; written only in a frame where the user turns the knob.
     * @param min The value at the start of the dial.
     * @param max The value at the end of the dial.
     * @param step The amount the value moves in; positive.
     * @return The knob's result: `changed` is true in a frame where the user changed the value.
     */
    template<detail::number_value T>
    widget_result knob(context_ref ctx, T& value, std::type_identity_t <T> min, std::type_identity_t <T> max,
                       std::type_identity_t <T> step) {
        return knob(ctx, knob_options{}, value, min, max, step);
    }

    // =========================================================================
    // nkx::property
    // =========================================================================

    /// Options of nkx::property.
    struct property_options {
        float drag_speed = 0.0f; ///< Value change per pixel dragged; 0 (the default) means one step per pixel.
    };

    /**
     * @brief A labeled number field for `value` (any number type: int, float and double natively, other integers
     * within int's range): drag it, click its arrows, or click to type.
     *
     * `name` is the label and also the field's identity while it is being edited, so it must be unique in the
     * window and must not change between frames (use a label next to it for changing text). Nuklear's convention:
     * a leading '#' is not shown and makes the field's identity its position among the window's '#' properties
     * instead, so "#Width" shows "Width" and may repeat; "##Width" shows no label at all.
     *
     * Typed into or dragged, it has the window's keys: its text fields have none (Nuklear's call would wake the field
     * that last had them, or the window's first, to take the keys typed into the property). A text field that takes
     * them (a click on it, placed before the property or after, or edit_options::focus) ends it, its typed text
     * committed.
     *
     * @tparam T The value's type: any arithmetic type but bool.
     * @tparam Name Any text type (a string literal, std::string, std::string_view, ...).
     * @param ctx The context.
     * @param options The drag speed.
     * @param name The label and identity, as above; not empty.
     * @param[in,out] value The value; written only in a frame where the user changes it.
     * @param min The smallest value.
     * @param max The largest value.
     * @param step The amount an arrow click moves the value; positive. Also the default drag speed.
     * @return The field's result: `changed` is true in a frame where the user changed the value.
     * @pre As nkx::slider's, a non-negative `options.drag_speed` and a non-empty `name`. A debug build traps
     *      otherwise; a release build does nothing (inside a window the cell is left empty) and returns an empty
     *      result.
     * @throws What the context's clipboard callback threw while the field was typed in (nkx::sdlpp's: an allocation
     *      failing), once Nuklear's call has returned: the frame changes nothing (`value`, and the field's text and
     *      caret, are as the frame found them; a cut whose copy failed keeps its text).
     */
    template<detail::number_value T, detail::text_like Name>
    widget_result property(context_ref ctx, const property_options& options, const Name& name, T& value,
                           std::type_identity_t <T> min, std::type_identity_t <T> max, std::type_identity_t <T> step) {
        DEBUG_ENFORCE(options.drag_speed >= 0.0f && "nkx::property: drag_speed must not be negative");
        const auto text = detail::to_null_terminated(name);
        DEBUG_ENFORCE(*text.c_str() != '\0' && "nkx::property: the name must not be empty (it identifies the field)");
        if (!detail::check_range(ctx, min, max, step, options.drag_speed >= 0.0f && *text.c_str() != '\0')) {
            return detail::skip_value_widget(ctx);
        }
        float per_pixel = options.drag_speed;
        if (per_pixel <= 0.0f) {
            per_pixel = static_cast <float>(step);
        }
        using N = detail::native_number_t <T, true>;
        // As the frame found them, for a clipboard callback's failure: the window's properties' state (where the
        // edited text is), whether its text field takes the keys (a property being typed in sets it), the value;
        // and the field it names
        nk_window* win = ctx.native()->current;
        const nk_property_state found = win->property;
        const nk_bool found_edit = win->edit.active;
        const nk_hash found_field = win->edit.name;
        const T found_value = value;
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
        if (detail::callback_failed()) {
            // A copy or a paste of its text failed inside Nuklear: the frame changes nothing (a cut whose copy failed
            // keeps its text), but the count naming the window's '#' properties goes on
            const unsigned int seq = win->property.seq;
            win->property = found;
            win->property.seq = seq;
            win->edit.active = found_edit;
            value = found_value;
            detail::rethrow_callback_failure();
        }
        if (win->property.active && (found.active == 0 || found.name != win->property.name)) {
            // Starting to take keys or a drag, the property marks the window's text field state active, naming no
            // field (nk_property): the field that state named last, or the window's first, would take the keys
            // typed into the property. It names none
            win->edit.name = detail::no_edit_field;
        } else if (found.active != 0 && win->property.active == 0 && found_edit &&
                   found_field != detail::no_edit_field) {
            // Ending, it marks that state inactive, whosever it is: a field placed before it took the keys in this
            // frame (the click on the field ended the property). The field keeps them
            win->edit.active = found_edit;
        }
        return detail::make_result(changed, state);
    }

    /**
     * @brief nkx::property with the default options: dragging moves one step per pixel.
     * @param ctx The context.
     * @param name The label and identity (see the full overload).
     * @param[in,out] value The value; written only in a frame where the user changes it.
     * @param min The smallest value.
     * @param max The largest value.
     * @param step The amount an arrow click, or one pixel dragged, moves the value; positive.
     * @return The field's result: `changed` is true in a frame where the user changed the value.
     */
    template<detail::number_value T, detail::text_like Name>
    widget_result property(context_ref ctx, const Name& name, T& value, std::type_identity_t <T> min,
                           std::type_identity_t <T> max, std::type_identity_t <T> step) {
        return property(ctx, property_options{}, name, value, min, max, step);
    }

    // =========================================================================
    // nkx::progress
    // =========================================================================

    /// Options of nkx::progress.
    struct progress_options {
        /// The user can drag the bar to change the value; this needs a non-const variable, not a temporary.
        bool editable = false;
    };

    /**
     * @brief A progress bar for `value` out of `max` (any number type, as sliders take: an integer exactly, a floating
     * point value in ten thousand steps).
     *
     * @code
     * nkx::progress(ctx, done, total);                          // display
     * nkx::progress(ctx, {.editable = true}, app.level, 100);   // the user can drag it
     * @endcode
     *
     * A bar whose `max` is 0 (or, for floating point, not finite) is drawn empty and can't be changed. A floating
     * point value is clamped to 0..`max` for drawing; NaN draws as 0.
     *
     * @tparam V The value's type, possibly a const or rvalue reference for a display: any arithmetic type but bool.
     * @param ctx The context.
     * @param options Whether the user can drag the bar.
     * @param value The value: a variable (written in a frame where the user drags the bar) or, for a display, any
     *        expression.
     * @param max The value of a full bar.
     * @return The bar's result: `changed` is true in a frame where the bar's value changed.
     * @pre Called inside a window or group; `value` and `max` not negative; `options.editable` only with a
     *      non-const variable. A debug build traps otherwise; a release build does nothing (inside a window the
     *      cell is left empty) and returns an empty result.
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

        // (a release build's misuse does nothing: inside a window its cell is left empty so the layout doesn't shift)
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
                // (clamped here: Nuklear would clamp a value past `max` and report it changed every frame)
                current = static_cast <nk_size>(std::clamp(static_cast <T>(value), T{}, max));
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

    /**
     * @brief nkx::progress with the default options: a display the user can't change.
     * @param ctx The context.
     * @param value The value: any expression.
     * @param max The value of a full bar.
     * @return The bar's result (hover and bounds).
     */
    template<typename V>
        requires detail::number_value <std::remove_cvref_t <V>>
    widget_result progress(context_ref ctx, V&& value, std::type_identity_t <std::remove_cvref_t <V>> max) {
        return progress(ctx, progress_options{}, std::forward <V>(value), max);
    }
}
