//
// Created by igor on 01/10/2026.
//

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

        // (`old` is a hint only: when Nuklear grows a buffer it copies the old block and frees it itself, as with its
        // own nk_malloc, which ignores it too)
        void* cbk_alloc(nk_handle handle, void*, nk_size size) noexcept {
            auto* self = static_cast <generic_allocator*>(handle.ptr);
            if (!self || size == 0) return nullptr; // (allocate() never gets 0)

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
            return header + 1; // (just past the header)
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
