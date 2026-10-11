//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file widget.hh
 * @brief nkx::widget_result, the result of the value widgets (sliders, checkboxes, edits, ...), and the machinery
 * that observes a widget's hover and press state.
 */

#include <utility>

#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /**
     * @brief What happened to a value widget this frame; tests as `changed`.
     *
     * @code
     * if (nkx::slider(ctx, volume, 0.0f, 100.0f, 1.0f)) save_settings();
     * @endcode
     *
     * The value itself is updated through the reference the widget was given, so ignoring the result is fine.
     * A widget scrolled or clipped out of view reports no change and no mouse state (only `bounds` is set); a
     * disabled one, or one in a read-only window, never changes and reports no mouse state.
     */
    struct widget_result {
        bool changed = false; ///< The user changed the value this frame.
        bool hovered = false; ///< The mouse is over the widget.
        bool active = false;  ///< Pressed: the left button went down over the widget and is still held.
        bool entered = false; ///< The mouse moved onto the widget this frame.
        bool exited = false;    ///< The mouse moved off the widget this frame.
        nkx::rect bounds{}; ///< The widget's cell on the screen, e.g. to anchor a context menu (set when clipped too).

        /// True if the value changed this frame (`changed`).
        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return changed;
        }
    };

    namespace detail {
        /// Hover and press state of the widget a Nuklear call just placed (the fields as in nkx::widget_result).
        struct widget_state {
            bool hovered = false;
            bool active = false;
            bool entered = false;
            bool exited = false;
            nkx::rect bounds{};
        };

        /**
         * @brief Runs a Nuklear call that places one widget, and returns the call's result with the widget's state.
         *
         * `touch_padding` widens the hover area as the widget's style does. hovered and entered come from
         * last_widget_state, cleared first because a clipped widget returns before Nuklear writes it. active and
         * exited are computed from the mouse instead, because Nuklear's flags are unreliable: it sets LEFT while
         * the mouse stays over a widget and never when it moves off (the widget is read-only once the mouse isn't
         * over it), and a slider replaces ACTIVE with HOVERED while it is dragged over itself.
         */
        template<typename Call>
        [[nodiscard]] auto observe_widget(context_ref ctx, struct nk_vec2 touch_padding, Call&& call) {
            nk_context* native = ctx.native();
            if (current_panel(native) == nullptr) {
                // Outside a window (a debug build traps at the widget): nothing is done and the result is empty, as
                // for every misused call in a release build
                return std::pair{decltype(std::forward <Call>(call)(native)){}, widget_state{}};
            }
            const struct nk_rect cell = next_widget_bounds(ctx);
            const struct nk_rect area = nk_rect(cell.x - touch_padding.x, cell.y - touch_padding.y,
                                                cell.w + 2 * touch_padding.x, cell.h + 2 * touch_padding.y);
            const bool takes_input = !native->current->widgets_disabled &&
                                     (native->current->layout->flags & NK_WINDOW_ROM) == 0;

            native->last_widget_state = 0;
            auto value = std::forward <Call>(call)(native);

            const nk_flags state = native->last_widget_state;
            const bool interactive = state != 0 && takes_input; // visible, and not disabled or read-only
            const struct nk_input* in = &native->input;
            const widget_state observed{
                interactive && (state & NK_WIDGET_STATE_HOVER) != 0,
                interactive && nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_LEFT, area, nk_true),
                interactive && (state & NK_WIDGET_STATE_ENTERED) != 0,
                interactive && nk_input_is_mouse_prev_hovering_rect(in, area) &&
                !nk_input_is_mouse_hovering_rect(in, area),
                cell
            };
            return std::pair{value, observed};
        }

        /// True if a left click on `bounds` completed this frame, following the build's button trigger: on release
        /// after a press that started inside (the default), or on the press
        [[nodiscard]] inline bool click_fired(const nk_context* ctx, struct nk_rect bounds) {
            const struct nk_input* in = &ctx->input;
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
            return nk_input_is_mouse_released(in, NK_BUTTON_LEFT) &&
                   nk_input_has_mouse_click_in_button_rect(in, NK_BUTTON_LEFT, bounds);
#else
            return nk_input_is_mouse_pressed(in, NK_BUTTON_LEFT) &&
                   nk_input_has_mouse_click_in_button_rect(in, NK_BUTTON_LEFT, bounds);
#endif
        }

        /// Combines a widget's change flag and its observed state into the public result.
        [[nodiscard]] constexpr widget_result make_result(bool changed, const widget_state& s) noexcept {
            return widget_result{changed, s.hovered, s.active, s.entered, s.exited, s.bounds};
        }
    }
}
