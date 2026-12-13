#pragma once

/**
 * @file callback_failure.hh
 * @brief An exception thrown in a callback that Nuklear's C code calls (the clipboard's), kept until the wrapper's
 * call into Nuklear has returned: an exception may not cross Nuklear's C.
 *
 * The callback catches what it throws and keeps it (keep_callback_failure); the wrapper call that reached Nuklear
 * throws it once its own state is back in order (rethrow_callback_failure). The slot is per thread, and lives in the
 * library, so the code a shared object inlines finds the same one.
 */

#include <nuklearpp/detail/export.hh>

namespace nkx::detail {
    /**
     * @brief Keeps the exception being handled, unless this thread keeps one already: the first is what went wrong,
     * the others follow from it. Call it in a catch block.
     */
    NUKLEARPP_EXPORT void keep_callback_failure() noexcept;

    /// A callback kept an exception on this thread (rethrow_callback_failure hasn't thrown it yet).
    [[nodiscard]] NUKLEARPP_EXPORT bool callback_failed() noexcept;

    /// Throws, once, what a callback kept on this thread; does nothing if none.
    NUKLEARPP_EXPORT void rethrow_callback_failure();
}
