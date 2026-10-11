//
// Created by igor on 04/10/2026.
//

#pragma once

#include <cstddef>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>

namespace nkx {
    /// The mouse cursors Nuklear knows (nk_style_cursor)
    enum class cursor {
        arrow = NK_CURSOR_ARROW,
        text = NK_CURSOR_TEXT,                     ///< over a text field
        move = NK_CURSOR_MOVE,                     ///< while a window is dragged by its header
        resize_vertical = NK_CURSOR_RESIZE_VERTICAL,
        resize_horizontal = NK_CURSOR_RESIZE_HORIZONTAL,
        resize_top_left_down_right = NK_CURSOR_RESIZE_TOP_LEFT_DOWN_RIGHT,
        resize_top_right_down_left = NK_CURSOR_RESIZE_TOP_RIGHT_DOWN_LEFT ///< over a window's resize corner
    };

    inline constexpr std::size_t cursor_count = NK_CURSOR_COUNT;

    /**
     * @brief Gives Nuklear an image for `kind` (nk_cursor: image, size, hotspot offset), to draw it itself when
     * nkx::set_cursor_visible is on, and to report it with nkx::wanted_cursor.
     *
     * Nuklear keeps a pointer: `image` must stay alive (and in place) while the context uses it. Themes and
     * nkx::set_style_colors leave loaded cursors in place.
     */
    inline void load_cursor(context_ref ctx, cursor kind, const struct nk_cursor& image) {
        nk_style_load_cursor(ctx.native(), static_cast <nk_style_cursor>(kind), &image);
    }
    /// Not a temporary: Nuklear keeps its address (§31.13)
    void load_cursor(context_ref ctx, cursor kind, const struct nk_cursor&& image) = delete;

    /// Nuklear draws the cursor itself (on top of everything) from the loaded images; hide the system cursor then
    inline void set_cursor_visible(context_ref ctx, bool visible) {
        if (visible) {
            nk_style_show_cursor(ctx.native());
        } else {
            nk_style_hide_cursor(ctx.native());
        }
    }

    /**
     * @brief The cursor Nuklear asks for in the frame built so far: text over a text field, move while a window is
     * dragged, resize over a resize corner, else arrow. Ask after building the UI, before rendering.
     *
     * Nuklear records the request as a pointer to a loaded cursor, so this needs a distinct cursor loaded for each
     * kind (nkx::load_cursor); without them every request reads as arrow. The sdlpp backend's nkx::sdlpp::system_cursors
     * loads placeholders for this and sets the matching system cursor.
     */
    [[nodiscard]] inline cursor wanted_cursor(context_ref ctx) {
        const struct nk_style& style = ctx.native()->style;
        for (std::size_t i = 0; i < cursor_count; ++i) {
            if (style.cursors[i] != nullptr && style.cursors[i] == style.cursor_active) {
                return static_cast <cursor>(i);
            }
        }
        return cursor::arrow;
    }
}
