/**
 * @file callback_failure.cc
 * @brief The exception a callback inside Nuklear kept (nkx::detail::keep_callback_failure)
 */

#include <nuklearpp/detail/callback_failure.hh>

#include <exception>
#include <utility>

namespace nkx::detail {
    namespace {
        thread_local std::exception_ptr t_failure;
    }

    void keep_callback_failure() noexcept {
        if (!t_failure) {
            t_failure = std::current_exception();
        }
    }

    bool callback_failed() noexcept {
        return static_cast <bool>(t_failure);
    }

    void rethrow_callback_failure() {
        if (t_failure) {
            std::rethrow_exception(std::exchange(t_failure, nullptr));
        }
    }
}
