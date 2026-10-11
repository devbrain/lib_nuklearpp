//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file simple_allocator.hh
 * @brief nkx::simple_allocator: Nuklear's memory from the global operator new and delete.
 */

#include <cstddef>
#include <nuklearpp/allocator/generic_allocator.hh>
#include <nuklearpp/detail/export.hh>

namespace nkx {

    /**
     * @brief An nk_allocator that takes its memory from the global operator new and delete.
     *
     * Allocates with the aligned, non-throwing operator new and frees with the sized, aligned operator delete. Create
     * one wherever it outlives its users, or use the shared instance from get_default().
     */
    class NUKLEARPP_EXPORT simple_allocator : public generic_allocator {
    public:
        /// Creates an allocator.
        simple_allocator() = default;
        /// Destroys the allocator; Nuklear structures given it must be gone by then.
        ~simple_allocator() override = default;

        /**
         * @brief Returns a shared instance, created on first use and living until the program exits.
         */
        [[nodiscard]] static simple_allocator& get_default() noexcept {
            static simple_allocator instance;
            return instance;
        }

    private:
        void* allocate(std::size_t bytes, std::size_t alignment) override;
        void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override;
    };

    /// The default allocator type: simple_allocator.
    using default_allocator = simple_allocator;

} // namespace nkx
