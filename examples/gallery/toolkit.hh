#pragma once

/**
 * @file toolkit.hh
 * @brief "Toolkit": the toolkit's menus (docs/design/toolkit.md) with the default painter: a menu bar with
 * shortcuts, check and radio marks, grayed items and a submenu; a context menu; an application popup
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <string>

namespace gallery {
    class toolkit_window {
        public:
            /// The window; its popup's content comes after every window (popup())
            void draw(nkx::ui::context& ui, bool& open);
            /// The application popup's block, at the frame's top level
            void popup(nkx::ui::context& ui);

        private:
            std::string m_last{"(nothing chosen yet)"};
            bool m_wrap{true};
            bool m_status_bar{false};
            int m_zoom{100};
            struct nk_colorf m_color{0.25f, 0.5f, 0.8f, 1.0f};
    };
}
