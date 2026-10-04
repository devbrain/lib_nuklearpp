//
// Created by igor on 01/10/2026.
//

#pragma once

#include <cstddef>
#include <memory_resource>

#include <nuklearpp/allocator/generic_allocator.hh>
#include <nuklearpp/detail/export.hh>

namespace nkx {
    class NUKLEARPP_EXPORT pmr_allocator : public generic_allocator {
        public:
            explicit pmr_allocator(std::pmr::memory_resource* resource = std::pmr::get_default_resource());

            std::pmr::memory_resource* resource() noexcept;
            [[nodiscard]] const std::pmr::memory_resource* resource() const noexcept;
        private:
            void* allocate(std::size_t bytes, std::size_t alignment) override;
            void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override;
        private:
            std::pmr::memory_resource* m_resource;
    };
}