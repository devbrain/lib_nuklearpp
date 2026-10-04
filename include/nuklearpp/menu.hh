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
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nk {
    // =========================================================================
    // nk::menubar
    // =========================================================================

    /**
     * @brief A menubar: rows laid out inside it stay at the top of the window while the rest scrolls.
     *
     * @code
     * nk_menubar(ctx) {
     *     nk_row(ctx, 25, nk::px(45), nk::px(60)) {
     *         nk_menu(ctx, "File", {120, 200}) { ... }
     *         nk_menu(ctx, "Edit", {120, 200}) { ... }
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
                DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nk::menubar must be used inside a window or group");
                nk_menubar_begin(ctx.native());
                return true;
            }
    };

    // =========================================================================
    // nk::menu
    // =========================================================================

    /// Options of a menu with a text header
    struct menu_options {
        flags <nk::align> align{}; ///< the header text; default: left, vertically centered
    };

    /// A string that only identifies a menu, for headers that show no text: `nk_menu(ctx, nk::menu_id{"tools"}, nk::symbol::plus, {120, 200})`
    struct menu_id {
        std::string_view value;
    };

    namespace detail {
        inline void check_menu(context_ref ctx, struct nk_vec2 size, std::string_view identity) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk::menu must be used inside a window or group");
            DEBUG_ENFORCE(size.x > 0 && size.y > 0 && "nk::menu: the popup size must be positive");
            DEBUG_ENFORCE(!identity.empty() && "nk::menu: the title (or menu_id) identifies the menu; it must not be empty");
        }

        /// Nuklear's alignment for a symbol-and-text header or item only picks the symbol's side: "left" puts it right
        [[nodiscard]] constexpr nk_flags symbol_side(bool symbol_first) noexcept {
            return symbol_first ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
        }
    }

    /**
     * @brief A menu: a header in the next cell of the row that opens a popup when clicked.
     *
     * @code
     * nk_menu(ctx, "File", {120, 200}) {                          // text header
     *     nk_row(ctx, 25, 1) { if (nk::menu_item(ctx, "Open")) open(); }
     * }
     * nk_menu(ctx, nk::symbol::triangle_down, "Tools", {150, 300}) { ... }   // symbol left of the text
     * nk_menu(ctx, nk::menu_id{"tools"}, nk::symbol::plus, {150, 300}) { ... } // only a symbol
     * @endcode
     *
     * - `size` is the popup's width and its maximum height. Inside it, lay out rows as in a window: the popup is
     *   the current window there. Clicking a menu item, or outside the popup, closes it.
     * - The title (or the menu_id) is the menu's identity: it must be unique in the window and stable between
     *   frames. A window shows one popup at a time; while one is open, other menu headers don't open.
     * - The content runs only while the menu is open; nk_menu_end runs only then.
     * - It works in any row; in an nk::menubar it stays at the top of the window.
     */
    class [[nodiscard]] menu : public detail::scope_guard <detail::end_rule::if_open, nk_menu_end> {
        public:
            /// Text header
            template<detail::text_like Title>
            menu(context_ref ctx, const menu_options& options, const Title& title, struct nk_vec2 size)
                : scope_guard(ctx, begin_text(ctx, options, detail::to_nk_text(title).view(), size)) {
            }

            template<detail::text_like Title>
            menu(context_ref ctx, const Title& title, struct nk_vec2 size)
                : menu(ctx, menu_options{}, title, size) {
            }

            /// Symbol left of the title
            template<detail::text_like Title>
            menu(context_ref ctx, symbol sym, const Title& title, struct nk_vec2 size)
                : scope_guard(ctx, begin_symbol_text(ctx, sym, detail::to_nk_text(title).view(), true, size)) {
            }

            /// Symbol right of the title
            template<detail::text_like Title>
            menu(context_ref ctx, const Title& title, symbol sym, struct nk_vec2 size)
                : scope_guard(ctx, begin_symbol_text(ctx, sym, detail::to_nk_text(title).view(), false, size)) {
            }

            /// Only a symbol; `id` identifies the menu and isn't shown
            menu(context_ref ctx, menu_id id, symbol sym, struct nk_vec2 size)
                : scope_guard(ctx, begin_symbol(ctx, id, sym, size)) {
            }

        private:
            static bool begin_text(context_ref ctx, const menu_options& options, std::string_view title,
                                   struct nk_vec2 size) {
                detail::check_menu(ctx, size, title);
                DEBUG_ENFORCE(detail::align_valid(options.align) && "nk::menu: at most one horizontal and one vertical alignment");
                const auto text = detail::to_null_terminated(title); // the identity is hashed up to the terminator
                return nk_menu_begin_text(ctx.native(), text.c_str(), detail::text_length(title),
                                          detail::resolve_align(options.align), size) != 0;
            }

            static bool begin_symbol_text(context_ref ctx, symbol sym, std::string_view title, bool symbol_first,
                                          struct nk_vec2 size) {
                detail::check_menu(ctx, size, title);
                const auto text = detail::to_null_terminated(title);
                return nk_menu_begin_symbol_text(ctx.native(), text.c_str(), detail::text_length(title),
                                                 detail::symbol_side(symbol_first), static_cast <nk_symbol_type>(sym),
                                                 size) != 0;
            }

            static bool begin_symbol(context_ref ctx, menu_id id, symbol sym, struct nk_vec2 size) {
                detail::check_menu(ctx, size, id.value);
                const auto text = detail::to_null_terminated(id.value);
                return nk_menu_begin_symbol(ctx.native(), text.c_str(), static_cast <nk_symbol_type>(sym), size) != 0;
            }
    };

    // =========================================================================
    // nk::menu_item, nk::menu_close
    // =========================================================================

    /// Options of nk::menu_item
    struct menu_item_options {
        flags <nk::align> align{}; ///< text-only items; default: left, vertically centered
    };

    namespace detail {
        template<typename... Args>
        [[nodiscard]] button_result menu_item(context_ref ctx, const menu_item_options& options, const Args&... args) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk::menu_item must be used inside a menu or popup");
            constexpr symbol_position position = find_symbol <Args...>();
            constexpr std::size_t count = sizeof...(Args);
            const auto all = std::forward_as_tuple(args...);

            const auto [clicked, state] = observe_widget(ctx, ctx.native()->style.contextual_button.touch_padding,
                [&](nk_context* c) {
                    if constexpr (position == symbol_position::none) {
                        DEBUG_ENFORCE(align_valid(options.align) && "nk::menu_item: at most one horizontal and one vertical alignment");
                        const std::string_view text = to_text(args...);
                        return nk_menu_item_text(c, text_data(text), text_length(text), resolve_align(options.align)) != 0;
                    } else {
                        static_assert(count > 1, "nk::menu_item: a symbol needs text next to it");
                        DEBUG_ENFORCE(options.align.empty() &&
                            "nk::menu_item: the symbol's side comes from the argument order; the text is centered");
                        const auto sym = static_cast <nk_symbol_type>(
                            std::get <position == symbol_position::first ? 0 : count - 1>(all));
                        constexpr std::size_t offset = position == symbol_position::first ? 1 : 0;
                        const std::string_view text = text_slice <offset>(all, std::make_index_sequence <count - 1>{});
                        return nk_menu_item_symbol_text(c, sym, text_data(text), text_length(text),
                                                        symbol_side(position == symbol_position::first)) != 0;
                    }
                });
            return button_result{clicked, state.hovered, state.active, state.entered, state.left, state.bounds};
        }
    }

    /**
     * @brief An item of a menu (or context menu): fires when clicked, and closes the menu.
     *
     * Text is joined as in nk::label; a symbol goes first (left of the text) or last (right of it), as in
     * nk::button. Use it inside nk_menu, in a row: `nk_row(ctx, 25, 1) { if (nk::menu_item(ctx, "Open")) open(); }`
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result menu_item(context_ref ctx, const menu_item_options& options, const Args&... args) {
        return detail::menu_item(ctx, options, args...);
    }

    /// nk::menu_item with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, menu_item_options>)
    [[nodiscard]] button_result menu_item(context_ref ctx, const First& first, const Rest&... rest) {
        return detail::menu_item(ctx, menu_item_options{}, first, rest...);
    }

    /// Closes the open menu from inside it (e.g. after a checkbox in the menu changed); it disappears next frame
    inline void menu_close(context_ref ctx) {
        const nk_window* current = ctx.native()->current;
        DEBUG_ENFORCE(current != nullptr && current->layout != nullptr && current->parent != nullptr &&
                      (static_cast <int>(current->layout->type) & static_cast <int>(NK_PANEL_SET_POPUP)) != 0 &&
                      "nk::menu_close must be called inside an open menu");
        nk_menu_close(ctx.native());
    }
}

/**
 * @brief `nk_menubar(ctx) { rows }`: a menubar that ends at the closing brace (see nk::menubar).
 */
#define nk_menubar(ctx) \
    if (::nk::menubar NUKLEARPP_CONCAT(nk_menubar_, __LINE__)(ctx); false) {} else

/**
 * @brief `nk_menu(ctx, [options,] title, {width, height}) { content }`: a menu whose content runs while it is
 * open (see nk::menu). An `else` after the block is a compile error. Two nk_menu on one line can't be nested.
 */
#define nk_menu(...) \
    if (::nk::menu NUKLEARPP_CONCAT(nk_menu_, __LINE__)(__VA_ARGS__); !NUKLEARPP_CONCAT(nk_menu_, __LINE__)) {} else
