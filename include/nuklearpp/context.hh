//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file context.hh
 * @brief nkx::context_ref, the handle to a Nuklear context that every nuklearpp function takes.
 *
 * The wrapper never owns a context: the application (or a backend such as nkx::sdlpp::context) creates and frees
 * the nk_context, and passes it to the wrapper's functions, where it converts to an nkx::context_ref implicitly.
 *
 * @code
 * nk_context* ctx = backend.native();
 * nkx_window(ctx, "Demo", {10, 10, 200, 100}, nkx::window_flags::title) {
 *     nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, "OK"); }
 *     nk_label(ctx, "raw Nuklear call", NK_TEXT_LEFT);   // works with the same context
 * }
 * @endcode
 */

#include <cstddef>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx {
    /**
     * @brief Non-owning handle to an initialized nk_context.
     *
     * Works with a context of any origin (stack, heap, malloc, or owned by a backend such as nkx::sdlpp::context).
     * Never frees anything: the owner initializes the context, keeps it alive while handles exist,
     * and calls nk_free. Copies refer to the same context, like a pointer.
     *
     * Converts implicitly to nk_context*, so raw Nuklear calls keep working while the API is wrapped gradually.
     */
    class context_ref {
        public:
            /**
             * @brief Wraps a pointer to an initialized context.
             *
             * Implicit, so a program written against raw Nuklear passes its context to the wrapper's functions as
             * it is: `nkx::button(ctx, "OK")`.
             *
             * @param ctx The context; it must be initialized (nk_init*) and outlive this handle.
             * @pre `ctx` is not null (checked by DEBUG_ENFORCE in a debug build, except in constant evaluation).
             */
            constexpr context_ref(nk_context* ctx) noexcept // NOLINT(google-explicit-constructor)
                : m_ctx(ctx) {
                if (!std::is_constant_evaluated()) { // DEBUG_ENFORCE isn't usable in constant expressions
                    DEBUG_ENFORCE(ctx != nullptr && "nkx::context_ref: null context");
                }
            }

            context_ref(std::nullptr_t) = delete; ///< Deleted: a literal null pointer is never a context.

            /// Wraps a context object (on the stack, a member, ...); the object must outlive this handle.
            constexpr context_ref(nk_context& ctx) noexcept // NOLINT(google-explicit-constructor)
                : m_ctx(&ctx) {
            }

            /// Returns the wrapped context, for raw Nuklear calls; never null.
            [[nodiscard]] constexpr nk_context* native() const noexcept { return m_ctx; }

            /// Accesses Nuklear's fields as through the pointer: `ctx->style`, `ctx->input`.
            [[nodiscard]] constexpr nk_context* operator->() const noexcept { return m_ctx; }
            /// Converts to the raw pointer implicitly, so a context_ref can be passed to `nk_*` functions directly.
            constexpr operator nk_context*() const noexcept { return m_ctx; }

            /// True if both handles refer to the same context.
            friend constexpr bool operator==(context_ref, context_ref) noexcept = default;
            /// True if the handle refers to `b`. (Without these overloads the comparison with a raw pointer would be
            /// ambiguous, since each type converts to the other.)
            friend constexpr bool operator==(context_ref a, const nk_context* b) noexcept { return a.m_ctx == b; }
            /// As above, for a non-const pointer.
            friend constexpr bool operator==(context_ref a, nk_context* b) noexcept { return a.m_ctx == b; }

        private:
            nk_context* m_ctx;
    };
}
