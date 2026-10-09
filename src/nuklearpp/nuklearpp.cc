/**
 * @file nuklearpp.cc
 * @brief Core library implementation for nuklearpp
 */

#include <nuklearpp/nuklearpp.hh>

namespace nkx {
    std::string_view version() noexcept {
        return NUKLEARPP_VERSION; // (CMake's PROJECT_VERSION)
    }
} // namespace nuklearpp
