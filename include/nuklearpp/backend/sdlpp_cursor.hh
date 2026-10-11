#pragma once

/**
 * @file sdlpp_cursor.hh
 * @brief nkx::sdlpp::system_cursors: shows the system cursor Nuklear asks for (I-beam over text fields, move,
 * resize).
 */

#include <array>
#include <cstddef>
#include <optional>

#include <nuklearpp/context.hh>
#include <nuklearpp/cursor.hh>

#include <sdlpp/input/mouse.hh>

namespace nkx::sdlpp {
    /**
     * @brief Shows the system cursor Nuklear asks for: an I-beam over text fields, a move cursor while a window is
     * dragged, a resize cursor over a resize corner, the default arrow otherwise.
     *
     * @code
     * nkx::sdlpp::system_cursors cursors(ui->ref());   // after the context is made
     * // each frame, after building the UI and before render():
     * cursors.apply();
     * @endcode
     *
     * It loads placeholder cursors into the context so nkx::wanted_cursor can tell the requests apart (Nuklear never
     * draws them unless nkx::set_cursor_visible is turned on). The context keeps pointers to them, so the object can't
     * be copied or moved, and it must be destroyed before the context: its destructor unloads them.
     */
    class system_cursors {
        public:
            /// Loads placeholder cursors for every nkx::cursor kind into `ctx`, replacing any loaded before.
            explicit system_cursors(context_ref ctx)
                : m_ctx(ctx) {
                for (std::size_t i = 0; i < cursor_count; ++i) {
                    load_cursor(ctx, static_cast <cursor>(i), m_placeholders[i]);
                }
            }

            /// Unloads the placeholders from the context (cursors loaded by others since are left alone).
            ~system_cursors() {
                struct nk_style& style = m_ctx->style;
                for (std::size_t i = 0; i < cursor_count; ++i) {
                    if (style.cursors[i] == &m_placeholders[i]) {
                        style.cursors[i] = nullptr;
                    }
                    if (style.cursor_active == &m_placeholders[i]) {
                        style.cursor_active = nullptr;
                    }
                }
            }

            system_cursors(const system_cursors&) = delete;
            system_cursors& operator=(const system_cursors&) = delete;

            /// Sets the system cursor matching nkx::wanted_cursor of the context it was made for. Call it after
            /// building the UI, before rendering; it does nothing while the wanted cursor is unchanged. System
            /// cursors are created on first use; if one can't be created or set, the shown cursor stays as it was.
            void apply() {
                const cursor wanted = wanted_cursor(m_ctx);
                if (m_current && *m_current == wanted) {
                    return;
                }
                auto& slot = m_system[static_cast <std::size_t>(wanted)];
                if (!slot) {
                    if (auto made = ::sdlpp::cursor::create_system(system_kind(wanted))) {
                        slot.emplace(std::move(*made));
                    }
                }
                if (slot && slot->set()) {
                    m_current = wanted;
                }
            }

            /// Returns the lib_sdlpp system cursor shown for `kind` (the default cursor for arrow).
            [[nodiscard]] static constexpr ::sdlpp::system_cursor system_kind(cursor kind) noexcept {
                switch (kind) {
                    case cursor::text: return ::sdlpp::system_cursor::text;
                    case cursor::move: return ::sdlpp::system_cursor::move;
                    case cursor::resize_vertical: return ::sdlpp::system_cursor::ns_resize;
                    case cursor::resize_horizontal: return ::sdlpp::system_cursor::ew_resize;
                    case cursor::resize_top_left_down_right: return ::sdlpp::system_cursor::nwse_resize;
                    case cursor::resize_top_right_down_left: return ::sdlpp::system_cursor::nesw_resize;
                    case cursor::arrow: break;
                }
                return ::sdlpp::system_cursor::default_cursor;
            }

        private:
            context_ref m_ctx;
            std::array <struct nk_cursor, cursor_count> m_placeholders{};
            std::array <std::optional <::sdlpp::cursor>, cursor_count> m_system{};
            std::optional <cursor> m_current;
    };
}
