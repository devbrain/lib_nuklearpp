//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file pmr_allocator.hh
 * @brief nkx::pmr_allocator: Nuklear's memory from a std::pmr::memory_resource.
 */

#include <cstddef>
#include <memory_resource>

#include <nuklearpp/allocator/generic_allocator.hh>
#include <nuklearpp/detail/export.hh>

namespace nkx {
    /**
     * @brief An nk_allocator that takes its memory from a std::pmr::memory_resource (an arena, a pool, a tracking
     * resource).
     *
     * @code
     * std::pmr::monotonic_buffer_resource arena(1 << 20);
     * nkx::pmr_allocator alloc(&arena);
     * nk_font_atlas_init(&atlas, alloc);
     * @endcode
     */
    class NUKLEARPP_EXPORT pmr_allocator : public generic_allocator {
        public:
            /**
             * @brief Uses `resource` for every allocation.
             * @param resource The memory resource, which must outlive this object; std::pmr::get_default_resource() by
             *                 default. With a null resource every allocation fails.
             */
            explicit pmr_allocator(std::pmr::memory_resource* resource = std::pmr::get_default_resource());

            /// Returns the memory resource.
            std::pmr::memory_resource* resource() noexcept;
            /// Returns the memory resource.
            [[nodiscard]] const std::pmr::memory_resource* resource() const noexcept;
        private:
            void* allocate(std::size_t bytes, std::size_t alignment) override;
            void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override;
        private:
            std::pmr::memory_resource* m_resource;
    };
}