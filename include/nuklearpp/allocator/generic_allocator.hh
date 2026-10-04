//
// Created by igor on 01/10/2026.
//

#pragma once

#include <cstddef>

#include <nuklearpp/detail/export.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx {
    class NUKLEARPP_EXPORT generic_allocator {
        public:
            generic_allocator();
            virtual ~generic_allocator();

            // Non-copyable, non-movable to protect nk_handle_ptr(this)
            generic_allocator(const generic_allocator&) = delete;
            generic_allocator& operator=(const generic_allocator&) = delete;
            generic_allocator(generic_allocator&&) = delete;
            generic_allocator& operator=(generic_allocator&&) = delete;

            virtual void* allocate(std::size_t bytes, std::size_t alignment) = 0;
            virtual void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) = 0;

            [[nodiscard]] nk_allocator* get() noexcept;
            [[nodiscard]] const nk_allocator* get() const noexcept;

            operator nk_allocator*() noexcept { return get(); }
            operator const nk_allocator*() const noexcept { return get(); }
        private:
            nk_allocator m_allocator;
    };
}
