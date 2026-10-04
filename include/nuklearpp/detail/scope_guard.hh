//
// Created by igor on 02/10/2026.
//

#pragma once

//
// Created by igor on 02/10/2026.
//

#pragma once

#include <concepts>

#include <nuklearpp/nuklear.hh>
#include <nuklearpp/context.hh>

namespace nk::detail {
    enum class end_rule {
        always,
        if_open
    };

    /// Derived scope classes must repeat [[nodiscard]]: the attribute is not inherited
    template<end_rule Always_Call_Close, auto Ender>
        requires std::invocable <decltype(Ender), nk_context*>
    class [[nodiscard]] scope_guard {
        public:
            scope_guard(const scope_guard&) = delete;
            scope_guard& operator=(const scope_guard&) = delete;

            ~scope_guard() {
                if constexpr (Always_Call_Close == end_rule::always) {
                    Ender(m_ctx.native());
                } else if (m_status) {
                    Ender(m_ctx.native());
                }
            }

            /// Rejects testing a temporary: in `if (nk::window(...))` the guard would end the scope
            /// before the body runs. Name it instead: `if (auto win = nk::window(...))`.
            explicit operator bool() && noexcept = delete;

            explicit operator bool() const & noexcept {
                return m_status;
            }

        protected:
            scope_guard(context_ref ctx, bool status)
                : m_ctx(ctx),
                  m_status(status) {
            }

            /// The context this scope belongs to, for derived scopes
            [[nodiscard]] context_ref context() const noexcept {
                return m_ctx;
            }

        private:
            context_ref m_ctx;
            const bool m_status;
    };
}
