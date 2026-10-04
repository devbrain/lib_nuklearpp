//
// Created by igor on 04/10/2026.
//

#pragma once

#include <concepts>
#include <string_view>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nk {
    /// Options of nk::checkbox and nk::radio: `nk::checkbox(ctx, {.box_right = true}, value, "Label")`
    struct toggle_options {
        flags <nk::align> align{}; ///< the text; default: left, vertically centered
        bool box_right = false;    ///< put the box after the text instead of before it
    };

    /// Options of nk::selectable
    struct selectable_options {
        flags <nk::align> align{}; ///< the text; default: left, vertically centered
    };

    namespace detail {
        [[nodiscard]] constexpr nk_flags box_side(const toggle_options& options) noexcept {
            return options.box_right ? NK_WIDGET_RIGHT : NK_WIDGET_LEFT;
        }

        inline void check_toggle_options(context_ref ctx, flags <nk::align> align) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk toggles must be used inside a window or group");
            DEBUG_ENFORCE(align_valid(align) && "nk toggles: at most one horizontal and one vertical alignment");
        }
    }

    // =========================================================================
    // nk::checkbox
    // =========================================================================

    /**
     * @brief A checkbox for `value`, with text joined as in nk::label: `nk::checkbox(ctx, can_save, "Allow saving")`.
     *
     * Clicking flips `value`; the result's `changed` says it did.
     */
    template<typename... Args>
    widget_result checkbox(context_ref ctx, const toggle_options& options, bool& value, const Args&... text) {
        detail::check_toggle_options(ctx, options.align);
        const std::string_view label = detail::to_text(text...);
        nk_bool active = value ? nk_true : nk_false;
        const auto [changed, state] = detail::observe_widget(ctx, style(ctx).checkbox.touch_padding,
            [&](nk_context* c) {
                return nk_checkbox_text_align(c, detail::text_data(label), detail::text_length(label), &active,
                                              detail::box_side(options), detail::resolve_align(options.align)) != 0;
            });
        value = active != 0;
        return detail::make_result(changed, state);
    }

    /// nk::checkbox with the default options
    template<typename... Args>
    widget_result checkbox(context_ref ctx, bool& value, const Args&... text) {
        return checkbox(ctx, toggle_options{}, value, text...);
    }

    /**
     * @brief A checkbox for one bit of a flags value: `nk::checkbox(ctx, wflags, window_flags::border, "Border")`.
     *
     * The box shows whether `value` has all the bits of `bit`; clicking sets or clears them.
     */
    template<flags_enum E, typename... Args>
    widget_result checkbox(context_ref ctx, const toggle_options& options, flags <E>& value, E bit,
                           const Args&... text) {
        bool on = value.has(bit);
        const widget_result toggled = checkbox(ctx, options, on, text...);
        if (toggled.changed) {
            value = on ? (value | bit) : (value & ~flags <E>(bit));
        }
        return toggled;
    }

    /// nk::checkbox for a flag, with the default options
    template<flags_enum E, typename... Args>
    widget_result checkbox(context_ref ctx, flags <E>& value, E bit, const Args&... text) {
        return checkbox(ctx, toggle_options{}, value, bit, text...);
    }

    // =========================================================================
    // nk::radio
    // =========================================================================

    /**
     * @brief One option of a choice: shown selected when `selected == value`, and selects `value` when clicked.
     *
     * @code
     * nk::radio(ctx, app.difficulty, difficulty::easy, "Easy");
     * nk::radio(ctx, app.difficulty, difficulty::hard, "Hard");
     * @endcode
     *
     * Clicking the selected option keeps it selected (Nuklear's own option would deselect it). `changed` is true
     * only when the selection moved to this option.
     */
    template<typename T, typename... Args>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result radio(context_ref ctx, const toggle_options& options, T& selected,
                        const std::type_identity_t <T>& value, const Args&... text) {
        detail::check_toggle_options(ctx, options.align);
        const std::string_view label = detail::to_text(text...);
        const bool is_selected = selected == value;
        const auto [now_on, state] = detail::observe_widget(ctx, style(ctx).option.touch_padding,
            [&](nk_context* c) {
                return nk_option_text_align(c, detail::text_data(label), detail::text_length(label),
                                            is_selected ? nk_true : nk_false,
                                            detail::box_side(options), detail::resolve_align(options.align)) != 0;
            });
        const bool changed = now_on && !is_selected;
        if (changed) {
            selected = value;
        }
        return detail::make_result(changed, state);
    }

    /// nk::radio with the default options
    template<typename T, typename... Args>
        requires (!std::same_as <std::remove_cvref_t <T>, toggle_options>) &&
                 std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result radio(context_ref ctx, T& selected, const std::type_identity_t <T>& value, const Args&... text) {
        return radio(ctx, toggle_options{}, selected, value, text...);
    }

    // =========================================================================
    // nk::selectable
    // =========================================================================

    /**
     * @brief A full-width row that is highlighted while `value` is true; clicking flips `value`.
     * Text is joined as in nk::label.
     */
    template<typename... Args>
    widget_result selectable(context_ref ctx, const selectable_options& options, bool& value, const Args&... text) {
        detail::check_toggle_options(ctx, options.align);
        const std::string_view label = detail::to_text(text...);
        nk_bool on = value ? nk_true : nk_false;
        const auto [changed, state] = detail::observe_widget(ctx, style(ctx).selectable.touch_padding,
            [&](nk_context* c) {
                return nk_selectable_text(c, detail::text_data(label), detail::text_length(label),
                                          detail::resolve_align(options.align), &on) != 0;
            });
        value = on != 0;
        return detail::make_result(changed, state);
    }

    /// nk::selectable for a bool, with the default options
    template<typename... Args>
    widget_result selectable(context_ref ctx, bool& value, const Args&... text) {
        return selectable(ctx, selectable_options{}, value, text...);
    }

    /**
     * @brief One row of a single-selection list: highlighted when `selected == value`, selects `value` when clicked.
     *
     * @code
     * for (int i = 0; i < count; ++i) {
     *     nk_row(ctx, 22, 1) { nk::selectable(ctx, app.selected, i, names[i]); }
     * }
     * @endcode
     *
     * Like nk::radio, clicking the selected row keeps it selected.
     */
    template<typename T, typename... Args>
        requires (!std::same_as <T, bool>) && std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result selectable(context_ref ctx, const selectable_options& options, T& selected,
                             const std::type_identity_t <T>& value, const Args&... text) {
        bool on = selected == value;
        const bool was_on = on;
        widget_result row = selectable(ctx, options, on, text...);
        row.changed = on && !was_on;
        if (row.changed) {
            selected = value;
        }
        return row;
    }

    /// nk::selectable for a single-selection list, with the default options
    template<typename T, typename... Args>
        requires (!std::same_as <std::remove_cvref_t <T>, selectable_options>) && (!std::same_as <T, bool>) &&
                 std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result selectable(context_ref ctx, T& selected, const std::type_identity_t <T>& value,
                             const Args&... text) {
        return selectable(ctx, selectable_options{}, selected, value, text...);
    }
}
