//
// Created by igor on 02/10/2026.
//

#pragma once

/**
 * @file scope_guard.hh
 * @brief The base class of nuklearpp's RAII scopes (windows, groups, trees, menus, ...).
 *
 * A scope pairs a Nuklear `nk_*_begin` call made by the derived class's constructor with the matching `nk_*_end`
 * call made by this base's destructor. Some scopes must always be ended; others only when the begin call reported
 * that the scope opened.
 */

#include <concepts>

#include <nuklearpp/nuklear.hh>
#include <nuklearpp/context.hh>

namespace nkx::detail {
    /// Escape was pressed this frame: the backends send it as Nuklear's NK_KEY_TEXT_RESET_MODE (the key that also
    /// leaves a text field's insert mode). A press and release within one frame count too.
    [[nodiscard]] inline bool escape_pressed(const nk_context* ctx) noexcept {
        const struct nk_key& k = ctx->input.keyboard.keys[NK_KEY_TEXT_RESET_MODE];
        return k.clicked != 0 && (k.down || k.clicked > 1);
    }

    /// The popups' enders: Escape closes the open popup (menu, context menu, combo box), as on a click outside it
    inline void end_menu(nk_context* ctx) {
        if (escape_pressed(ctx)) {
            nk_menu_close(ctx);
        }
        nk_menu_end(ctx);
    }
    inline void end_contextual(nk_context* ctx) {
        if (escape_pressed(ctx)) {
            nk_contextual_close(ctx);
        }
        nk_contextual_end(ctx);
    }
    inline void end_combo(nk_context* ctx) {
        if (escape_pressed(ctx)) {
            nk_combo_close(ctx);
        }
        nk_combo_end(ctx);
    }

    /// When a scope_guard calls its ender.
    enum class end_rule {
        always, ///< The ender runs in every case (Nuklear requires the end call even if the begin failed).
        if_open ///< The ender runs only if the scope opened.
    };

    /// Base of the RAII scopes: calls `Ender(ctx)` on destruction, always or only if the scope opened.
    /// Derived scope classes must repeat [[nodiscard]]: the attribute is not inherited.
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

            /// Rejects testing a temporary: in `if (nkx::window(...))` the guard would end the scope
            /// before the body runs. Name it instead: `if (auto win = nkx::window(...))`.
            explicit operator bool() && noexcept = delete;

            /// True if the scope opened (the begin call succeeded).
            explicit operator bool() const & noexcept {
                return m_status;
            }

        protected:
            /// Takes the context and whether the derived constructor's begin call opened the scope.
            scope_guard(context_ref ctx, bool status)
                : m_ctx(ctx),
                  m_status(status) {
            }

            /// The context this scope belongs to, for derived scopes.
            [[nodiscard]] context_ref context() const noexcept {
                return m_ctx;
            }

        private:
            context_ref m_ctx;
            const bool m_status;
    };
}
