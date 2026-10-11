#pragma once

/**
 * @file nuklearpp.hh
 * @brief The umbrella header of the nuklearpp core: includes the whole C++20 wrapper over Nuklear (independent of any
 * renderer backend).
 *
 * Including it gives Nuklear's C API (configured as nuklear.hh describes) together with the wrapper: windows, rows
 * and the other layout scopes, labels, buttons, toggles, value widgets, text editing, trees, menus, popups, combos,
 * charts, images, styles and themes, input and cursor helpers, fonts and the canvas. The toolkit (nkx::ui) and the
 * renderer backends have headers of their own.
 *
 * @code
 * #include <nuklearpp/nuklearpp.hh>
 *
 * void draw(nkx::context_ref ctx, App& app) {
 *     nkx_window(ctx, "Settings", {50, 50, 360, 300}, nkx::window_flags::title | nkx::window_flags::movable) {
 *         nkx_row(ctx, 25, nkx::px(80), nkx::fill) {
 *             nkx::label(ctx, "Volume");
 *             nkx::slider(ctx, app.volume, 0, 100, 1);
 *         }
 *     }
 * }
 * @endcode
 */

#include <string_view>

#include <nuklearpp/detail/export.hh>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/tree.hh>
#include <nuklearpp/menu.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/chart.hh>
#include <nuklearpp/color_picker.hh>
#include <nuklearpp/rule.hh>
#include <nuklearpp/theme.hh>
#include <nuklearpp/image.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/cursor.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/canvas.hh>



/**
 * @brief The nuklearpp wrapper: C++20 types, RAII scopes and widget functions over Nuklear's C API.
 *
 * Every function takes an nkx::context_ref (an nk_context* converts to it), so raw `nk_*` calls and the wrapper mix
 * freely. Scopes (windows, rows, groups, trees, menus, popups, combos) are classes that end themselves; each has a
 * block macro of the same name with an `nkx_` prefix (nkx::row and nkx_row). Results are small structs that test as
 * their event (a button's click, a slider's change) and also report hover state and the widget's bounds.
 *
 * In a debug build, misuse (a widget outside any window, a row that overflows, an invalid range) traps with a
 * message; in a release build the misused call does nothing and returns its empty result.
 */
namespace nkx {

    /**
     * @brief Returns the version of the nuklearpp library, as set by its CMake project (for example "1.2.0").
     *
     * The string is a static constant: the view stays valid for the whole program.
     */
    [[nodiscard]] NUKLEARPP_EXPORT std::string_view version() noexcept;

} // namespace nkx


