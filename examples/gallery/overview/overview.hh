#pragma once

/**
 * @file overview.hh
 * @brief "Overview" (Nuklear's demo/common/overview.c): every widget Nuklear has, tab by tab
 *
 * The parts live next to this file:
 * - tabs.hh: the menubar and the Window, Chart, Popup and Input tabs (one .cc each);
 * - widgets/: the Widgets tab, one .cc per section (Text, Button, Basic, Inactive, Selectable, Combo, Input, Rule);
 * - layout/: the Layout tab, one .cc per section (Widget, Group, Tree, Notebook, Simple, Complex, Splitter,
 *   List View).
 */

#include "overview/layout/layout.hh"
#include "overview/tabs.hh"
#include "overview/widgets/widgets.hh"
#include "windows.hh"

namespace gallery {
    class overview_window {
        public:
            void draw(nkx::context_ref ctx, shown_windows& shown);

        private:
            overview::settings m_settings;
            overview::menubar m_menubar;
            overview::widgets::tab m_widgets;
            overview::chart_tab m_chart;
            overview::popup_tab m_popup;
            overview::layout::tab m_layout;
    };
}
