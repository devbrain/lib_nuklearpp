/**
 * @file overview.cc
 * @brief The "Overview" window: the menubar, then the tabs in overview.c's order
 */

#include "overview/overview.hh"

namespace gallery {
    void overview_window::draw(nkx::context_ref ctx, shown_windows& shown) {
        auto flags = m_settings.window_flags;
        if (!flags.has(nkx::window_flags::title)) {
            flags &= ~(nkx::window_flags::minimizable | nkx::window_flags::closable);
        }

        nkx_window(ctx, "Overview", nkx::rect(10, 10, 420, 780), flags) {
            m_menubar.draw(ctx, m_settings);
            overview::about_popup(ctx, m_settings);
            overview::window_tab(ctx, m_settings, shown);

            nkx::disabled disable_all(ctx, m_settings.disable_widgets);
            m_widgets.draw(ctx);
            m_chart.draw(ctx);
            m_popup.draw(ctx, m_settings);
            m_layout.draw(ctx);
            overview::input_tab(ctx);
        }
    }
}
