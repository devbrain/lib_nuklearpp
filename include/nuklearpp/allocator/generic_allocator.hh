//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file generic_allocator.hh
 * @brief nkx::generic_allocator, the base for giving Nuklear a C++ memory allocator.
 *
 * Nuklear functions that allocate (nk_init, nk_buffer_init, nk_font_atlas_init, ...) take an nk_allocator: a pair
 * of C callbacks and a user pointer. A class derived from generic_allocator implements two virtual functions,
 * allocate() and deallocate(), and converts implicitly to the `nk_allocator*` those functions expect.
 *
 * @code
 * nkx::simple_allocator alloc;
 * struct nk_buffer buf;
 * nk_buffer_init(&buf, alloc, 4096);
 * @endcode
 */

#include <cstddef>

#include <nuklearpp/detail/export.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx {
    /**
     * @brief Base class adapting a C++ allocator to Nuklear's nk_allocator.
     *
     * The nk_allocator it holds points back to this object, so the object is neither copyable nor movable, and it must
     * outlive every Nuklear structure that was given it. Nuklear's requests are served through allocate() and
     * deallocate(): each block carries a hidden header recording its size (Nuklear's free callback doesn't give one),
     * so the derived class sees slightly larger sizes than Nuklear asked for, always with the alignment of
     * std::max_align_t. Nuklear grows a buffer by asking for a new block, then copies the old contents and frees the
     * old block itself: the old block its request names is a hint, which this class ignores, as Nuklear's own
     * allocator does.
     * Exceptions thrown by allocate() and deallocate() are caught; a failed allocation reports null to Nuklear.
     */
    class NUKLEARPP_EXPORT generic_allocator {
        public:
            /// Sets up the nk_allocator to call this object's allocate() and deallocate().
            generic_allocator();
            /// Virtual, as for any base class.
            virtual ~generic_allocator();

            // Non-copyable and non-movable: the nk_allocator holds this object's address.
            generic_allocator(const generic_allocator&) = delete;
            generic_allocator& operator=(const generic_allocator&) = delete;
            generic_allocator(generic_allocator&&) = delete;
            generic_allocator& operator=(generic_allocator&&) = delete;

            /**
             * @brief Allocates a block.
             * @param bytes     The size of the block in bytes (never 0).
             * @param alignment The required alignment in bytes (a power of two).
             * @return The block, or null on failure (throwing is also allowed and treated as failure).
             */
            virtual void* allocate(std::size_t bytes, std::size_t alignment) = 0;
            /**
             * @brief Frees a block returned by allocate().
             * @param ptr       The block (never null).
             * @param bytes     The size it was allocated with.
             * @param alignment The alignment it was allocated with.
             */
            virtual void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) = 0;

            /// Returns the nk_allocator to pass to Nuklear; it stays valid as long as this object lives.
            [[nodiscard]] nk_allocator* get() noexcept;
            /// Returns the nk_allocator to pass to Nuklear; it stays valid as long as this object lives.
            [[nodiscard]] const nk_allocator* get() const noexcept;

            /// Same as get(), so the object can be passed where Nuklear expects an `nk_allocator*`.
            operator nk_allocator*() noexcept { return get(); }
            /// Same as get(), for a const object.
            operator const nk_allocator*() const noexcept { return get(); }
        private:
            nk_allocator m_allocator;
    };
}
