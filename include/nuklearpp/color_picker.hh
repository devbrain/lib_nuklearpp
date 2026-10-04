//
// Created by igor on 04/10/2026.
//

#pragma once

#include <optional>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// Options of nkx::color_picker
    struct color_picker_options {
        std::optional <bool> alpha{}; ///< show the alpha bar; default: when the color type has an alpha channel
    };

    /**
     * @brief A color picker for `color` in the next cell: a saturation/value square, a hue bar and an alpha bar.
     *
     * @code
     * nkx_row(ctx, 120, 1) { nkx::color_picker(ctx, app.color); }
     * @endcode
     *
     * The picker fills its cell, so give its row a height (around 120 pixels). `color` is any color type whose
     * channels are writable members: nk_color, nk_colorf, or your own (byte or float channels). `changed` is true
     * while the user drags.
     */
    template<detail::writable_color Color>
    widget_result color_picker(context_ref ctx, const color_picker_options& options, Color& color) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::color_picker must be used inside a window or group");
        const bool alpha = options.alpha.value_or(detail::color_has_alpha_v <Color>);
        struct nk_colorf picked = detail::to_nk_colorf(color);
        const auto [changed, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return nk_color_pick(c, &picked, alpha ? NK_RGBA : NK_RGB) != 0;
        });
        if (changed) {
            detail::assign_color(color, picked);
        }
        return detail::make_result(changed, state);
    }

    /// nkx::color_picker with the default options
    template<detail::writable_color Color>
    widget_result color_picker(context_ref ctx, Color& color) {
        return color_picker(ctx, color_picker_options{}, color);
    }
}
