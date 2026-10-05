#pragma once

/**
 * @file window_frame.hh
 * @brief A framed window's begin and end (internal): nkx_ui_window's, and the modals'
 */

#include <nuklearpp/ui/window.hh>

namespace nkx::ui {
    struct frame_begin {
        bool begun{false};  ///< a Nuklear window was begun (nk_end is due)
        bool pushed{false}; ///< the frame's style pushes are due to be popped
        bool shown{false};  ///< the client area is to be built
        struct nk_rect bounds{};
    };

    /// Runs the frame's behavior and begins its Nuklear window (with the frame drawn)
    [[nodiscard]] frame_begin begin_window_frame(context& ui, std::string_view name, window_state& state,
                                                 const window_options& options);
    void end_window_frame(context& ui, const frame_begin& begun);
}
