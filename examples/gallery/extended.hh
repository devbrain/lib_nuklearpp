#pragma once

/**
 * @file extended.hh
 * @brief "Button Demo" and "Basic Demo" (Nuklear's example/extended.c): images in menus, buttons, combos,
 * context menus and a pie menu
 */

#include "media.hh"

#include <nuklearpp/nuklearpp.hh>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace gallery {
    namespace extended {
        constexpr auto window_flags = nkx::window_flags::border | nkx::window_flags::movable |
                                      nkx::window_flags::title | nkx::window_flags::closable;

        /// extended.c's ui_header: a section title
        inline void header(nkx::context_ref ctx, const char* title) {
            nkx_row(ctx, 20, 1) { nkx::label(ctx, title); }
        }

        /// extended.c's ui_widget: a row with an indent, then the widget `build` makes
        template<typename Build>
        void indented(nkx::context_ref ctx, float height, Build&& build) {
            nkx_row(ctx, height, nkx::ratio(0.15f), nkx::ratio(0.85f)) {
                nkx::spacing(ctx);
                build();
            }
        }
    }

    /// Image buttons, a toolbar menu, toggle and radio buttons made of buttons, an image context menu
    class button_demo_window {
        public:
            void draw(nkx::context_ref ctx, bool& open, const media& m);

        private:
            int m_option{1};
            std::array<bool, 3> m_toggles{true, false, true};
            std::string m_last_action{"(none)"};
    };

    /// An image popup, combos with images, checkboxes, a progress bar and a pie menu (right-press)
    class basic_demo_window {
        public:
            void draw(nkx::context_ref ctx, bool& open, const media& m);

        private:
            bool m_image_active{false};
            std::size_t m_selected_image{3};
            std::size_t m_selected_item{0};
            std::size_t m_selected_icon{0};
            bool m_check0{true};
            bool m_check1{false};
            std::size_t m_progress{80};
            bool m_piemenu_active{false};
            struct nk_vec2 m_piemenu_pos{0, 0};
            std::optional<int> m_piemenu_picked;
    };
}
