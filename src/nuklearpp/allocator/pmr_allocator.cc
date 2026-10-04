//
// Created by igor on 01/10/2026.
//

#include <nuklearpp/allocator/pmr_allocator.hh>

namespace nkx {
    pmr_allocator::pmr_allocator(std::pmr::memory_resource* resource)
        : m_resource(resource) {
    }

    std::pmr::memory_resource* pmr_allocator::resource() noexcept {
        return m_resource;
    }

    const std::pmr::memory_resource* pmr_allocator::resource() const noexcept {
        return m_resource;
    }

    void* pmr_allocator::allocate(std::size_t bytes, std::size_t alignment) {
        if (!m_resource) {
            return nullptr;
        }
        return m_resource->allocate(bytes, alignment);
    }

    void pmr_allocator::deallocate(void* ptr, std::size_t bytes, std::size_t alignment) {
        if (m_resource) {
            m_resource->deallocate(ptr, bytes, alignment);
        }
    }
}
