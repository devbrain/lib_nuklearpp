//
// Created by igor on 04/10/2026.
//

#pragma once

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nk {
    /// Options of nk::image
    struct image_options {
        detail::text_color tint{}; ///< multiplies the image's colors; default: none (white)
    };

    /**
     * @brief An image (nk_image) stretched over the next cell of the row; reports the cell and hover, like a label.
     *
     * @code
     * nk_row(ctx, 64, nk::px(64)) { nk::image(ctx, icons->image()); }
     * nk::image(ctx, {.tint = nk_rgba(255, 255, 255, 128)}, logo);   // half transparent
     * @endcode
     *
     * An nk_image only names a texture of your renderer backend (for the SDL3 backend, nk::sdl3::texture makes
     * them). Images are also accepted wherever a symbol is: nk::button, nk::selectable, nk::menu_item, nk_menu and
     * nk_dropdown headers. Nuklear keeps only the handle until the frame is rendered, so the texture must outlive
     * that frame.
     */
    inline display_result image(context_ref ctx, const image_options& options, const struct nk_image& img) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nk::image must be used inside a window or group");
        return detail::place_label(ctx, [&] {
            nk_image_color(ctx.native(), img, options.tint.value_or(nk_rgb(255, 255, 255)));
        });
    }

    /// nk::image with the default options
    inline display_result image(context_ref ctx, const struct nk_image& img) {
        return image(ctx, image_options{}, img);
    }
}
