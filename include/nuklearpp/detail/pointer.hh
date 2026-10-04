#pragma once

/**
 * @file pointer.hh
 * @brief Smart pointer utilities for Nuklear resources
 */

#include <memory>

namespace nk {
    template<typename T, auto DestroyFunc>
    struct nuklear_deleter {
        void operator()(T* ptr) const noexcept {
            if (ptr) {
                DestroyFunc(ptr);
            }
        }
    };

    template<typename T, auto DestroyFunc>
    using pointer = std::unique_ptr<T, nuklear_deleter<T, DestroyFunc>>;
} // namespace nk
