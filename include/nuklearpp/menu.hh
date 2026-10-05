//
// Created by igor on 04/10/2026.
//

#pragma once

#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    // =========================================================================
    // nkx::menubar
    // =========================================================================

    /**
     * @brief A menubar: rows laid out inside it stay at the top of the window while the rest scrolls.
     *
     * @code
     * nkx_menubar(ctx) {
     *     nkx_row(ctx, 25, nkx::px(45), nkx::px(60)) {
     *         nkx_menu(ctx, "File", {120, 200}) { ... }
     *         nkx_menu(ctx, "Edit", {120, 200}) { ... }
     *     }
     * }
     * @endcode
     *
     * It must be the first content of its window (or group): when it ends, Nuklear moves the panel's top below it.
     */
    class [[nodiscard]] menubar : public detail::scope_guard <detail::end_rule::always, nk_menubar_end> {
        public:
            explicit menubar(context_ref ctx)
                : scope_guard(ctx, begin_menubar(ctx)) {
            }

        private:
            static bool begin_menubar(context_ref ctx) {
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::menubar must be used inside a window or group");
                nk_menubar_begin(ctx.native());
                return true;
            }
    };

    // =========================================================================
    // nkx::menu
    // =========================================================================

    /// Options of a menu with a text header
    struct menu_options {
        flags <nkx::align> align{}; ///< the header text; default: left, vertically centered
    };

    /// A string that only identifies a menu, for headers that show no text: `nkx_menu(ctx, nkx::menu_id{"tools"}, nkx::symbol::plus, {120, 200})`
    struct menu_id {
        std::string_view value;
    };

    namespace detail {
        inline void check_menu(context_ref ctx, struct nk_vec2 size, std::string_view identity) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nkx::menu must be used inside a window or group");
            DEBUG_ENFORCE(size.x > 0 && size.y > 0 && "nkx::menu: the popup size must be positive");
            DEBUG_ENFORCE(!identity.empty() && "nkx::menu: the title (or menu_id) identifies the menu; it must not be empty");
        }

        template<typename Icon>
        concept icon = is_icon_v <Icon>;
    }

    /**
     * @brief A menu: a header in the next cell of the row that opens a popup when clicked.
     *
     * @code
     * nkx_menu(ctx, "File", {120, 200}) {                          // text header
     *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Open")) open(); }
     * }
     * nkx_menu(ctx, nkx::symbol::triangle_down, "Tools", {150, 300}) { ... }   // symbol left of the text
     * nkx_menu(ctx, nkx::menu_id{"tools"}, nkx::symbol::plus, {150, 300}) { ... } // only a symbol
     * nkx_menu(ctx, nkx::menu_id{"files"}, icons.image(), {150, 300}) { ... }    // an image works as a symbol does
     * @endcode
     *
     * - `size` is the popup's width and its maximum height. Inside it, lay out rows as in a window: the popup is
     *   the current window there. Clicking a menu item, or outside the popup, closes it.
     * - The title (or the menu_id) is the menu's identity: it must be unique in the window and stable between
     *   frames. A window shows one popup at a time; while one is open, other menu headers don't open.
     * - The content runs only while the menu is open; nk_menu_end runs only then.
     * - It works in any row; in an nkx::menubar it stays at the top of the window.
     */
    class [[nodiscard]] menu : public detail::scope_guard <detail::end_rule::if_open, nk_menu_end> {
        public:
            /// Text header
            template<detail::text_like Title>
            menu(context_ref ctx, const menu_options& options, const Title& title, detail::any_size size)
                : scope_guard(ctx, begin_text(ctx, options, detail::to_nk_text(title).view(), size.value)) {
            }

            template<detail::text_like Title>
            menu(context_ref ctx, const Title& title, detail::any_size size)
                : menu(ctx, menu_options{}, title, size) {
            }

            /// Icon (symbol or image) left of the title
            template<detail::icon Icon, detail::text_like Title>
            menu(context_ref ctx, const Icon& icon, const Title& title, detail::any_size size)
                : scope_guard(ctx, begin_icon_text(ctx, icon, detail::to_nk_text(title).view(),
                                                   detail::icon_position::first, size.value)) {
            }

            /// Icon (symbol or image) right of the title
            template<detail::text_like Title, detail::icon Icon>
            menu(context_ref ctx, const Title& title, const Icon& icon, detail::any_size size)
                : scope_guard(ctx, begin_icon_text(ctx, icon, detail::to_nk_text(title).view(),
                                                   detail::icon_position::last, size.value)) {
            }

            /// Only an icon; `id` identifies the menu and isn't shown
            template<detail::icon Icon>
            menu(context_ref ctx, menu_id id, const Icon& icon, detail::any_size size)
                : scope_guard(ctx, begin_icon(ctx, id, icon, size.value)) {
            }

        private:
            static bool begin_text(context_ref ctx, const menu_options& options, std::string_view title,
                                   struct nk_vec2 size) {
                detail::check_menu(ctx, size, title);
                DEBUG_ENFORCE(detail::align_valid(options.align) && "nkx::menu: at most one horizontal and one vertical alignment");
                const auto text = detail::to_null_terminated(title); // the identity is hashed up to the terminator
                return nk_menu_begin_text(ctx.native(), text.c_str(), detail::text_length(title),
                                          detail::resolve_align(options.align), size) != 0;
            }

            template<typename Icon>
            static bool begin_icon_text(context_ref ctx, const Icon& icon, std::string_view title,
                                        detail::icon_position position, struct nk_vec2 size) {
                detail::check_menu(ctx, size, title);
                const auto text = detail::to_null_terminated(title);
                const nk_flags side = detail::icon_side(position);
                if constexpr (detail::is_symbol_v <Icon>) {
                    return nk_menu_begin_symbol_text(ctx.native(), text.c_str(), detail::text_length(title), side,
                                                     static_cast <nk_symbol_type>(icon), size) != 0;
                } else {
                    return nk_menu_begin_image_text(ctx.native(), text.c_str(), detail::text_length(title), side, icon,
                                                    size) != 0;
                }
            }

            template<typename Icon>
            static bool begin_icon(context_ref ctx, menu_id id, const Icon& icon, struct nk_vec2 size) {
                detail::check_menu(ctx, size, id.value);
                const auto text = detail::to_null_terminated(id.value);
                if constexpr (detail::is_symbol_v <Icon>) {
                    return nk_menu_begin_symbol(ctx.native(), text.c_str(), static_cast <nk_symbol_type>(icon), size) != 0;
                } else {
                    return nk_menu_begin_image(ctx.native(), text.c_str(), icon, size) != 0;
                }
            }
    };

    // =========================================================================
    // nkx::menu_item, nkx::menu_close
    // =========================================================================

    /// Options of nkx::menu_item
    struct menu_item_options {
        flags <nkx::align> align{}; ///< text-only items; default: left, vertically centered
    };

    namespace detail {
        template<typename... Args>
        [[nodiscard]] button_result menu_item(context_ref ctx, const menu_item_options& options, const Args&... args) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nkx::menu_item must be used inside a menu or popup");
            constexpr icon_position position = find_icon <Args...>();
            constexpr std::size_t count = sizeof...(Args);
            const auto all = std::forward_as_tuple(args...);

            const auto [clicked, state] = observe_widget(ctx, ctx.native()->style.contextual_button.touch_padding,
                [&](nk_context* c) {
                    if constexpr (position == icon_position::none) {
                        DEBUG_ENFORCE(align_valid(options.align) && "nkx::menu_item: at most one horizontal and one vertical alignment");
                        const std::string_view text = to_text(args...);
                        return nk_menu_item_text(c, text_data(text), text_length(text), resolve_align(options.align)) != 0;
                    } else {
                        static_assert(count > 1, "nkx::menu_item: an icon needs text next to it");
                        DEBUG_ENFORCE(options.align.empty() &&
                            "nkx::menu_item: the icon's side comes from the argument order; the text is centered");
                        const auto& icon = std::get <icon_index <position, count>>(all);
                        const std::string_view text =
                            text_slice <text_offset <position>>(all, std::make_index_sequence <count - 1>{});
                        if constexpr (is_symbol_v <decltype(icon)>) {
                            return nk_menu_item_symbol_text(c, static_cast <nk_symbol_type>(icon), text_data(text),
                                                            text_length(text), icon_side(position)) != 0;
                        } else {
                            return nk_menu_item_image_text(c, icon, text_data(text), text_length(text),
                                                           icon_side(position)) != 0;
                        }
                    }
                });
            return button_result{clicked, state.hovered, state.active, state.entered, state.left, state.bounds};
        }
    }

    /**
     * @brief An item of a menu (or context menu): fires when clicked, and closes the menu.
     *
     * Text is joined as in nkx::label; an icon (symbol or image) goes first (left of the text) or last (right of it),
     * as in nkx::button. Use it inside nkx_menu, in a row: `nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Open")) open(); }`
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result menu_item(context_ref ctx, const menu_item_options& options, const Args&... args) {
        return detail::menu_item(ctx, options, args...);
    }

    /// nkx::menu_item with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, menu_item_options>) && (!detail::alignment_like <First>)
    [[nodiscard]] button_result menu_item(context_ref ctx, const First& first, const Rest&... rest) {
        return detail::menu_item(ctx, menu_item_options{}, first, rest...);
    }

    /// nkx::menu_item with only an alignment (text-only items)
    template<detail::alignment_like Alignment, typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result menu_item(context_ref ctx, const Alignment& align, const Args&... args) {
        return detail::menu_item(ctx, menu_item_options{.align = align}, args...);
    }

    /// Closes the open menu from inside it (e.g. after a checkbox in the menu changed); it disappears next frame
    inline void menu_close(context_ref ctx) {
        const nk_window* current = ctx.native()->current;
        DEBUG_ENFORCE(current != nullptr && current->layout != nullptr && current->parent != nullptr &&
                      (static_cast <int>(current->layout->type) & static_cast <int>(NK_PANEL_SET_POPUP)) != 0 &&
                      "nkx::menu_close must be called inside an open menu");
        nk_menu_close(ctx.native());
    }
}

/**
 * @brief The window's menubar: rows inside it (usually with nkx_menu) stay at the top of the window. The body
 * always runs.
 *
 * Form: `nkx_menubar(ctx)`; lay out its contents with a row, one cell per menu.
 * @code
 * nkx_menubar(ctx) {
 *     nkx_row(ctx, 25, 2, 60.0f) {
 *         nkx_menu(ctx, "File", {120, 200}) { ... }
 *         nkx_menu(ctx, "Edit", {120, 200}) { ... }
 *     }
 * }
 * @endcode
 * @see nkx::menubar
 */
