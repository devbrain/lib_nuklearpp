//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file toggle.hh
 * @brief Toggle widgets: checkboxes, radio buttons and selectable rows.
 *
 * Each widget takes the variable it shows by reference and writes it when the user clicks, so there is no
 * separate state to keep: nkx::checkbox() flips a bool (or one bit of an nkx::flags value), nkx::radio() assigns
 * its value to a shared selection, and nkx::selectable() does either for a full-width highlighted row. The label
 * arguments are joined as in nkx::label. Every call returns an nkx::widget_result whose `changed` (also its bool
 * value) is true on the frame the user changed the variable.
 *
 * @code
 * nkx_row(ctx, 22, 1) {
 *     nkx::checkbox(ctx, app.autosave, "Save automatically");
 *     nkx::radio(ctx, app.difficulty, difficulty::easy, "Easy");
 *     nkx::radio(ctx, app.difficulty, difficulty::hard, "Hard");
 * }
 * @endcode
 */

#include <concepts>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// Options of nkx::checkbox and nkx::radio: `nkx::checkbox(ctx, {.box_right = true}, value, "Label")`.
    struct toggle_options {
        flags <nkx::align> align{}; ///< The text's alignment; empty (the default) means left, vertically centered.
        bool box_right = false;    ///< Put the box after the text instead of before it.
    };

    /// Options of nkx::selectable.
    struct selectable_options {
        /// The text's alignment; empty (the default) means left, vertically centered, or right-aligned when an
        /// icon comes first (see nkx::selectable).
        flags <nkx::align> align{};
    };

    namespace detail {
        /// Nuklear's flag for the side the box is drawn on.
        [[nodiscard]] constexpr nk_flags box_side(const toggle_options& options) noexcept {
            return options.box_right ? NK_WIDGET_RIGHT : NK_WIDGET_LEFT;
        }

        /// Debug checks shared by the toggles: inside a window, and a valid alignment.
        inline void check_toggle_options([[maybe_unused]] context_ref ctx, [[maybe_unused]] flags <nkx::align> align) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk toggles must be used inside a window or group");
            DEBUG_ENFORCE(align_valid(align) && "nk toggles: at most one horizontal and one vertical alignment");
        }

        /// Nuklear's selectables assert on empty text: an empty label becomes one space, which draws nothing.
        [[nodiscard]] constexpr std::string_view selectable_label(std::string_view label) noexcept {
            return label.empty() ? std::string_view{" "} : label;
        }

        /**
         * The alignment of an icon selectable's text. Nuklear puts the icon (symbol or image) on the right when the
         * text is left-aligned, else on the left, and draws the text over the whole row: so the text defaults to the
         * side away from the icon, and must not move to the icon's side.
         */
        [[nodiscard]] inline nk_flags icon_selectable_align(flags <nkx::align> align, icon_position position) {
            nk_flags raw = to_nk(align);
            const nk_flags horizontal = raw & horizontal_align_mask;
            if (position == icon_position::first) {
                DEBUG_ENFORCE(horizontal != NK_TEXT_ALIGN_LEFT &&
                              "nkx::selectable: with the icon first (on the left), the text can't be left-aligned: "
                              "Nuklear would move the icon to the right, under the text");
                if (horizontal == 0) {
                    raw |= NK_TEXT_ALIGN_RIGHT;
                }
            } else {
                DEBUG_ENFORCE((horizontal == 0 || horizontal == NK_TEXT_ALIGN_LEFT) &&
                              "nkx::selectable: with the icon last (on the right), the text must be left-aligned: "
                              "Nuklear would move the icon to the left otherwise");
            }
            return resolve_align(flags <nkx::align>(raw));
        }
    }

    // =========================================================================
    // nkx::checkbox
    // =========================================================================

    /**
     * @brief A checkbox for `value`, with text joined as in nkx::label:
     * `nkx::checkbox(ctx, can_save, "Allow saving")`.
     *
     * Clicking flips `value`; the result's `changed` says it did.
     *
     * @param ctx The context.
     * @param options The text alignment and the box's side.
     * @param[in,out] value The state shown; written when the user clicks.
     * @param text The label pieces, joined as in nkx::label; may be empty.
     * @return The widget's state this frame; `changed` (and the bool value) is true when `value` was flipped.
     * @pre Inside a window or group, and `options.align` has at most one horizontal and one vertical alignment.
     *      Checked by DEBUG_ENFORCE; outside a window, release builds place nothing and leave `value` unchanged.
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

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param[in,out] value The state shown; written when the user clicks.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when `value` was flipped.
     */
    template<typename... Args>
    widget_result checkbox(context_ref ctx, bool& value, const Args&... text) {
        return checkbox(ctx, toggle_options{}, value, text...);
    }

    /**
     * @brief As above, with only a text alignment: `nkx::checkbox(ctx, nkx::align::right, on, "x")`.
     * @param ctx The context.
     * @param align The text alignment.
     * @param[in,out] value The state shown; written when the user clicks.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when `value` was flipped.
     */
    template<detail::alignment_like Alignment, typename... Args>
    widget_result checkbox(context_ref ctx, const Alignment& align, bool& value, const Args&... text) {
        return checkbox(ctx, toggle_options{.align = align}, value, text...);
    }

    /**
     * @brief A checkbox for one bit of a flags value: `nkx::checkbox(ctx, wflags, window_flags::border, "Border")`.
     *
     * The box shows whether `value` has all the bits of `bit`; clicking sets or clears them, leaving the other bits
     * alone.
     *
     * @param ctx The context.
     * @param options The text alignment and the box's side.
     * @param[in,out] value The flags; only the bits of `bit` are written, when the user clicks.
     * @param bit The flag (or flags) the box controls.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when the bits were changed.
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

    /**
     * @brief As above, for a flag, with the default options.
     * @param ctx The context.
     * @param[in,out] value The flags; only the bits of `bit` are written.
     * @param bit The flag (or flags) the box controls.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when the bits were changed.
     */
    template<flags_enum E, typename... Args>
    widget_result checkbox(context_ref ctx, flags <E>& value, E bit, const Args&... text) {
        return checkbox(ctx, toggle_options{}, value, bit, text...);
    }

    // =========================================================================
    // nkx::radio
    // =========================================================================

    /**
     * @brief One option of a choice: shown selected when `selected == value`, and selects `value` when clicked.
     *
     * @code
     * nkx::radio(ctx, app.difficulty, difficulty::easy, "Easy");
     * nkx::radio(ctx, app.difficulty, difficulty::hard, "Hard");
     * @endcode
     *
     * Clicking the selected option keeps it selected (Nuklear's own option would deselect it). `changed` is true
     * only when the selection moved to this option.
     *
     * @tparam T The selection's type: anything comparable with `==` and copy-assignable (an enum, an int, a string).
     * @param ctx The context.
     * @param options The text alignment and the box's side.
     * @param[in,out] selected The current selection, shared by all options of the choice; set to `value` on click.
     * @param value The value this option stands for.
     * @param text The label pieces, joined as in nkx::label.
     * @return The widget's state this frame; tests true when the selection moved to this option.
     * @pre As for nkx::checkbox.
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

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param[in,out] selected The current selection; set to `value` on click.
     * @param value The value this option stands for.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when the selection moved to this option.
     */
    template<typename T, typename... Args>
        requires (!std::same_as <std::remove_cvref_t <T>, toggle_options>) &&
                 std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result radio(context_ref ctx, T& selected, const std::type_identity_t <T>& value, const Args&... text) {
        return radio(ctx, toggle_options{}, selected, value, text...);
    }

    /**
     * @brief As above, with only a text alignment.
     * @param ctx The context.
     * @param align The text alignment.
     * @param[in,out] selected The current selection; set to `value` on click.
     * @param value The value this option stands for.
     * @param text The label pieces.
     * @return The widget's state this frame; tests true when the selection moved to this option.
     */
    template<detail::alignment_like Alignment, typename T, typename... Args>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result radio(context_ref ctx, const Alignment& align, T& selected, const std::type_identity_t <T>& value,
                        const Args&... text) {
        return radio(ctx, toggle_options{.align = align}, selected, value, text...);
    }

    // =========================================================================
    // nkx::selectable
    // =========================================================================

    /**
     * @brief A full-width row that is highlighted while `value` is true; clicking flips `value`.
     * Text is joined as in nkx::label.
     *
     * An icon (nkx::symbol or an image) among the arguments is drawn in the row, as with nkx::button: first puts
     * it on the left (the text then defaults to right-aligned), last on the right (the text stays left-aligned).
     * With the icon first the text can't be left-aligned, and with the icon last it must be: Nuklear picks the
     * icon's side from the text alignment. An empty label is allowed.
     * @code
     * nkx::selectable(ctx, selected, nkx::symbol::circle_solid, selected ? "Selected" : "Unselected");
     * @endcode
     *
     * @param ctx The context.
     * @param options The text alignment.
     * @param[in,out] value Whether the row is highlighted; flipped when the user clicks.
     * @param args The label: text pieces and at most one icon, first or last.
     * @return The widget's state this frame; tests true when `value` was flipped.
     * @pre Inside a window or group, with a valid alignment that respects the icon rule above. Checked by
     *      DEBUG_ENFORCE; release builds place nothing outside a window, and with an icon may draw it on the other
     *      side.
     */
    template<typename... Args>
    widget_result selectable(context_ref ctx, const selectable_options& options, bool& value, const Args&... args) {
        detail::check_toggle_options(ctx, options.align);
        constexpr detail::icon_position position = detail::find_icon <Args...>();
        nk_bool on = value ? nk_true : nk_false;
        const auto [changed, state] = detail::observe_widget(ctx, style(ctx).selectable.touch_padding,
            [&](nk_context* c) {
                if constexpr (position == detail::icon_position::none) {
                    const std::string_view label = detail::selectable_label(detail::to_text(args...));
                    return nk_selectable_text(c, detail::text_data(label), detail::text_length(label),
                                              detail::resolve_align(options.align), &on) != 0;
                } else {
                    constexpr std::size_t count = sizeof...(Args);
                    const auto all = std::forward_as_tuple(args...);
                    const auto& icon = std::get <detail::icon_index <position, count>>(all);
                    const std::string_view label = detail::selectable_label(
                        detail::text_slice <detail::text_offset <position>>(all, std::make_index_sequence <count - 1>{}));
                    const nk_flags align = detail::icon_selectable_align(options.align, position);
                    if constexpr (detail::is_symbol_v <decltype(icon)>) {
                        return nk_selectable_symbol_text(c, static_cast <nk_symbol_type>(icon), detail::text_data(label),
                                                         detail::text_length(label), align, &on) != 0;
                    } else {
                        return nk_selectable_image_text(c, image_ref(icon), detail::text_data(label), detail::text_length(label),
                                                        align, &on) != 0;
                    }
                }
            });
        value = on != 0;
        return detail::make_result(changed, state);
    }

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param[in,out] value Whether the row is highlighted; flipped when the user clicks.
     * @param text The label: text pieces and at most one icon.
     * @return The widget's state this frame; tests true when `value` was flipped.
     */
    template<typename... Args>
    widget_result selectable(context_ref ctx, bool& value, const Args&... text) {
        return selectable(ctx, selectable_options{}, value, text...);
    }

    /**
     * @brief As above, with only a text alignment.
     * @param ctx The context.
     * @param align The text alignment.
     * @param[in,out] value Whether the row is highlighted; flipped when the user clicks.
     * @param text The label: text pieces and at most one icon.
     * @return The widget's state this frame; tests true when `value` was flipped.
     */
    template<detail::alignment_like Alignment, typename... Args>
    widget_result selectable(context_ref ctx, const Alignment& align, bool& value, const Args&... text) {
        return selectable(ctx, selectable_options{.align = align}, value, text...);
    }

    /**
     * @brief One row of a single-selection list: highlighted when `selected == value`, selects `value` when clicked.
     *
     * @code
     * for (int i = 0; i < count; ++i) {
     *     nkx_row(ctx, 22, 1) { nkx::selectable(ctx, app.selected, i, names[i]); }
     * }
     * @endcode
     *
     * Like nkx::radio, clicking the selected row keeps it selected. The label may hold an icon, as for the bool
     * form.
     *
     * @tparam T The selection's type: anything but bool, comparable with `==` and copy-assignable.
     * @param ctx The context.
     * @param options The text alignment.
     * @param[in,out] selected The current selection, shared by all rows; set to `value` on click.
     * @param value The value this row stands for.
     * @param text The label: text pieces and at most one icon.
     * @return The widget's state this frame; tests true when the selection moved to this row.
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

    /**
     * @brief As above, for a single-selection list, with the default options.
     * @param ctx The context.
     * @param[in,out] selected The current selection; set to `value` on click.
     * @param value The value this row stands for.
     * @param text The label: text pieces and at most one icon.
     * @return The widget's state this frame; tests true when the selection moved to this row.
     */
    template<typename T, typename... Args>
        requires (!std::same_as <std::remove_cvref_t <T>, selectable_options>) && (!std::same_as <T, bool>) &&
                 std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result selectable(context_ref ctx, T& selected, const std::type_identity_t <T>& value,
                             const Args&... text) {
        return selectable(ctx, selectable_options{}, selected, value, text...);
    }

    /**
     * @brief As above, for a single-selection list, with only a text alignment.
     * @param ctx The context.
     * @param align The text alignment.
     * @param[in,out] selected The current selection; set to `value` on click.
     * @param value The value this row stands for.
     * @param text The label: text pieces and at most one icon.
     * @return The widget's state this frame; tests true when the selection moved to this row.
     */
    template<detail::alignment_like Alignment, typename T, typename... Args>
        requires (!std::same_as <T, bool>) && std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result selectable(context_ref ctx, const Alignment& align, T& selected,
                             const std::type_identity_t <T>& value, const Args&... text) {
        return selectable(ctx, selectable_options{.align = align}, selected, value, text...);
    }
}
