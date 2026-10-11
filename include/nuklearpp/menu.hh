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
#include <nuklearpp/geometry.hh>
#include <nuklearpp/id.hh>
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
     *         nkx_menu(ctx, {120, 200}, "File") { ... }
     *         nkx_menu(ctx, {120, 200}, "Edit") { ... }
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
        /// The menu's identity apart from its title: a title that changes ("Recent (3)") stays one menu (§32.2).
        /// Default: the title
        nkx::id id{};
    };

    namespace detail {
        /// A menu's preconditions: a debug build traps on a broken one, a release build's menu doesn't open
        /// (§31.15)
        [[nodiscard]] inline bool check_menu(context_ref ctx, struct nk_vec2 size, bool identified) {
            const bool in_panel = current_panel(ctx) != nullptr;
            const bool sized = size.x >= 0 && size.y >= 0;
            DEBUG_ENFORCE(in_panel && "nkx::menu must be used inside a window or group");
            DEBUG_ENFORCE(sized && "nkx::menu: the popup size must not be negative (0: the rule of §32.4)");
            DEBUG_ENFORCE(identified && "nkx::menu: the title (or the nkx::id) identifies the menu; it must not be empty");
            return in_panel && sized && identified;
        }

        template<typename Icon>
        concept icon = is_icon_v <Icon>;

        /// Nuklear's key for a menu identified by `name` (it hashes the identity string with NK_PANEL_MENU)
        [[nodiscard]] inline nk_hash menu_key(std::string_view name) noexcept {
            return nk_murmur_hash(name.data(), static_cast <int>(name.size()), NK_PANEL_MENU);
        }

        /// Begins a menu Nuklear identifies by its title (`begin`, which shows the title) as the menu `id` instead:
        /// the window's open menu is `id`'s, so it is the title's while Nuklear asks, then `id`'s again (§32.2)
        template<typename Begin>
        [[nodiscard]] bool begin_menu_as(context_ref ctx, nkx::id id, std::string_view title, Begin&& begin) {
            struct nk_window* win = ctx.native()->current;
            if (id.empty() || win == nullptr) {
                return std::forward <Begin>(begin)();
            }
            const nk_hash mine = menu_key(id_text(id));
            const nk_hash titled = menu_key(title);
            const auto open_menu = [&] { return win->popup.win != nullptr && win->popup.type == NK_PANEL_MENU; };
            // The open menu is this one's (then Nuklear is to see it as the title's), or another titled as this one
            // is now (then Nuklear is to see it as no menu of this title: it stays the other's)
            const bool ours = open_menu() && win->popup.name == mine;
            const bool other = !ours && titled != mine && open_menu() && win->popup.name == titled;
            const nk_hash elsewhere = titled + 1; // (any other key)
            if (ours) {
                win->popup.name = titled;
            } else if (other) {
                win->popup.name = elsewhere;
            }
            const bool open = std::forward <Begin>(begin)();
            if (open_menu() && other && win->popup.name == elsewhere) {
                win->popup.name = titled; // (back to the other's)
            } else if (open_menu() && !other && win->popup.name == titled) {
                win->popup.name = mine; // (this one's, opened or kept)
            }
            return open;
        }
    }

    /**
     * @brief A menu: a header in the next cell of the row that opens a popup when clicked.
     *
     * @code
     * nkx_menu(ctx, {120, 200}, "File") {                          // text header
     *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Open")) open(); }
     * }
     * nkx_menu(ctx, {150, 300}, nkx::symbol::triangle_down, "Tools") { ... }   // symbol left of the text
     * nkx_menu(ctx, {150, 300}, nkx::id{"tools"}, nkx::symbol::plus) { ... } // only a symbol
     * nkx_menu(ctx, {150, 300}, nkx::id{"files"}, icons.image()) { ... }    // an image works as a symbol does
     * @endcode
     *
     * - `size` is the popup's width (0: the header's) and its maximum height (0: down to its window's bottom; the
     *   popup is as tall as its content up to it, §32.4). Inside it, lay out rows as in a window: the popup is the current window there.
     *   Clicking a menu item, or outside the popup, closes it.
     * - The title (or `menu_options::id`, or the nkx::id of an icon alone) is the menu's identity: it must be unique
     *   in the window and stable between frames ("Recent (3)": give an id). A window shows one popup at a time; while one is open, other menu headers don't open.
     * - The content runs only while the menu is open; nk_menu_end runs only then.
     * - It works in any row; in an nkx::menubar it stays at the top of the window.
     */
    class [[nodiscard]] menu : public detail::scope_guard <detail::end_rule::if_open, nk_menu_end> {
        public:
            /// Text header
            template<detail::text_like Title>
            menu(context_ref ctx, const menu_options& options, nkx::size size, const Title& title)
                : scope_guard(ctx, begin_text(ctx, options, detail::to_nk_text(title).view(), size)) {
            }

            template<detail::text_like Title>
            menu(context_ref ctx, nkx::size size, const Title& title)
                : menu(ctx, menu_options{}, size, title) {
            }

            /// Icon (symbol or image) left of the title
            template<detail::icon Icon, detail::text_like Title>
            menu(context_ref ctx, const menu_options& options, nkx::size size, const Icon& icon, const Title& title)
                : scope_guard(ctx, begin_icon_text(ctx, options, icon, detail::to_nk_text(title).view(),
                                                   detail::icon_position::first, size)) {
            }

            template<detail::icon Icon, detail::text_like Title>
            menu(context_ref ctx, nkx::size size, const Icon& icon, const Title& title)
                : menu(ctx, menu_options{}, size, icon, title) {
            }

            /// Icon (symbol or image) right of the title
            template<detail::text_like Title, detail::icon Icon>
            menu(context_ref ctx, const menu_options& options, nkx::size size, const Title& title, const Icon& icon)
                : scope_guard(ctx, begin_icon_text(ctx, options, icon, detail::to_nk_text(title).view(),
                                                   detail::icon_position::last, size)) {
            }

            template<detail::text_like Title, detail::icon Icon>
            menu(context_ref ctx, nkx::size size, const Title& title, const Icon& icon)
                : menu(ctx, menu_options{}, size, title, icon) {
            }

            /// Only an icon; `id` identifies the menu and isn't shown
            template<detail::icon Icon>
            menu(context_ref ctx, nkx::size size, nkx::id id, const Icon& icon)
                : scope_guard(ctx, begin_icon(ctx, id, icon, size)) {
            }

        private:
            static bool begin_text(context_ref ctx, const menu_options& options, std::string_view title,
                                   struct nk_vec2 size) {
                DEBUG_ENFORCE(detail::align_valid(options.align) && "nkx::menu: at most one horizontal and one vertical alignment");
                if (!detail::check_menu(ctx, size, !title.empty() || !options.id.empty())) {
                    return false;
                }
                size = detail::popup_size(ctx, size);
                const auto text = detail::to_null_terminated(title); // the identity is hashed up to the terminator
                return detail::begin_menu_as(ctx, options.id, title, [&] {
                    return nk_menu_begin_text(ctx.native(), text.c_str(), detail::text_length(title),
                                              detail::resolve_align(options.align), size) != 0;
                });
            }

            template<typename Icon>
            static bool begin_icon_text(context_ref ctx, const menu_options& options, const Icon& icon,
                                        std::string_view title, detail::icon_position position, struct nk_vec2 size) {
                if (!detail::check_menu(ctx, size, !title.empty() || !options.id.empty())) {
                    return false;
                }
                size = detail::popup_size(ctx, size);
                const auto text = detail::to_null_terminated(title);
                const nk_flags side = detail::icon_side(position);
                return detail::begin_menu_as(ctx, options.id, title, [&] {
                    if constexpr (detail::is_symbol_v <Icon>) {
                        return nk_menu_begin_symbol_text(ctx.native(), text.c_str(), detail::text_length(title), side,
                                                         static_cast <nk_symbol_type>(icon), size) != 0;
                    } else {
                        return nk_menu_begin_image_text(ctx.native(), text.c_str(), detail::text_length(title), side,
                                                        icon, size) != 0;
                    }
                });
            }

            template<typename Icon>
            static bool begin_icon(context_ref ctx, nkx::id id, const Icon& icon, struct nk_vec2 size) {
                if (!detail::check_menu(ctx, size, !id.empty())) {
                    return false;
                }
                size = detail::popup_size(ctx, size);
                const std::string text = detail::id_text(id); // Nuklear identifies a menu by a string
                if constexpr (detail::is_symbol_v <Icon>) {
                    return nk_menu_begin_symbol(ctx.native(), text.c_str(), static_cast <nk_symbol_type>(icon), size) != 0;
                } else {
                    return nk_menu_begin_image(ctx.native(), text.c_str(), icon, size) != 0;
                }
            }
    };

    // =========================================================================
    // nkx::menu_item, nkx::close_menu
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
            return button_result{clicked, state.hovered, state.active, state.entered, state.exited, state.bounds};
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
    inline void close_menu(context_ref ctx) {
        [[maybe_unused]] const nk_window* current = ctx.native()->current;
        DEBUG_ENFORCE(current != nullptr && current->layout != nullptr && current->parent != nullptr &&
                      (static_cast <int>(current->layout->type) & static_cast <int>(NK_PANEL_SET_POPUP)) != 0 &&
                      "nkx::close_menu must be called inside an open menu");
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
 *         nkx_menu(ctx, {120, 200}, "File") { ... }
 *         nkx_menu(ctx, {120, 200}, "Edit") { ... }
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
 * Forms (`size` = {width, max_height} of the popup, first: geometry before text, §29.4; the title is the menu's
 * identity, unique in the window):
 * - `nkx_menu(ctx, size, title)`
 * - `nkx_menu(ctx, options, size, title)`   nkx::menu_options{.align = ...} for the header text
 * - `nkx_menu(ctx, size, icon, title)`      an icon (nkx::symbol or nk_image) left of the title
 * - `nkx_menu(ctx, size, title, icon)`      the icon right of the title
 * - `nkx_menu(ctx, size, nkx::id{"id"}, icon)`   only an icon; the id identifies the menu
 *
 * Inside, lay out rows; clicking an nkx::menu_item closes the menu, nkx::close_menu closes it from code.
 * @code
 * nkx_menu(ctx, {120, 200}, "File") {
 *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Open")) open(); }
 * }
 * @endcode
 * @see nkx::menu, nkx_menubar
 */
#define nkx_menu(...) \
    NKX_SCOPE_IF_OPEN(::nkx::menu, nkx_menu_, __VA_ARGS__)
