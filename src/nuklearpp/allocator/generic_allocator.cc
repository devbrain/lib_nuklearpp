//
// Created by igor on 01/10/2026.
//

#include <cstring>
#include <algorithm>
#include <nuklearpp/allocator/generic_allocator.hh>

namespace nkx {
    namespace {
        // Hidden header to track allocation size, strictly aligned
        struct alignas(std::max_align_t) Header {
            std::size_t size;
        };

        // Ensure header size maintains alignment invariant
        static_assert(sizeof(Header) % alignof(std::max_align_t) == 0,
                      "Header size must be a multiple of max_align_t");
        static_assert(alignof(Header) == alignof(std::max_align_t),
                      "Header alignment must match max_align_t");

        void cbk_free(nk_handle handle, void* ptr) noexcept {
            if (!ptr) return;

            auto* self = static_cast <generic_allocator*>(handle.ptr);
            if (!self) return;
            // Step backwards in memory to find our header
            auto* header = static_cast <Header*>(ptr) - 1;

            const std::size_t total_size = header->size + sizeof(Header);
            try {
                self->deallocate(header, total_size, alignof(Header));
            } catch (...) {
            }
        }

        void* cbk_alloc(nk_handle handle, void* old_ptr, nk_size size) noexcept {
            auto* self = static_cast <generic_allocator*>(handle.ptr);
            if (!self) return nullptr;
            // Nuklear uses alloc with size == 0 as a free operation
            if (size == 0) {
                cbk_free(handle, old_ptr);
                return nullptr;
            }

            // Allocate block large enough for our header + requested size
            std::size_t total_size = size + sizeof(Header);
            void* new_block = nullptr;

            try {
                new_block = self->allocate(total_size, alignof(Header));
            } catch (...) {
                return nullptr;
            }

            if (!new_block) {
                return nullptr;
            }

            auto* header = static_cast <Header*>(new_block);
            header->size = size;

            void* new_user_ptr = header + 1; // Point just past the header

            // If old_ptr is valid, this is a realloc operation
            if (old_ptr) {
                auto* old_header = static_cast <Header*>(old_ptr) - 1;
                std::size_t copy_size = std::min(old_header->size, static_cast <std::size_t>(size));
                std::memcpy(new_user_ptr, old_ptr, copy_size);

                // Free the old block
                cbk_free(handle, old_ptr);
            }
            return new_user_ptr;
        }
    }

    generic_allocator::generic_allocator()
        : m_allocator{} {
        m_allocator.userdata = nk_handle_ptr(this);
        m_allocator.alloc = &cbk_alloc;
        m_allocator.free = &cbk_free;
    }

    generic_allocator::~generic_allocator() = default;

    nk_allocator* generic_allocator::get() noexcept {
        return &m_allocator;
    }

    const nk_allocator* generic_allocator::get() const noexcept {
        return &m_allocator;
    }
}
