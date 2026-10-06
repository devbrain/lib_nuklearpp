/**
 * @file engine.cc
 * @brief The Windows 3.11 engine
 */

#include "engine/engine.hh"

#include <nuklearpp/ui/ui.hh>

namespace win311 {
    nkx::expected<std::unique_ptr<engine>, std::string> engine::load(const res::installation& inst,
                                                                   nkx::sdlpp::context& ui) {
        auto t = look::theme::load(inst, ui);
        if (!t) {
            return nkx::make_unexpected(t.error());
        }
        std::unique_ptr<engine> e(new engine());
        e->m_theme = std::move(*t);
        const look::theme& theme = *e->m_theme;
        e->m_metrics = wm::metrics::from(theme.settings().border_width);
        e->m_menu = std::make_unique<look::menu_look>(theme, e->m_metrics.bar);
        e->m_window = std::make_unique<wm::window_look>(theme, e->m_metrics);
        e->m_control = std::make_unique<look::control_look>(theme);
        e->m_widget = std::make_unique<look::widget_look>(theme);
        e->m_scrollbar = std::make_unique<wm::scrollbar_look>(theme);
        return e;
    }

    void engine::apply(nkx::ui::context& toolkit) const {
        nkx::ui::set_menu_painter(toolkit, m_menu.get());
        nkx::ui::set_window_painter(toolkit, m_window.get());
        nkx::ui::set_control_painter(toolkit, m_control.get());
        nkx::ui::set_widget_painter(toolkit, m_widget.get());
        nkx::ui::set_scrollbar_painter(toolkit, m_scrollbar.get());
    }

    void engine::remove(nkx::ui::context& toolkit) {
        nkx::ui::set_menu_painter(toolkit, nullptr);
        nkx::ui::set_window_painter(toolkit, nullptr);
        nkx::ui::set_control_painter(toolkit, nullptr);
        nkx::ui::set_widget_painter(toolkit, nullptr);
        nkx::ui::set_scrollbar_painter(toolkit, nullptr);
    }
}
