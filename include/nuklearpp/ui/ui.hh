#pragma once

/**
 * @file ui.hh
 * @brief The nkx toolkit: every toolkit header in one include. Link nuklearpp_ui.
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/dialog.hh>
#include <nuklearpp/ui/file_selector.hh>
#include <nuklearpp/ui/icon_view.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/mdi.hh>
#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/popup.hh>
#include <nuklearpp/ui/property_grid.hh>
#include <nuklearpp/ui/scrollbar.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/theme.hh>
#include <nuklearpp/ui/tree.hh>
#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

/**
 * @namespace nkx::ui
 * @brief The toolkit: application widgets on top of the core wrapper (namespace nkx).
 *
 * Where the core wraps Nuklear's widgets one to one, the toolkit adds what applications build on Nuklear by hand:
 * menus and context menus drawn above every window, modal dialogs and message boxes, application popups, a keyboard
 * focus with Tab, mnemonics and shortcuts, lists, trees, property grids and icon views with kept state, framed
 * windows with their own frame painters, MDI areas, and a file selector. Its look comes from painters (one per kind
 * of widget) and a theme of overrides, so an engine can draw Windows 3.1, Windows 95 or a game's own look.
 *
 * Everything goes through an nkx::ui::context, one per nk_context, passed explicitly; it converts to the core's
 * context_ref, so core widgets and macros take it too. A frame is bracketed by nkx_ui_frame. Stateful widgets take
 * their state two ways: kept by the toolkit under a name (`*_state_of(ui, name)`), or the caller's own object, so it
 * can be saved, shared or inspected. Events of stateful widgets are fields of their state, set while they are
 * built; stateless calls return theirs.
 *
 * @code
 * nkx::ui::context ui(ctx);
 * // every frame, after nk_input_end:
 * nkx_ui_frame(ui) {
 *     nkx_ui_window(ui, "Editor", editor, {.menu_bar = true, .sizable = true}) {
 *         nkx_ui_menubar(ui) {
 *             nkx_ui_menu(ui, "&File") {
 *                 if (nkx::ui::menu_item(ui, "&Open...")) files_open = true;
 *             }
 *         }
 *     }
 *     if (auto path = nkx::ui::file_selector(ui, "open", files_open)) load(*path);
 * }
 * @endcode
 */
