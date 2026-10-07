//
// Created by igor on 01/10/2026.
//

#pragma once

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
            /// @param ctx Initialized context; must be non-null and outlive this handle. Implicit: a raw Nuklear
            /// program passes its context to the wrapper's functions as it is (`nkx::button(ctx, "OK")`, §25.4)
            constexpr context_ref(nk_context* ctx) noexcept // NOLINT(google-explicit-constructor)
                : m_ctx(ctx) {
                if (!std::is_constant_evaluated()) { // DEBUG_ENFORCE isn't usable in constant expressions
                    DEBUG_ENFORCE(ctx != nullptr && "nkx::context_ref: null context");
                }
            }

            context_ref(std::nullptr_t) = delete; ///< a null context is never one

            /// From a context object (on the stack, a member, ...)
            constexpr context_ref(nk_context& ctx) noexcept // NOLINT(google-explicit-constructor)
                : m_ctx(&ctx) {
            }

            [[nodiscard]] constexpr nk_context* native() const noexcept { return m_ctx; }

            /// Nuklear's fields, as through the pointer: `ctx->style`, `ctx->input`
            [[nodiscard]] constexpr nk_context* operator->() const noexcept { return m_ctx; }
            constexpr operator nk_context*() const noexcept { return m_ctx; }

            friend constexpr bool operator==(context_ref, context_ref) noexcept = default;
            /// Against a raw context (each converts to the other: this picks one)
            friend constexpr bool operator==(context_ref a, const nk_context* b) noexcept { return a.m_ctx == b; }
            friend constexpr bool operator==(context_ref a, nk_context* b) noexcept { return a.m_ctx == b; }

        private:
            nk_context* m_ctx;
    };
}
