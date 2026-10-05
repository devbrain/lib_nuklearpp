#pragma once

/**
 * @file windows.hh
 * @brief Which of the gallery's windows are shown (Overview's Window tab toggles them; their close buttons hide them)
 */

namespace gallery {
    struct shown_windows {
        bool canvas{true};
        bool calculator{true};
        bool node_editor{true};
        bool button_demo{false};
        bool basic_demo{false};
        bool file_browser{false};
        bool fonts{false};
        bool toolkit{true};
    };
}
