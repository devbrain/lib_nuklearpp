//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file cursor.hh
 * @brief The mouse cursor: which one Nuklear wants, and drawing it through Nuklear.
 *
 * Nuklear tracks which cursor the UI asks for (a text beam over a text field, a move cursor while a window is dragged,
 * a resize cursor over a resize corner) only as a pointer to a cursor image loaded with nkx::load_cursor. A backend
 * either lets Nuklear draw the loaded images itself (nkx::set_cursor_visible) or reads nkx::wanted_cursor after
 * building the UI and sets the matching system cursor. The sdlpp backend's nkx::sdlpp::system_cursors does the
 * latter.
 *
 * @code
 * // after building the frame's UI, before rendering:
 * switch (nkx::wanted_cursor(ctx)) {
 *     case nkx::cursor::text: set_system_cursor(ibeam); break;
 *     ...
 * }
 * @endcode
 */

#include <cstddef>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/image_ref.hh>

namespace nkx {
    /// The mouse cursors Nuklear knows (its nk_style_cursor values).
    enum class cursor {
        arrow = NK_CURSOR_ARROW,                     ///< The normal pointer.
        text = NK_CURSOR_TEXT,                       ///< The text beam, over a text field.
        move = NK_CURSOR_MOVE,                       ///< The move cursor, while a window is dragged by its header.
        resize_vertical = NK_CURSOR_RESIZE_VERTICAL, ///< Resizing up and down.
        resize_horizontal = NK_CURSOR_RESIZE_HORIZONTAL, ///< Resizing left and right.
        resize_top_left_down_right = NK_CURSOR_RESIZE_TOP_LEFT_DOWN_RIGHT, ///< Resizing along the \ diagonal.
        /// Resizing along the / diagonal; Nuklear asks for it over a window's resize corner.
        resize_top_right_down_left = NK_CURSOR_RESIZE_TOP_RIGHT_DOWN_LEFT
    };

    /// The number of nkx::cursor values.
    inline constexpr std::size_t cursor_count = NK_CURSOR_COUNT;

    /**
     * @brief Makes a cursor image for nkx::load_cursor: an image, the size it is drawn at, and its hotspot.
     *
     * @code
     * static const struct nk_cursor arrow = nkx::cursor_image(arrow_picture, {16, 16}, {1, 1});
     * nkx::load_cursor(ctx, nkx::cursor::arrow, arrow);
     * @endcode
     *
     * @param image The image: an nk_image, or anything nkx::image_ref converts from.
     * @param size The size it is drawn at.
     * @param hotspot The point of the image placed at the mouse position, from the image's top-left corner.
     * @return The cursor, for nkx::load_cursor; it holds the image by value.
     */
    [[nodiscard]] inline struct nk_cursor cursor_image(image_ref image, nkx::size size, nkx::point hotspot) noexcept {
        struct nk_cursor c{};
        c.img = image.native();
        c.size = static_cast <struct nk_vec2>(size);
        c.offset = static_cast <struct nk_vec2>(hotspot);
        return c;
    }

    /**
     * @brief Gives Nuklear the image for the cursor `kind`.
     *
     * Nuklear draws the image itself when nkx::set_cursor_visible is on, and nkx::wanted_cursor can only report a
     * kind that has a loaded image. Themes and nkx::set_style_colors leave loaded cursors in place.
     *
     * @param ctx   The context.
     * @param kind  The cursor to set.
     * @param image The image, its size and its hotspot offset.
     * @warning Nuklear keeps a pointer to `image`: it must stay alive, at the same address, while the context uses it.
     *          Passing a temporary doesn't compile.
     */
    inline void load_cursor(context_ref ctx, cursor kind, const struct nk_cursor& image) {
        nk_style_load_cursor(ctx.native(), static_cast <nk_style_cursor>(kind), &image);
    }
    /// Deleted: Nuklear keeps the image's address, so a temporary would dangle.
    void load_cursor(context_ref ctx, cursor kind, const struct nk_cursor&& image) = delete;

    /**
     * @brief Turns Nuklear's own cursor drawing on or off.
     *
     * When on, Nuklear draws the cursor on top of everything from the images given to nkx::load_cursor; hide the
     * system cursor then.
     *
     * @param ctx     The context.
     * @param visible True to draw the cursor, false to stop.
     */
    inline void set_cursor_visible(context_ref ctx, bool visible) {
        if (visible) {
            nk_style_show_cursor(ctx.native());
        } else {
            nk_style_hide_cursor(ctx.native());
        }
    }

    /**
     * @brief Returns the cursor Nuklear asks for in the frame built so far.
     *
     * Text over a text field, move while a window is dragged, a resize cursor over a resize corner, otherwise arrow.
     * Ask after building the UI, before rendering.
     *
     * Nuklear records the request as a pointer to a loaded cursor, so this needs a distinct cursor loaded for each
     * kind (nkx::load_cursor); a kind without one reads as arrow. The sdlpp backend's nkx::sdlpp::system_cursors loads
     * placeholders for this and sets the matching system cursor.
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
