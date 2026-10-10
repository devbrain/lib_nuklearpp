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
    /// Options of nkx::rule
    struct rule_options {
        nkx::optional<nkx::color> color{}; ///< default: the style's window border color
        bool rounded = false;       ///< round the ends (when the rule is thicker than a pixel and a half)
    };

    /**
     * @brief A horizontal line filling the next cell, to separate parts of a panel. The row's height is its thickness.
     * Its cell and hover state come back, as a label's do (to anchor a tooltip or a popup to it); ignoring them is
     * fine.
     *
     * @code
     * nkx_row(ctx, 2, 1) { nkx::rule(ctx); }
     * nkx_row(ctx, 4, 1) { nkx::rule(ctx, {.color = nk_rgb(255, 255, 255), .rounded = true}); }
     * @endcode
     */
    inline display_result rule(context_ref ctx, const rule_options& options = {}) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::rule must be used inside a window or group");
        return detail::place_label(ctx, [&] {
            nk_rule_horizontal(ctx.native(), options.color.value_or(ctx.native()->style.window.border_color),
                               options.rounded ? nk_true : nk_false);
        });
    }
}
