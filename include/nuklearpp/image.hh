//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file image.hh
 * @brief nkx::image: an image drawn over a layout cell, optionally tinted.
 *
 * An image only names a texture of the renderer backend (for the sdlpp backend, nkx::sdlpp::texture makes them): an
 * nk_image, or anything nkx::image_ref converts from.
 * Besides nkx::image, images are accepted wherever a symbol is: nkx::button, nkx::selectable, nkx::menu_item, and
 * the nkx_menu and nkx_dropdown headers.
 */

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/image_ref.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /// Options of nkx::image.
    struct image_options {
        nkx::optional<nkx::color> tint{}; ///< Color multiplied into the image's colors; default: none (white).
    };

    /**
     * @brief Draws an image stretched over the next cell of the row, and reports the cell and hover state as a
     * label does.
     *
     * @code
     * nkx_row(ctx, 64, nkx::px(64)) { nkx::image(ctx, icons->image()); }
     * nkx::image(ctx, {.tint = nk_rgba(255, 255, 255, 128)}, logo);   // half transparent
     * @endcode
     *
     * @param ctx The context; a window or group must be open.
     * @param options The tint (see nkx::image_options).
     * @param img The image: an nk_image (a handle to a texture of the renderer backend, with an optional
     *            sub-region), or anything nkx::image_ref converts from.
     * @return The cell's bounds and the mouse's hover, enter and exit state over it (not reported in a disabled
     *         scope or a read-only window). Ignoring it is fine.
     * @pre Called inside a window or group (DEBUG_ENFORCE; in a release build the call does nothing and returns an
     *      empty result).
     * @warning Nuklear keeps only the texture handle until the frame is rendered, so the texture must outlive that
     *          frame.
     */
    inline display_result image(context_ref ctx, const image_options& options, image_ref img) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::image must be used inside a window or group");
        return detail::place_label(ctx, [&] {
            nk_image_color(ctx.native(), img, options.tint.value_or(nk_rgb(255, 255, 255)));
        });
    }

    /// Draws an image with the default options (no tint); see the overload with nkx::image_options.
    inline display_result image(context_ref ctx, image_ref img) {
        return image(ctx, image_options{}, img);
    }
}
