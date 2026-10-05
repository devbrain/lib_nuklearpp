#pragma once

/**
 * @file cursors.hh
 * @brief Windows 3.1's mouse cursors, from the display driver, shown as the system cursor at the screen's scale
 */

#include "res/installation.hh"

#include <sdlpp/input/mouse.hh>

#include <array>
#include <string>

namespace win311::look {
    enum class cursor_shape : std::uint8_t {
        arrow, ibeam, wait, cross, up_arrow, size, icon, size_nwse, size_nesw, size_we, size_ns, count_
    };

    class cursors {
        public:
            /// The display driver's cursors, scaled by `scale` (whole pixels: each becomes a scale x scale block)
            [[nodiscard]] static nkx::expected<cursors, std::string> load(const res::installation& inst, int scale);

            /// Shows `shape` (does nothing if it already shows)
            void show(cursor_shape shape);

        private:
            std::array<::sdlpp::cursor, static_cast<std::size_t>(cursor_shape::count_)> m_cursors;
            int m_current{-1};
    };
}
