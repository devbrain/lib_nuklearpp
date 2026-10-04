#pragma once

/**
 * @file nuklearpp.hh
 * @brief Main umbrella header for nuklearpp C++20 library (independent of any renderer)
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



namespace nkx {

    /**
     * @brief Get nuklearpp wrapper library version string
     */
    [[nodiscard]] NUKLEARPP_EXPORT std::string_view version() noexcept;

} // namespace nkx


