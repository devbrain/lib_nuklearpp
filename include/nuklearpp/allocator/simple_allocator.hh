//
// Created by igor on 01/10/2026.
//

#pragma once

#include <cstddef>
#include <nuklearpp/allocator/generic_allocator.hh>
#include <nuklearpp/detail/export.hh>

namespace nkx {

    /**
     * @brief Simple heap-based allocator for Nuklear using global operator new/delete.
     *
     * Supports aligned allocation and sized deallocation via global operator new/delete.
     * Can be instantiated on stack/heap, or accessed via static get_default().
     */
    class NUKLEARPP_EXPORT simple_allocator : public generic_allocator {
    public:
        simple_allocator() = default;
        ~simple_allocator() override = default;

        /**
         * @brief Access a shared/global default instance of simple_allocator.
         */
        [[nodiscard]] static simple_allocator& get_default() noexcept {
            static simple_allocator instance;
            return instance;
        }

    private:
        void* allocate(std::size_t bytes, std::size_t alignment) override;
        void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override;
    };

    using default_allocator = simple_allocator;

} // namespace nkx
