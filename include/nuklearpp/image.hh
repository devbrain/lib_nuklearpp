//
// Created by igor on 04/10/2026.
//

#pragma once

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /// Options of nkx::image
    struct image_options {
        nkx::optional<nkx::color> tint{}; ///< multiplies the image's colors; default: none (white)
    };

    /**
     * @brief An image (nk_image) stretched over the next cell of the row; reports the cell and hover, like a label.
     *
     * @code
     * nkx_row(ctx, 64, nkx::px(64)) { nkx::image(ctx, icons->image()); }
     * nkx::image(ctx, {.tint = nk_rgba(255, 255, 255, 128)}, logo);   // half transparent
     * @endcode
     *
     * An nk_image only names a texture of your renderer backend (for the sdlpp backend, nkx::sdlpp::texture makes
     * them). Images are also accepted wherever a symbol is: nkx::button, nkx::selectable, nkx::menu_item, nkx_menu and
     * nkx_dropdown headers. Nuklear keeps only the handle until the frame is rendered, so the texture must outlive
     * that frame.
     */
    inline display_result image(context_ref ctx, const image_options& options, const struct nk_image& img) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::image must be used inside a window or group");
        return detail::place_label(ctx, [&] {
            nk_image_color(ctx.native(), img, options.tint.value_or(nk_rgb(255, 255, 255)));
        });
    }

    /// nkx::image with the default options
    inline display_result image(context_ref ctx, const struct nk_image& img) {
        return image(ctx, image_options{}, img);
    }
}