#define nkx_menubar(ctx) \
    NKX_SCOPE_ALWAYS(::nkx::menubar, nkx_menubar_, ctx)

/**
 * @brief A menu: a header in the current row that opens a popup. The body runs only while the menu is open; an
 * `else` after the block doesn't compile.
 *
 * Forms (`size` = {width, max_height} of the popup; the title is the menu's identity, unique in the window):
 * - `nkx_menu(ctx, title, size)`
 * - `nkx_menu(ctx, options, title, size)`   nkx::menu_options{.align = ...} for the header text
 * - `nkx_menu(ctx, icon, title, size)`      an icon (nkx::symbol or nk_image) left of the title
 * - `nkx_menu(ctx, title, icon, size)`      the icon right of the title
 * - `nkx_menu(ctx, nkx::menu_id{"id"}, icon, size)`   only an icon; the id identifies the menu
 *
 * Inside, lay out rows; clicking an nkx::menu_item closes the menu, nkx::menu_close closes it from code.
 * @code
 * nkx_menu(ctx, "File", {120, 200}) {
 *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Open")) open(); }
 * }
 * @endcode
 * @see nkx::menu, nkx_menubar
 */
#define nkx_menu(...) \
    NKX_SCOPE_IF_OPEN(::nkx::menu, nkx_menu_, __VA_ARGS__)
