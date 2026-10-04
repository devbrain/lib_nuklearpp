#pragma once

/**
 * @file sdl3_cursor.hh
 * @brief nkx::sdl3::system_cursors: the system cursor Nuklear asks for (I-beam over text fields, move, resize)
 */

#include <array>
#include <cstddef>

#include <SDL3/SDL.h>

#include <nuklearpp/context.hh>
#include <nuklearpp/cursor.hh>

namespace nkx::sdl3 {
    /**
     * @brief Shows the system cursor Nuklear asks for: an I-beam over text fields, a move cursor while a window is
     * dragged, a resize cursor over a resize corner, the default arrow otherwise.
     *
     * @code
     * auto cursors = std::make_unique<nkx::sdl3::system_cursors>(ctx);   // after nk_sdl_init
     * // each frame, after building the UI and before nk_sdl_render:
     * cursors->apply(ctx);
     * @endcode
     *
     * It loads placeholder cursors into the context so nkx::wanted_cursor can tell the requests apart (Nuklear never
     * draws them unless nkx::show_cursor is turned on). The context keeps pointers to them, so the object can't be
     * moved, and must outlive the context's use or be destroyed first (which unloads them).
     */
    class system_cursors {
        public:
            explicit system_cursors(context_ref ctx)
                : m_ctx(ctx) {
                for (std::size_t i = 0; i < cursor_count; ++i) {
                    load_cursor(ctx, static_cast <cursor>(i), m_placeholders[i]);
                }
            }

            ~system_cursors() {
                struct nk_style& style = m_ctx.native()->style;
                for (std::size_t i = 0; i < cursor_count; ++i) {
                    if (style.cursors[i] == &m_placeholders[i]) {
                        style.cursors[i] = nullptr;
                    }
                    if (style.cursor_active == &m_placeholders[i]) {
                        style.cursor_active = nullptr;
                    }
                    if (m_system[i] != nullptr) {
                        SDL_DestroyCursor(m_system[i]);
                    }
                }
            }

            system_cursors(const system_cursors&) = delete;
            system_cursors& operator=(const system_cursors&) = delete;

            /// Sets the system cursor for nkx::wanted_cursor (only when it changed)
            void apply(context_ref ctx) {
                const cursor wanted = wanted_cursor(ctx);
                if (m_current_set && wanted == m_current) {
                    return;
                }
                const auto i = static_cast <std::size_t>(wanted);
                if (m_system[i] == nullptr) {
                    m_system[i] = SDL_CreateSystemCursor(system_kind(wanted));
                }
                if (m_system[i] != nullptr && SDL_SetCursor(m_system[i])) {
                    m_current = wanted;
                    m_current_set = true;
                }
            }

            /// The SDL system cursor shown for `kind`
            [[nodiscard]] static constexpr SDL_SystemCursor system_kind(cursor kind) noexcept {
                switch (kind) {
                    case cursor::text: return SDL_SYSTEM_CURSOR_TEXT;
                    case cursor::move: return SDL_SYSTEM_CURSOR_MOVE;
                    case cursor::resize_vertical: return SDL_SYSTEM_CURSOR_NS_RESIZE;
                    case cursor::resize_horizontal: return SDL_SYSTEM_CURSOR_EW_RESIZE;
                    case cursor::resize_top_left_down_right: return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
                    case cursor::resize_top_right_down_left: return SDL_SYSTEM_CURSOR_NESW_RESIZE;
                    case cursor::arrow: break;
                }
                return SDL_SYSTEM_CURSOR_DEFAULT;
            }

        private:
            context_ref m_ctx;
            std::array <struct nk_cursor, cursor_count> m_placeholders{};
            std::array <SDL_Cursor*, cursor_count> m_system{};
            cursor m_current = cursor::arrow;
            bool m_current_set = false;
    };
}
