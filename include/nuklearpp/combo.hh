//
// Created by igor on 04/10/2026.
//

#pragma once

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

    /// Options of nkx::combo
    struct combo_options {
        nkx::size size{}; ///< the popup: 0 width = the header's width; the most height, 0 = as tall as the items (§32.4)
        float item_height = 0; ///< 0 = the automatic row height
    };

    /// One entry of a value list: `nkx::combo(ctx, mode, {{mode::fast, "Fast"}, {mode::safe, "Safe"}})`
    template<typename T>
    struct combo_choice {
        T value;
        std::string_view text;
    };

    namespace detail {
        /// A combo's items: texts read in place (not strings made on the fly: they would dangle)
        template<typename Range>
        concept text_range = in_place_text_range<Range>;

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
                    nk_spacer(native); // (a release build: its cell left empty, §31.15)
                }
                return {};
            }
            // (0: the header's width, as tall as the items: §32.4)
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
                    nk_combo_end(c);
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
        // (out of range in a release build: the combo does nothing, its cell left empty: §31.15)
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

    /// nkx::combo over an index, with the default options
    template<std::integral Index, detail::text_range Range>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, Index& selected, const Range& items) {
        return combo(ctx, combo_options{}, selected, items);
    }

    /// nkx::combo over an index, with the items written in place: `nkx::combo(ctx, opts, level, {"Low", "High"})`
    template<std::integral Index>
        requires (!std::same_as <Index, bool>)
    widget_result combo(context_ref ctx, const combo_options& options, Index& selected,
                        std::initializer_list <std::string_view> items) {
        return combo <Index, std::initializer_list <std::string_view>>(ctx, options, selected, items);
    }

    /// nkx::combo over an index, with the items written in place and the default options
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

    /// nkx::combo over values, written in place: `nkx::combo(ctx, opts, mode, {{mode::a, "A"}, {mode::b, "B"}})`
    template<typename T>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, const combo_options& options, T& selected,
                        std::type_identity_t <std::initializer_list <combo_choice <T>>> choices) {
        return combo <T, std::initializer_list <combo_choice <T>>>(ctx, options, selected, choices);
    }

    /// nkx::combo over values, with the default options
    template<typename T, detail::choice_range <T> Range>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, T& selected, const Range& choices) {
        return combo(ctx, combo_options{}, selected, choices);
    }

    /// nkx::combo over values written in place, with the default options
    template<typename T>
        requires std::equality_comparable <T> && std::assignable_from <T&, const T&>
    widget_result combo(context_ref ctx, T& selected,
                        std::type_identity_t <std::initializer_list <combo_choice <T>>> choices) {
        return combo <T, std::initializer_list <combo_choice <T>>>(ctx, combo_options{}, selected, choices);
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
     * - `size` is the popup's width (0 = the header's width) and maximum height (0 = down to its window's bottom:
     *   §32.4). It comes before the header, as nkx_menu's comes before its title, because the header is any number
     *   of arguments, joined like a label's. Inside, lay out rows as in a window; nkx::menu_item rows close it when
     *   clicked, and nkx::close_menu closes it from code.
     * - The header can change every frame: dropdowns are told apart by their order in the window (shared with
     *   nkx::combo), so call them every frame in the same order. One popup per window at a time.
     * - The content runs only while it is open.
     */
    class [[nodiscard]] dropdown : public detail::scope_guard <detail::end_rule::if_open, nk_combo_end> {
        public:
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
                    return false; // (a release build: it doesn't open, §31.15)
                }
                size = detail::popup_size(ctx, size); // (0: the header's width, down to the window's bottom: §32.4)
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
                            return nk_combo_begin_image(native, icon, size) != 0;
                        }
                    } else {
                        const std::string_view text = detail::text_slice <1>(all, std::make_index_sequence <count - 1>{});
                        if constexpr (detail::is_symbol_v <first_type>) {
                            return nk_combo_begin_symbol_text(native, detail::text_data(text), detail::text_length(text),
                                                              static_cast <nk_symbol_type>(icon), size) != 0;
                        } else {
                            return nk_combo_begin_image_text(native, detail::text_data(text), detail::text_length(text),
                                                             icon, size) != 0;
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
 * Form: `nkx_dropdown(ctx, size, header...)`, `size` = {width, max_height} of the popup (width 0 = the header's);
 * `header` = text parts joined as in nkx::label, or a lone nk_color / nk_colorf (a swatch), or an nkx::symbol or
 * nk_image, optionally followed by text.
 * Dropdowns are told apart by their order in the window: call them every frame in the same order.
 * @code
 * nkx_dropdown(ctx, {200, 200}, "Total: ", a + b) { nkx_grid(ctx, 30, 1) { ... } }
 * nkx_dropdown(ctx, {200, 400}, app.color) { nkx_row(ctx, 120, 1) { nkx::color_picker(ctx, app.color); } }
 * @endcode
 * @see nkx::dropdown, nkx::combo (a plain list)
 */
#define nkx_dropdown(...) \
    NKX_SCOPE_IF_OPEN(::nkx::dropdown, nkx_dropdown_, __VA_ARGS__)
