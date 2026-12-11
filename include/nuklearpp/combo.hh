//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file combo.hh
 * @brief Combo boxes: nkx::combo (a list to pick from) and nkx::dropdown / nkx_dropdown (a popup with any content).
 *
 * nkx::combo shows the selected item in a header in the next cell; clicking it opens a popup list, and clicking an
 * item selects it. It picks either an index into a range of strings or a value from a list of value/text choices
 * (an enum, for example).
 *
 * nkx_dropdown is the general form: a header showing text, a color swatch, a symbol or an image, and a popup whose
 * body is any widgets, built only while it is open.
 *
 * Combos and dropdowns are told apart by their order in the window, so build them every frame in the same order.
 * A window shows one popup at a time (menus, combos, popups and tooltips alike).
 *
 * Popup sizes follow one rule: a zero width is the header's width; the height is the most the popup gets (it is as
 * tall as its content up to that), and a zero height is as much as is needed: a combo's items, or for a dropdown the
 * room from the header down to its window's bottom.
 *
 * @code
 * static constexpr std::array sizes{"Small", "Medium", "Large"};
 * nkx_row(ctx, 25, 2) {
 *     nkx::combo(ctx, app.size, sizes);
 *     nkx_dropdown(ctx, {200, 0}, "Volume: ", app.volume) {
 *         nkx_row(ctx, 25, 1) { nkx::slider(ctx, app.volume, 0, 100, 1); }
 *     }
 * }
 * @endcode
 */

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <ranges>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    // =========================================================================
    // nkx::combo: a list to pick from
    // =========================================================================

    /// Options of nkx::combo.
    struct combo_options {
        /// The popup's width (0, the default: the header's width) and maximum height (0, the default: as tall as
        /// the items); in pixels, not negative.
        nkx::size size{};
        float item_height = 0; ///< The height of each item's row, in pixels; 0 (the default) is the automatic height.
    };

    /**
     * @brief One entry of a value list: `nkx::combo(ctx, mode, {{mode::fast, "Fast"}, {mode::safe, "Safe"}})`.
     * @tparam T The value type.
     */
    template<typename T>
    struct combo_choice {
        T value;               ///< The value the entry stands for.
        std::string_view text; ///< The text shown; the string must outlive the combo's call.
    };

    namespace detail {
        /// A combo's items: texts read in place (not strings made on the fly: they would dangle).
        template<typename Range>
        concept text_range = in_place_text_range<Range>;

        /// A random-access, sized range of nkx::combo_choice<T>.
        template<typename Range, typename T>
        concept choice_range = std::ranges::random_access_range <const Range> &&
                               std::ranges::sized_range <const Range> &&
                               std::same_as <std::ranges::range_value_t <const Range>, combo_choice <T>>;

        /**
         * @brief A list combo: a header showing `header`, and a popup with `count` items from `text_at(i)`.
         * Returns the header's state and the item clicked this frame, if any.
         */
        template<typename TextAt>
        [[nodiscard]] std::pair <widget_result, std::optional <std::size_t>>
        combo_list(context_ref ctx, const combo_options& options, std::string_view header, std::size_t count,
                   TextAt&& text_at) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nkx::combo must be used inside a window or group");
            DEBUG_ENFORCE(options.item_height >= 0 && "nkx::combo: item_height must not be negative");
            DEBUG_ENFORCE(options.size.w >= 0 && options.size.h >= 0 && "nkx::combo: the popup size must not be negative");
            nk_context* native = ctx.native();
            const struct nk_vec2 spacing = native->style.window.spacing;
            const struct nk_vec2 padding = native->style.window.combo_padding;
            if (current_panel(ctx) == nullptr || options.item_height < 0 || options.size.w < 0 || options.size.h < 0) {
                if (current_panel(ctx) != nullptr) {
                    nk_spacer(native); // (a release build: its cell left empty, so the layout doesn't shift)
                }
                return {};
            }
            // (0: the header's width, as tall as the items)
            const float item = options.item_height > 0 ? options.item_height
                                                       : native->style.font->height + 2 * native->style.text.padding.y +
                                                             2 * native->style.window.min_row_height_padding;
            const float fit = static_cast <float>(count) * (item + spacing.y) + 2 * spacing.y + 2 * padding.y;
            const struct nk_vec2 size = popup_size(ctx, options.size, fit);

            std::optional <std::size_t> picked;
            const auto [unused, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                if (nk_combo_begin_text(c, text_data(header), text_length(header), size)) {
                    const nk_flags header_state = c->last_widget_state; // the items below overwrite it
                    nk_layout_row_dynamic(c, options.item_height, 1);
                    for (std::size_t i = 0; i < count; ++i) {
                        const std::string_view text = text_at(i);
                        if (nk_combo_item_text(c, text_data(text), text_length(text), NK_TEXT_LEFT)) {
                            picked = i;
                        }
                    }
                    end_combo(c);
                    c->last_widget_state = header_state;
                }
                return 0;
            });
            (void)unused;
            return {make_result(false, state), picked};
        }
    }

    /**
     * @brief A list to pick from: the header shows `items[selected]`; clicking an item selects its index.
     *
     * @code
     * static constexpr std::array weapons{"Fist", "Pistol", "Shotgun", "Plasma", "BFG"};
     * nkx::combo(ctx, app.weapon, weapons);
     * @endcode
     *
     * `items` is any random-access range of strings; `selected` any integer, within the range. `changed` is true
     * when the selection moved. Combos are told apart by their order in the window: call them every frame in
     * the same order. A window shows one popup at a time (menus, popups, tooltips included).
     *
     * @tparam Index Any integer type but bool.
     * @tparam Range A random-access, sized range whose elements are texts stored in it (std::string,
     *         std::string_view, const char*, ...), not strings made on the fly.
     * @param ctx The context.
     * @param options The popup's size and the items' height.
     * @param[in,out] selected The selected item's index; set when the user clicks another item.
     * @param items The items; read during the call only.
     * @return The header's result: `changed` is true in the frame the user picks a different item.
     * @pre Called inside a window or group; `selected` is an index into `items` (unless `items` is empty: then the
     *      header is blank); `options` not negative. A debug build traps otherwise; a release build does nothing
     *      (inside a window the cell is left empty) and returns an empty result.
     */
    template<std::integral Index, detail::text_range Range>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, const combo_options& options, Index& selected, const Range& items) {
        const auto count = static_cast <std::size_t>(std::ranges::size(items));
        DEBUG_ENFORCE((count == 0 || (std::cmp_greater_equal(selected, 0) && std::cmp_less(selected, count))) &&
                      "nkx::combo: selected is not an index into items");
        const auto first = std::ranges::begin(items);
        auto text_at = [&first](std::size_t i) {
            return detail::to_nk_text(first[static_cast <std::ranges::range_difference_t <const Range>>(i)]).view();
        };
        // (out of range in a release build: the combo does nothing, its cell left empty)
        const bool in_range = count != 0 && std::cmp_greater_equal(selected, 0) && std::cmp_less(selected, count);
        if (count != 0 && !in_range) {
            if (detail::current_panel(ctx) != nullptr) {
                nk_spacer(ctx.native());
            }
            return {};
        }
        const std::string_view header = in_range ? text_at(static_cast <std::size_t>(selected)) : std::string_view{};

        auto [list, picked] = detail::combo_list(ctx, options, header, count, text_at);
        if (picked && std::cmp_not_equal(*picked, selected)) {
            selected = static_cast <Index>(*picked);
            list.changed = true;
        }
        return list;
    }

    /**
     * @brief nkx::combo over an index, with the default options.
     * @param ctx The context.
     * @param[in,out] selected The selected item's index; set when the user clicks another item.
     * @param items The items: any random-access range of texts.
     * @return The header's result: `changed` is true in the frame the user picks a different item.
     */
    template<std::integral Index, detail::text_range Range>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, Index& selected, const Range& items) {
        return combo(ctx, combo_options{}, selected, items);
    }

    /**
     * @brief nkx::combo over an index, with the items written in place:
     * `nkx::combo(ctx, opts, level, {"Low", "High"})`.
     * @param ctx The context.
     * @param options The popup's size and the items' height.
     * @param[in,out] selected The selected item's index; set when the user clicks another item.
     * @param items The items.
     * @return The header's result: `changed` is true in the frame the user picks a different item.
     */
    template<std::integral Index>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, const combo_options& options, Index& selected,
                        std::initializer_list <std::string_view> items) {
        return combo <Index, std::initializer_list <std::string_view>>(ctx, options, selected, items);
    }

    /**
     * @brief nkx::combo over an index, with the items written in place and the default options.
     * @param ctx The context.
     * @param[in,out] selected The selected item's index; set when the user clicks another item.
     * @param items The items.
     * @return The header's result: `changed` is true in the frame the user picks a different item.
     */
    template<std::integral Index>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, Index& selected, std::initializer_list <std::string_view> items) {
        return combo <Index, std::initializer_list <std::string_view>>(ctx, combo_options{}, selected, items);
    }

    /**
     * @brief A list of values to pick from, e.g. an enum: the header shows the text of the choice equal to
     * `selected` (nothing if none is); clicking an item sets `selected` to its value.
     *
     * @code
     * nkx::combo(ctx, app.anchor, {{nkx::tooltip_anchor::top_left, "TOP_LEFT"},
     *                             {nkx::tooltip_anchor::top_center, "TOP_CENTER"}});
     * @endcode
     *
     * @tparam T The value type: equality-comparable and copy-assignable.
     * @tparam Range A random-access, sized range of nkx::combo_choice<T>.
     * @param ctx The context.
     * @param options The popup's size and the items' height.
     * @param[in,out] selected The selected value; set to the clicked choice's value when it differs.
     * @param choices The choices; read during the call only.
     * @return The header's result: `changed` is true in the frame the user picks a different value.
     * @pre Called inside a window or group; `options` not negative. A debug build traps otherwise; a release build
     *      does nothing and returns an empty result.
     */
    template<typename T, detail::choice_range <T> Range>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, const combo_options& options, T& selected, const Range& choices) {
        const auto count = static_cast <std::size_t>(std::ranges::size(choices));
        const auto first = std::ranges::begin(choices);
        // The range's own reference type: a reference into a vector, a value from a range making its choices on the
        // fly (never a reference to a temporary)
        auto choice_at = [&first](std::size_t i) -> std::ranges::range_reference_t <const Range> {
            return first[static_cast <std::ranges::range_difference_t <const Range>>(i)];
        };
        std::string_view header;
        for (std::size_t i = 0; i < count; ++i) {
            if (choice_at(i).value == selected) {
                header = choice_at(i).text;
                break;
            }
        }

        auto [list, picked] = detail::combo_list(ctx, options, header, count,
                                                 [&](std::size_t i) { return choice_at(i).text; });
        if (picked && !(choice_at(*picked).value == selected)) {
            selected = choice_at(*picked).value;
            list.changed = true;
        }
        return list;
    }

    /**
     * @brief nkx::combo over values written in place: `nkx::combo(ctx, opts, mode, {{mode::a, "A"}, {mode::b, "B"}})`.
     * @param ctx The context.
     * @param options The popup's size and the items' height.
     * @param[in,out] selected The selected value; set to the clicked choice's value when it differs.
     * @param choices The choices.
     * @return The header's result: `changed` is true in the frame the user picks a different value.
     */
    template<typename T>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, const combo_options& options, T& selected,
                        std::type_identity_t <std::initializer_list <combo_choice <T>>> choices) {
        return combo <T, std::initializer_list <combo_choice <T>>>(ctx, options, selected, choices);
    }

    /**
     * @brief nkx::combo over values, with the default options.
     * @param ctx The context.
     * @param[in,out] selected The selected value; set to the clicked choice's value when it differs.
     * @param choices The choices: a random-access range of nkx::combo_choice.
     * @return The header's result: `changed` is true in the frame the user picks a different value.
     */
    template<typename T, detail::choice_range <T> Range>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, T& selected, const Range& choices) {
        return combo(ctx, combo_options{}, selected, choices);
    }

    /**
     * @brief nkx::combo over values written in place, with the default options.
     * @param ctx The context.
     * @param[in,out] selected The selected value; set to the clicked choice's value when it differs.
     * @param choices The choices.
     * @return The header's result: `changed` is true in the frame the user picks a different value.
     */
    template<typename T>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, T& selected,
                        std::type_identity_t <std::initializer_list <combo_choice <T>>> choices) {
        return combo <T, std::initializer_list <combo_choice <T>>>(ctx, combo_options{}, selected, choices);
    }

    // =========================================================================
    // Enumerations that declare their choices
    // =========================================================================

    /**
     * @brief The tag an enumeration declares its choices with, once, for every combo of the library.
     *
     * The declaration is a function `choices(nkx::choices_for<E>)` in the enumeration's namespace (found by
     * argument-dependent lookup), returning a random-access, sized range of nkx::combo_choice<E>: by value (an
     * array) or by reference to one that lives on. nkx::combo, the toolkit's combo_box and its property grid's
     * property_row then take a variable of the enumeration directly, the choices in the declared order.
     *
     * @code
     * namespace game {
     *     enum class stance { hold, attack, retreat };
     *     constexpr std::array<nkx::combo_choice<stance>, 3> choices(nkx::choices_for<stance>) {
     *         return {{{stance::hold, "Hold"}, {stance::attack, "Attack"}, {stance::retreat, "Retreat"}}};
     *     }
     * }
     * nkx::combo(ctx, unit.stance);
     * @endcode
     *
     * @tparam E The enumeration.
     */
    template<typename E>
    struct choices_for {};

    namespace detail::choices_hook {
        // An enumeration's choices are found by argument-dependent lookup: this declaration hides any choices of the
        // global namespace and of nkx::detail from the unqualified call below. (nkx is an associated namespace of
        // choices_for<E>, so a declaration in nkx itself is found too.)
        void choices() = delete;

        /// E is an enumeration with a choices(nkx::choices_for<E>) found by argument-dependent lookup.
        template<typename E>
        concept declared = std::is_enum_v <E> && requires {
            { choices(choices_for <E>{}) } -> choice_range <E>;
        };

        /// E's declared choices: the range its declaration returns.
        template<declared E>
        [[nodiscard]] constexpr decltype(auto) of() {
            return choices(choices_for <E>{});
        }

        /// The position of the choice whose value equals `value` among `list`, or -1 if none does.
        template<typename E, typename Range>
        [[nodiscard]] constexpr int index_of(const Range& list, const E& value) {
            int i = 0;
            for (const auto& choice : list) {
                if (choice.value == value) {
                    return i;
                }
                ++i;
            }
            return -1;
        }

        /// True when no two choices of `list` have the same value.
        template<typename Range>
        [[nodiscard]] constexpr bool distinct_values(const Range& list) {
            const auto first = std::ranges::begin(list);
            const auto count = std::ranges::distance(list);
            for (std::ranges::range_difference_t <const Range> i = 0; i < count; ++i) {
                for (auto j = i + 1; j < count; ++j) {
                    if (first[i].value == first[j].value) {
                        return false;
                    }
                }
            }
            return true;
        }

        /// distinct_values of E's choices, checked at the first call only: they are the same at every call.
        template<declared E, typename Range>
        [[nodiscard]] bool distinct_choices(const Range& list) {
            static const bool distinct = distinct_values(list);
            return distinct;
        }

        /**
         * @brief Runs a list that picks by index over E's declared choices, for the toolkit's index-based lists.
         *
         * `pick(index, texts)` gets the position of `selected` among the choices (-1 when none has it) to change, and
         * a range of the choices' texts (std::string_view, by value); it returns its widget_result. The value of the
         * choice picked is written to `selected`, and the result's `changed` is true only when the value changed.
         *
         * @pre The choices' values are distinct: an index names one value and a value one index (a debug build traps
         *      otherwise).
         */
        template<declared E, typename Pick>
        [[nodiscard]] widget_result pick_by_index(E& selected, Pick&& pick) {
            const auto& list = of <E>();
            DEBUG_ENFORCE(distinct_choices <E>(list) && "nkx: two choices of an enumeration have the same value");
            const auto texts = std::views::transform(list, [](const combo_choice <E>& choice) -> std::string_view {
                return choice.text;
            });
            int index = index_of(list, selected);
            widget_result result = std::forward <Pick>(pick)(index, texts);
            const E before = selected;
            if (result.changed && index >= 0 && index < static_cast <int>(std::ranges::size(list))) {
                selected = std::ranges::begin(list)[index].value;
            }
            result.changed = !(selected == before);
            return result;
        }
    }

    /// An enumeration that declares its choices with nkx::choices_for.
    template<typename E>
    concept has_choices = detail::choices_hook::declared <E>;

    /**
     * @brief Picks a value of an enumeration that declares its choices (nkx::choices_for): the header shows the text of
     * the choice equal to `selected`, and clicking an item sets it.
     *
     * @param ctx The context.
     * @param options The popup's size and the items' height.
     * @param[in,out] selected The selected value.
     * @return The header's result: `changed` is true in the frame the user picks a different value.
     * @pre As for the other combos.
     */
    template<has_choices E>
    widget_result combo(context_ref ctx, const combo_options& options, E& selected) {
        const auto& choices = detail::choices_hook::of <E>();
        return combo(ctx, options, selected, choices);
    }

    /// Picks a value of an enumeration that declares its choices, with the default options; see the overload with
    /// nkx::combo_options.
    template<has_choices E>
    widget_result combo(context_ref ctx, E& selected) {
        return combo(ctx, combo_options{}, selected);
    }

    // =========================================================================
    // nkx::dropdown: a header with any content in its popup
    // =========================================================================

    /**
     * @brief A combo with any content: a header in the next cell showing a value, and a popup to change it.
     *
     * @code
     * nkx_dropdown(ctx, {200, 200}, "Total: ", a + b) {            // text, joined as in nkx::label
     *     nkx_grid(ctx, 30, 1) { nkx::progress(ctx, {.editable = true}, a, 100); ... }
     * }
     * nkx_dropdown(ctx, {200, 200}, app.color) { ...sliders... }    // a lone color: a color swatch
     * nkx_dropdown(ctx, {200, 200}, nkx::symbol::plus) { ... }       // a symbol
     * nkx_dropdown(ctx, {200, 200}, nkx::symbol::plus, "Add") { ... } // a symbol, then text
     * nkx_dropdown(ctx, {200, 200}, icons.image(), "Files") { ... } // an image works as a symbol does
     * @endcode
     *
     * - `size` is the popup's width (0 = the header's width) and maximum height (0 = down to its window's bottom;
     *   the popup is as tall as its content up to it). It comes before the header, as nkx_menu's comes before its
     *   title, because the header is any number of arguments, joined like a label's. Inside, lay out rows as in a
     *   window; nkx::menu_item rows close it when clicked, and nkx::close_menu closes it from code.
     * - The header can change every frame: dropdowns are told apart by their order in the window (shared with
     *   nkx::combo), so call them every frame in the same order. One popup per window at a time.
     * - The content runs only while it is open.
     *
     * The object tests as open; while it is, the destructor closes the popup's scope (nk_combo_end). Usually written
     * through nkx_dropdown.
     */
    class [[nodiscard]] dropdown : public detail::scope_guard <detail::end_rule::if_open, detail::end_combo> {
        public:
            /**
             * @brief Places the header in the next cell and begins the popup if it is open.
             * @param ctx The context.
             * @param size The popup's width (0: the header's) and maximum height (0: down to the window's bottom),
             *        in pixels; not negative.
             * @param header A lone color (a swatch); or an nkx::symbol or an image, optionally followed by text
             *        parts; or text parts joined as in nkx::label.
             * @pre Called inside a window or group, with a non-negative size. A debug build traps otherwise; a
             *      release build doesn't open.
             */
            template<typename... Args>
                requires (sizeof...(Args) > 0)
            dropdown(context_ref ctx, nkx::size size, const Args&... header)
                : scope_guard(ctx, begin_dropdown(ctx, size, header...)) {
            }

        private:
            template<typename... Args>
            static bool begin_dropdown(context_ref ctx, struct nk_vec2 size, const Args&... header) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::dropdown must be used inside a window or group");
                DEBUG_ENFORCE(size.x >= 0 && size.y >= 0 && "nkx::dropdown: the popup size must not be negative");
                if (detail::current_panel(ctx) == nullptr || !(size.x >= 0 && size.y >= 0)) {
                    return false; // (a release build: it doesn't open)
                }
                size = detail::popup_size(ctx, size); // (0: the header's width, down to the window's bottom)
                nk_context* native = ctx.native();
                constexpr std::size_t count = sizeof...(Args);
                using first_type = std::remove_cvref_t <std::tuple_element_t <0, std::tuple <Args...>>>;

                if constexpr (count == 1 && detail::color_like <first_type>) {
                    const auto& color = std::get <0>(std::forward_as_tuple(header...));
                    return nk_combo_begin_color(native, detail::to_nk_color(color), size) != 0;
                } else if constexpr (detail::is_icon_v <first_type>) {
                    static_assert(detail::find_icon <Args...>() == detail::icon_position::first,
                                  "nkx::dropdown: an icon (symbol or image) goes first");
                    const auto all = std::forward_as_tuple(header...);
                    const auto& icon = std::get <0>(all);
                    if constexpr (count == 1) {
                        if constexpr (detail::is_symbol_v <first_type>) {
                            return nk_combo_begin_symbol(native, static_cast <nk_symbol_type>(icon), size) != 0;
                        } else {
                            return nk_combo_begin_image(native, image_ref(icon), size) != 0;
                        }
                    } else {
                        const std::string_view text = detail::text_slice <1>(all, std::make_index_sequence <count - 1>{});
                        if constexpr (detail::is_symbol_v <first_type>) {
                            return nk_combo_begin_symbol_text(native, detail::text_data(text), detail::text_length(text),
                                                              static_cast <nk_symbol_type>(icon), size) != 0;
                        } else {
                            return nk_combo_begin_image_text(native, detail::text_data(text), detail::text_length(text),
                                                             image_ref(icon), size) != 0;
                        }
                    }
                } else {
                    static_assert(detail::find_icon <Args...>() == detail::icon_position::none,
                                  "nkx::dropdown: an icon (symbol or image) goes first");
                    const std::string_view text = detail::to_text(header...);
                    return nk_combo_begin_text(native, detail::text_data(text), detail::text_length(text), size) != 0;
                }
            }
    };
}

/**
 * @brief A combo with any content: a header showing a value, and a popup with whatever edits it. The body runs
 * only while it is open; an `else` after the block doesn't compile.
 *
 * Form: `nkx_dropdown(ctx, size, header...)`, `size` = {width, max_height} of the popup (width 0 = the header's;
 * height 0 = down to the window's bottom); `header` = text parts joined as in nkx::label, or a lone color of any
 * color type (a swatch), or an nkx::symbol or an image, optionally followed by text.
 * Dropdowns are told apart by their order in the window: call them every frame in the same order.
 * @code
 * nkx_dropdown(ctx, {200, 200}, "Total: ", a + b) { nkx_grid(ctx, 30, 1) { ... } }
 * nkx_dropdown(ctx, {200, 400}, app.color) { nkx_row(ctx, 120, 1) { nkx::color_picker(ctx, app.color); } }
 * @endcode
 * @see nkx::dropdown, nkx::combo (a plain list)
 */
#define nkx_dropdown(...) \
    NKX_SCOPE_IF_OPEN(::nkx::dropdown, nkx_dropdown_, __VA_ARGS__)
