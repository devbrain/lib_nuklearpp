/**
 * @file window_tab.cc
 * @brief The overview's "Window" tab: its flags, the other demo windows, the theme
 */

#include "overview/tabs.hh"

namespace gallery::overview {
    void window_tab(nkx::context_ref ctx, settings& s, shown_windows& shown) {
        using nkx::window_flags;
        nkx_tree(ctx, nkx::tree_kind::tab, "Window") {
            nkx_grid(ctx, 30, 2) {
                nkx::checkbox(ctx, s.show_menu, "Menu");
                nkx::checkbox(ctx, s.window_flags, window_flags::title, "Titlebar");
                nkx::checkbox(ctx, s.window_flags, window_flags::border, "Border");
                nkx::checkbox(ctx, s.window_flags, window_flags::scalable, "Resizable");
                nkx::checkbox(ctx, s.window_flags, window_flags::movable, "Movable");
                nkx::checkbox(ctx, s.window_flags, window_flags::no_scrollbar, "No Scrollbar");
                nkx::checkbox(ctx, s.window_flags, window_flags::minimizable, "Minimizable");
                nkx::checkbox(ctx, s.window_flags, window_flags::scale_left, "Scale Left");
                nkx::checkbox(ctx, s.disable_widgets, "Disable widgets");
            }
            nkx_row(ctx, 20, 1) {
                nkx::label(ctx, "Demo windows:");
            }
            nkx_grid(ctx, 30, 3) {
                nkx::checkbox(ctx, shown.canvas, "Canvas");
                nkx::checkbox(ctx, shown.calculator, "Calculator");
                nkx::checkbox(ctx, shown.node_editor, "Node Editor");
                nkx::checkbox(ctx, shown.button_demo, "Button Demo");
                nkx::checkbox(ctx, shown.basic_demo, "Basic Demo");
                nkx::checkbox(ctx, shown.file_browser, "File Browser");
                nkx::checkbox(ctx, shown.fonts, "Fonts");
                nkx::checkbox(ctx, shown.toolkit, "Toolkit");
            }
            // style.c's themes, for every window (a theme rebuilds the whole style, so no overrides are active here)
            nkx_row(ctx, 25, nkx::px(60), nkx::fill) {
                nkx::label(ctx, "Theme:");
                using nkx::theme_preset;
                if (nkx::combo(ctx, {.size = {200, 300}}, s.theme, {
                        {theme_preset::standard, "Standard"}, {theme_preset::white, "White"}, {theme_preset::red, "Red"},
                        {theme_preset::blue, "Blue"}, {theme_preset::dark, "Dark"}, {theme_preset::dracula, "Dracula"},
                        {theme_preset::catppuccin_latte, "Catppuccin Latte"},
                        {theme_preset::catppuccin_frappe, "Catppuccin Frappe"},
                        {theme_preset::catppuccin_macchiato, "Catppuccin Macchiato"},
                        {theme_preset::catppuccin_mocha, "Catppuccin Mocha"},
                    })) {
                    nkx::set_theme(ctx, s.theme);
                }
            }
        }
    }
}
