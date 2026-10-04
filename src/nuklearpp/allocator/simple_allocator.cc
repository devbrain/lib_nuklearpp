//
// Created by igor on 01/10/2026.
//

#include <nuklearpp/allocator/simple_allocator.hh>
#include <new>

namespace nkx {

    void* simple_allocator::allocate(std::size_t bytes, std::size_t alignment) {
        return ::operator new(bytes, std::align_val_t{alignment}, std::nothrow);
    }

    void simple_allocator::deallocate(void* ptr, std::size_t bytes, std::size_t alignment) {
        ::operator delete(ptr, bytes, std::align_val_t{alignment});
    }

} // namespace nkx
