#pragma once

/**
 * @file window.hh
 * @brief A window's placement as Windows 3.1 saves it (Program Manager's .INI and .GRP files): its restored
 * rectangle, how it is shown, where its icon goes (the toolkit's framed and child windows run the frames)
 */

#include "wm/frame.hh"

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
}
