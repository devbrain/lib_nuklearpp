//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file rule.hh
 * @brief nkx::rule: a horizontal separator line that fills a layout cell.
 */

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /// Options of nkx::rule.
    struct rule_options {
        nkx::optional<nkx::color> color{}; ///< The line's color; default: the style's window border color.
        bool rounded = false;       ///< Rounds the line's ends (visible only when it is thicker than about 1.5 pixels).
    };

    /**
     * @brief Draws a horizontal line filling the next cell, to separate parts of a panel.
     *
     * The line is as thick as the cell is tall, so the row's height sets its thickness.
     *
     * @code
     * nkx_row(ctx, 2, 1) { nkx::rule(ctx); }
     * nkx_row(ctx, 4, 1) { nkx::rule(ctx, {.color = nk_rgb(255, 255, 255), .rounded = true}); }
     * @endcode
     *
     * @param ctx The context; a window or group must be open.
     * @param options The color and the rounding of the ends (see nkx::rule_options).
     * @return The cell's bounds and hover state, as a label reports them (for example to anchor a tooltip or a
     *         popup to the rule). Ignoring it is fine.
     * @pre Called inside a window or group (DEBUG_ENFORCE; in a release build the call does nothing and returns an
     *      empty result).
     */
    inline display_result rule(context_ref ctx, const rule_options& options = {}) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::rule must be used inside a window or group");
        return detail::place_label(ctx, [&] {
            nk_rule_horizontal(ctx.native(), options.color.value_or(ctx.native()->style.window.border_color),
                               options.rounded ? nk_true : nk_false);
        });
    }
}
