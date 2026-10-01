#pragma once

/**
 * @file nuklearpp.hh
 * @brief Main umbrella header for nuklearpp C++20 library (independent of SDL3)
 */

#include <nuklearpp/detail/compiler.hh>
#include <nuklearpp/detail/export.hh>
#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/detail/pointer.hh>
#include <nuklearpp/detail/type_utils.hh>
#include <nuklearpp/nuklear.hh>

#include <string_view>

namespace nuklearpp {

    /**
     * @brief Get nuklearpp wrapper library version string
     */
    [[nodiscard]] NUKLEARPP_EXPORT std::string_view version() noexcept;

} // namespace nuklearpp

namespace nk = nuklearpp;
