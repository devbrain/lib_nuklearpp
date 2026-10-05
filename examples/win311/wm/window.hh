#pragma once

/**
 * @file window.hh
 * @brief A window's placement and the mouse drags Windows 3.1 does on frames: moving and sizing (an outline
 * follows the mouse; the window changes on release) and pressing caption buttons (the button shows pressed while
 * the mouse is over it; it acts on release over it)
 */

#include "wm/frame.hh"

#include <algorithm>
#include <optional>

namespace win311::wm {
    enum class show : std::uint8_t { normal, minimized, maximized };

    struct ipoint {
        int x{0};
        int y{0};
    };

    /// Where a window is: its restored rectangle, how it is shown, where its icon goes when minimized (all in its
    /// parent's coordinates)
    struct placement {
        irect normal;
        show state{show::normal};
        std::optional<ipoint> icon_at; ///< the icon's top-left; nullopt until it is first minimized or arranged
    };

    struct drag {
        enum class kind : std::uint8_t { none, move, size, button, icon, scroll };

        kind what{kind::none};
        part grip{part::none};   ///< the border being dragged (size) or the button pressed (button)
        int window{-1};          ///< whose (the caller's index)
        irect start;             ///< the window's rectangle at the press
        struct nk_vec2 press{};  ///< the mouse at the press
        irect outline;           ///< the rectangle the outline shows now
        bool inside{false};      ///< button: the mouse is over the pressed button
        bool moved{false};       ///< the mouse moved since the press (a click on a caption doesn't show an outline)

        [[nodiscard]] bool active() const noexcept { return what != kind::none; }
    };

    /// The rectangle a move or size drag gives for the mouse at `mouse`: borders follow the mouse, keeping at
    /// least `min_w` x `min_h`
    [[nodiscard]] inline irect dragged_rect(const drag& d, struct nk_vec2 mouse, int min_w, int min_h) {
        const int dx = static_cast<int>(mouse.x - d.press.x);
        const int dy = static_cast<int>(mouse.y - d.press.y);
        irect r = d.start;
        if (d.what == drag::kind::move || d.what == drag::kind::icon) {
            return r.moved(dx, dy);
        }
        const part g = d.grip;
        const bool left = g == part::left || g == part::top_left || g == part::bottom_left;
        const bool right = g == part::right || g == part::top_right || g == part::bottom_right;
        const bool top = g == part::top || g == part::top_left || g == part::top_right;
        const bool bottom = g == part::bottom || g == part::bottom_left || g == part::bottom_right;
        if (left) {
            const int x = std::min(r.x + dx, r.right() - min_w);
            r.w = r.right() - x;
            r.x = x;
        }
        if (right) {
            r.w = std::max(min_w, r.w + dx);
        }
        if (top) {
            const int y = std::min(r.y + dy, r.bottom() - min_h);
            r.h = r.bottom() - y;
            r.y = y;
        }
        if (bottom) {
            r.h = std::max(min_h, r.h + dy);
        }
        return r;
    }
}
