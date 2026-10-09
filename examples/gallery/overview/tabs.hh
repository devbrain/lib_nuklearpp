#pragma once

/**
 * @file tabs.hh
 * @brief The overview's menubar and its top-level tabs (Window, Chart, Popup, Input); the Widgets and Layout tabs,
 * made of many sections, have their own directories
 */

#include "windows.hh"

#include <nuklearpp/nuklearpp.hh>

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace gallery::overview {
    /// What several parts of the overview share
    struct settings {
        bool show_menu{true};   ///< the menubar: the Window tab and the Popup tab's context menu show it again
        bool show_about{false}; ///< the About popup: from the menubar or the Popup tab's context menu
        nkx::flags<nkx::window_flags> window_flags = nkx::window_flags::title | nkx::window_flags::border |
                                                     nkx::window_flags::scalable | nkx::window_flags::movable |
                                                     nkx::window_flags::minimizable |
                                                     nkx::window_flags::scroll_auto_hide;
        bool disable_widgets{false}; ///< every tab below the Window tab
        nkx::theme_preset theme{nkx::theme_preset::standard};
    };

    /// The menubar: MENU, an ADVANCED menu with an accordion, and widgets in the bar itself
    struct menubar {
        enum class accordion { none, file, edit, view, chart };

        std::size_t menu_progress{40};
        int menu_slider{10};
        bool menu_check{true};
        accordion advanced{accordion::none}; ///< the open section of the ADVANCED menu
        std::size_t bar_progress{60};
        int bar_slider{10};
        bool bar_check{true};

        void draw(nkx::context_ref ctx, settings& s);
    };

    /// The About popup
    void about_popup(nkx::context_ref ctx, settings& s);

    /// "Window": the overview's flags, the demo windows, the theme
    void window_tab(nkx::context_ref ctx, settings& s, shown_windows& shown);

    /// "Chart": lines, columns, mixed charts; hover and click on points
    struct chart_tab {
        bool show_markers{true};
        std::optional<std::size_t> line_index;
        std::optional<std::size_t> column_index;

        void draw(nkx::context_ref ctx);
    };

    /// "Popup": context menus, a popup, tooltips (with a customizable one)
    struct popup_tab {
        std::size_t context_progress{40};
        int context_slider{10};
        std::array<bool, 4> context_select{};
        struct nk_color color{255, 0, 0, 255};
        bool popup_active{false};
        double magic_time{0.0};
        nkx::tooltip_anchor custom_anchor{nkx::tooltip_anchor::top_left};
        struct nk_vec2 custom_offset{0, 0};
        std::string custom_text{"you can customize this!"};

        void draw(nkx::context_ref ctx, settings& s);
    };

    /// "Input": the mouse buttons' states and the wheel
    void input_tab(nkx::context_ref ctx);
}
