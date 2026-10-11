//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file color_picker.hh
 * @brief nkx::color_picker: Nuklear's color picker over any writable color type.
 *
 * The picker edits a color in place: a saturation/value square, a hue bar and, when the color has an alpha channel
 * (or the options ask for it), an alpha bar. It works on any color type whose channels are writable data members,
 * with byte or floating point channels; it converts to Nuklear's float color for the call and writes back only when
 * the user changed something.
 *
 * @code
 * nk_colorf background{0.1f, 0.2f, 0.3f, 1.0f};
 * nkx_row(ctx, 120, 1) { nkx::color_picker(ctx, background); }
 * @endcode
 */

#include <optional>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// Options of nkx::color_picker.
    struct color_picker_options {
        /// Whether to show the alpha bar; by default, when the color type has an alpha channel.
        std::optional <bool> alpha{};
    };

    /**
     * @brief A color picker for `color` in the next cell: a saturation/value square, a hue bar and an alpha bar.
     *
     * @code
     * nkx_row(ctx, 120, 1) { nkx::color_picker(ctx, app.color); }
     * @endcode
     *
     * The picker fills its cell, so give its row a height (around 120 pixels). `color` is any color type whose
     * channels are writable data members: nk_color, nk_colorf, or a program's own (byte or float channels). A byte
     * color is rounded to whole bytes every time it is written, so for smooth dragging prefer a float color.
     *
     * @tparam Color The color type: `r`, `g`, `b` (optionally `a`) or `red`, `green`, `blue` (optionally `alpha`)
     *         assignable members.
     * @param ctx The context.
     * @param options Whether to show the alpha bar.
     * @param[in,out] color The color; written only in a frame where the user changes it. Without an alpha bar the
     *        alpha channel is left as it is.
     * @return The picker's result: `changed` is true in each frame the user changes the color (while dragging).
     * @pre Called inside a window or group. A debug build traps otherwise; a release build does nothing and returns
     *      an empty result.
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

    /**
     * @brief nkx::color_picker with the default options: the alpha bar is shown when the color has an alpha channel.
     * @param ctx The context.
     * @param[in,out] color The color; written only in a frame where the user changes it.
     * @return The picker's result: `changed` is true in each frame the user changes the color.
     */
    template<detail::writable_color Color>
    widget_result color_picker(context_ref ctx, Color& color) {
        return color_picker(ctx, color_picker_options{}, color);
    }
}
