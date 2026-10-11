//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file theme.hh
 * @brief Color themes: Nuklear's style colors as a table, the themes of Nuklear's demo, and applying them.
 *
 * Nuklear can build a complete style from 32 colors (nk_style_from_table). nkx::color_table holds those colors,
 * indexed by nkx::style_color; nkx::theme_colors() returns the table of one of the demo's themes
 * (nkx::theme_preset), and nkx::set_style_colors() / nkx::set_theme() rebuild the context's style from a table.
 *
 * @code
 * nkx::color_table colors = nkx::theme_colors(nkx::theme_preset::dark);
 * colors[nkx::style_color::button] = {60, 60, 90};
 * nkx::set_style_colors(ctx, colors);
 * nkx::style(ctx).button.rounding = 0.0f;   // individual changes after the theme
 * @endcode
 */

#include <array>
#include <cstddef>

#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>

namespace nkx {
    /// Nuklear's style colors (nk_style_colors): the entries of an nkx::color_table.
    enum class style_color : std::size_t {
        text                         = NK_COLOR_TEXT, ///< Text of labels and widgets.
        window                       = NK_COLOR_WINDOW, ///< Window background.
        header                       = NK_COLOR_HEADER, ///< Window title bar background.
        border                       = NK_COLOR_BORDER, ///< Window and widget borders.
        button                       = NK_COLOR_BUTTON, ///< Button background.
        button_hover                 = NK_COLOR_BUTTON_HOVER, ///< Button background under the mouse.
        button_active                = NK_COLOR_BUTTON_ACTIVE, ///< Button background while pressed.
        toggle                       = NK_COLOR_TOGGLE, ///< Checkbox and radio button background.
        toggle_hover                 = NK_COLOR_TOGGLE_HOVER, ///< Checkbox and radio button background under the mouse.
        toggle_cursor                = NK_COLOR_TOGGLE_CURSOR, ///< Checkbox check mark and radio button dot.
        select                       = NK_COLOR_SELECT, ///< Selectable item background.
        select_active                = NK_COLOR_SELECT_ACTIVE, ///< Selected item background.
        slider                       = NK_COLOR_SLIDER, ///< Slider track.
        slider_cursor                = NK_COLOR_SLIDER_CURSOR, ///< Slider handle.
        slider_cursor_hover          = NK_COLOR_SLIDER_CURSOR_HOVER, ///< Slider handle under the mouse.
        slider_cursor_active         = NK_COLOR_SLIDER_CURSOR_ACTIVE, ///< Slider handle while dragged.
        property                     = NK_COLOR_PROPERTY, ///< Property widget background.
        edit                         = NK_COLOR_EDIT, ///< Text field background.
        edit_cursor                  = NK_COLOR_EDIT_CURSOR, ///< Text field caret.
        combo                        = NK_COLOR_COMBO, ///< Combo box background.
        chart                        = NK_COLOR_CHART, ///< Chart background.
        chart_color                  = NK_COLOR_CHART_COLOR, ///< Chart data color.
        chart_color_highlight        = NK_COLOR_CHART_COLOR_HIGHLIGHT, ///< Chart data under the mouse.
        scrollbar                    = NK_COLOR_SCROLLBAR, ///< Scrollbar track.
        scrollbar_cursor             = NK_COLOR_SCROLLBAR_CURSOR, ///< Scrollbar thumb.
        scrollbar_cursor_hover       = NK_COLOR_SCROLLBAR_CURSOR_HOVER, ///< Scrollbar thumb under the mouse.
        scrollbar_cursor_active      = NK_COLOR_SCROLLBAR_CURSOR_ACTIVE, ///< Scrollbar thumb while dragged.
        tab_header                   = NK_COLOR_TAB_HEADER, ///< Tree node (tab) header background.
        knob                         = NK_COLOR_KNOB, ///< Knob background.
        knob_cursor                  = NK_COLOR_KNOB_CURSOR, ///< Knob indicator.
        knob_cursor_hover            = NK_COLOR_KNOB_CURSOR_HOVER, ///< Knob indicator under the mouse.
        knob_cursor_active           = NK_COLOR_KNOB_CURSOR_ACTIVE, ///< Knob indicator while dragged.
    };

    /**
     * @brief The 32 colors a whole style is built from, indexed by nkx::style_color:
     * `colors[nkx::style_color::button] = {60, 60, 90};`
     *
     * A default table is all opaque black; start from nkx::theme_colors() to change a few entries.
     */
    struct color_table {
        std::array <nkx::color, NK_COLOR_COUNT> colors{}; ///< The colors, in nk_style_colors order.

        /// Returns the entry for `c`, writable.
        [[nodiscard]] constexpr nkx::color& operator[](style_color c) noexcept {
            return colors[static_cast <std::size_t>(c)];
        }

        /// Returns the entry for `c`.
        [[nodiscard]] constexpr const nkx::color& operator[](style_color c) const noexcept {
            return colors[static_cast <std::size_t>(c)];
        }
    };

    /// The color themes of Nuklear's demo (demo/common/style.c).
    enum class theme_preset {
        standard,             ///< Nuklear's default colors (style.c's "black"), dark gray.
        white,                ///< Light gray.
        red,                  ///< Dark blue-gray with red accents.
        blue,                 ///< Light blue-gray with blue accents.
        dark,                 ///< Dark slate with blue accents.
        dracula,              ///< The Dracula palette.
        catppuccin_latte,     ///< The Catppuccin Latte palette (light).
        catppuccin_frappe,    ///< The Catppuccin Frappe palette (dark).
        catppuccin_macchiato, ///< The Catppuccin Macchiato palette (dark).
        catppuccin_mocha,     ///< The Catppuccin Mocha palette (darkest).
    };

    namespace detail {
        /// The tables of demo/common/style.c (v4.13.3), in nkx::theme_preset order; one line per nkx::style_color.
        inline constexpr std::array <color_table, 10> theme_tables{{
            // standard
            {{{
                {175, 175, 175, 255}, // text
                { 45,  45,  45, 255}, // window
                { 40,  40,  40, 255}, // header
                { 65,  65,  65, 255}, // border
                { 50,  50,  50, 255}, // button
                { 40,  40,  40, 255}, // button_hover
                { 35,  35,  35, 255}, // button_active
                {100, 100, 100, 255}, // toggle
                {120, 120, 120, 255}, // toggle_hover
                { 45,  45,  45, 255}, // toggle_cursor
                { 45,  45,  45, 255}, // select
                { 35,  35,  35, 255}, // select_active
                { 38,  38,  38, 255}, // slider
                {100, 100, 100, 255}, // slider_cursor
                {120, 120, 120, 255}, // slider_cursor_hover
                {150, 150, 150, 255}, // slider_cursor_active
                { 38,  38,  38, 255}, // property
                { 38,  38,  38, 255}, // edit
                {175, 175, 175, 255}, // edit_cursor
                { 45,  45,  45, 255}, // combo
                {120, 120, 120, 255}, // chart
                { 45,  45,  45, 255}, // chart_color
                {255,   0,   0, 255}, // chart_color_highlight
                { 40,  40,  40, 255}, // scrollbar
                {100, 100, 100, 255}, // scrollbar_cursor
                {120, 120, 120, 255}, // scrollbar_cursor_hover
                {150, 150, 150, 255}, // scrollbar_cursor_active
                { 40,  40,  40, 255}, // tab_header
                { 38,  38,  38, 255}, // knob
                {100, 100, 100, 255}, // knob_cursor
                {120, 120, 120, 255}, // knob_cursor_hover
                {150, 150, 150, 255}, // knob_cursor_active
            }}},
            // white
            {{{
                { 70,  70,  70, 255}, // text
                {175, 175, 175, 255}, // window
                {175, 175, 175, 255}, // header
                {  0,   0,   0, 255}, // border
                {185, 185, 185, 255}, // button
                {170, 170, 170, 255}, // button_hover
                {160, 160, 160, 255}, // button_active
                {150, 150, 150, 255}, // toggle
                {120, 120, 120, 255}, // toggle_hover
                {175, 175, 175, 255}, // toggle_cursor
                {190, 190, 190, 255}, // select
                {175, 175, 175, 255}, // select_active
                {190, 190, 190, 255}, // slider
                { 80,  80,  80, 255}, // slider_cursor
                { 70,  70,  70, 255}, // slider_cursor_hover
                { 60,  60,  60, 255}, // slider_cursor_active
                {175, 175, 175, 255}, // property
                {150, 150, 150, 255}, // edit
                {  0,   0,   0, 255}, // edit_cursor
                {175, 175, 175, 255}, // combo
                {160, 160, 160, 255}, // chart
                { 45,  45,  45, 255}, // chart_color
                {255,   0,   0, 255}, // chart_color_highlight
                {180, 180, 180, 255}, // scrollbar
                {140, 140, 140, 255}, // scrollbar_cursor
                {150, 150, 150, 255}, // scrollbar_cursor_hover
                {160, 160, 160, 255}, // scrollbar_cursor_active
                {180, 180, 180, 255}, // tab_header
                {190, 190, 190, 255}, // knob
                { 80,  80,  80, 255}, // knob_cursor
                { 70,  70,  70, 255}, // knob_cursor_hover
                { 60,  60,  60, 255}, // knob_cursor_active
            }}},
            // red
            {{{
                {190, 190, 190, 255}, // text
                { 30,  33,  40, 215}, // window
                {181,  45,  69, 220}, // header
                { 51,  55,  67, 255}, // border
                {181,  45,  69, 255}, // button
                {190,  50,  70, 255}, // button_hover
                {195,  55,  75, 255}, // button_active
                { 51,  55,  67, 255}, // toggle
                { 45,  60,  60, 255}, // toggle_hover
                {181,  45,  69, 255}, // toggle_cursor
                { 51,  55,  67, 255}, // select
                {181,  45,  69, 255}, // select_active
                { 51,  55,  67, 255}, // slider
                {181,  45,  69, 255}, // slider_cursor
                {186,  50,  74, 255}, // slider_cursor_hover
                {191,  55,  79, 255}, // slider_cursor_active
                { 51,  55,  67, 255}, // property
                { 51,  55,  67, 225}, // edit
                {190, 190, 190, 255}, // edit_cursor
                { 51,  55,  67, 255}, // combo
                { 51,  55,  67, 255}, // chart
                {170,  40,  60, 255}, // chart_color
                {255,   0,   0, 255}, // chart_color_highlight
                { 30,  33,  40, 255}, // scrollbar
                { 64,  84,  95, 255}, // scrollbar_cursor
                { 70,  90, 100, 255}, // scrollbar_cursor_hover
                { 75,  95, 105, 255}, // scrollbar_cursor_active
                {181,  45,  69, 220}, // tab_header
                { 51,  55,  67, 255}, // knob
                {181,  45,  69, 255}, // knob_cursor
                {186,  50,  74, 255}, // knob_cursor_hover
                {191,  55,  79, 255}, // knob_cursor_active
            }}},
            // blue
            {{{
                { 20,  20,  20, 255}, // text
                {202, 212, 214, 215}, // window
                {137, 182, 224, 220}, // header
                {140, 159, 173, 255}, // border
                {137, 182, 224, 255}, // button
                {142, 187, 229, 255}, // button_hover
                {147, 192, 234, 255}, // button_active
                {177, 210, 210, 255}, // toggle
                {182, 215, 215, 255}, // toggle_hover
                {137, 182, 224, 255}, // toggle_cursor
                {177, 210, 210, 255}, // select
                {137, 182, 224, 255}, // select_active
                {177, 210, 210, 255}, // slider
                {137, 182, 224, 245}, // slider_cursor
                {142, 188, 229, 255}, // slider_cursor_hover
                {147, 193, 234, 255}, // slider_cursor_active
                {210, 210, 210, 255}, // property
                {210, 210, 210, 225}, // edit
                { 20,  20,  20, 255}, // edit_cursor
                {210, 210, 210, 255}, // combo
                {210, 210, 210, 255}, // chart
                {137, 182, 224, 255}, // chart_color
                {255,   0,   0, 255}, // chart_color_highlight
                {190, 200, 200, 255}, // scrollbar
                { 64,  84,  95, 255}, // scrollbar_cursor
                { 70,  90, 100, 255}, // scrollbar_cursor_hover
                { 75,  95, 105, 255}, // scrollbar_cursor_active
                {156, 193, 220, 255}, // tab_header
                {177, 210, 210, 255}, // knob
                {137, 182, 224, 245}, // knob_cursor
                {142, 188, 229, 255}, // knob_cursor_hover
                {147, 193, 234, 255}, // knob_cursor_active
            }}},
            // dark
            {{{
                {210, 210, 210, 255}, // text
                { 57,  67,  71, 215}, // window
                { 51,  51,  56, 220}, // header
                { 46,  46,  46, 255}, // border
                { 48,  83, 111, 255}, // button
                { 58,  93, 121, 255}, // button_hover
                { 63,  98, 126, 255}, // button_active
                { 50,  58,  61, 255}, // toggle
                { 45,  53,  56, 255}, // toggle_hover
                { 48,  83, 111, 255}, // toggle_cursor
                { 57,  67,  61, 255}, // select
                { 48,  83, 111, 255}, // select_active
                { 50,  58,  61, 255}, // slider
                { 48,  83, 111, 245}, // slider_cursor
                { 53,  88, 116, 255}, // slider_cursor_hover
                { 58,  93, 121, 255}, // slider_cursor_active
                { 50,  58,  61, 255}, // property
                { 50,  58,  61, 225}, // edit
                {210, 210, 210, 255}, // edit_cursor
                { 50,  58,  61, 255}, // combo
                { 50,  58,  61, 255}, // chart
                { 48,  83, 111, 255}, // chart_color
                {255,   0,   0, 255}, // chart_color_highlight
                { 50,  58,  61, 255}, // scrollbar
                { 48,  83, 111, 255}, // scrollbar_cursor
                { 53,  88, 116, 255}, // scrollbar_cursor_hover
                { 58,  93, 121, 255}, // scrollbar_cursor_active
                { 48,  83, 111, 255}, // tab_header
                { 50,  58,  61, 255}, // knob
                { 48,  83, 111, 245}, // knob_cursor
                { 53,  88, 116, 255}, // knob_cursor_hover
                { 58,  93, 121, 255}, // knob_cursor_active
            }}},
            // dracula
            {{{
                {248, 248, 242, 255}, // text
                { 40,  42,  54, 255}, // window
                { 68,  71,  90, 255}, // header
                { 68,  71,  90, 255}, // border
                { 68,  71,  90, 255}, // button
                { 98, 114, 164, 255}, // button_hover
                {189, 147, 249, 255}, // button_active
                { 68,  71,  90, 255}, // toggle
                { 98, 114, 164, 255}, // toggle_hover
                {255, 121, 198, 255}, // toggle_cursor
                { 68,  71,  90, 255}, // select
                { 98, 114, 164, 255}, // select_active
                { 40,  42,  54, 255}, // slider
                { 68,  71,  90, 255}, // slider_cursor
                { 98, 114, 164, 255}, // slider_cursor_hover
                { 98, 114, 164, 255}, // slider_cursor_active
                { 68,  71,  90, 255}, // property
                { 68,  71,  90, 255}, // edit
                {248, 248, 242, 255}, // edit_cursor
                { 68,  71,  90, 255}, // combo
                { 68,  71,  90, 255}, // chart
                { 98, 114, 164, 255}, // chart_color
                {189, 147, 249, 255}, // chart_color_highlight
                { 40,  42,  54, 255}, // scrollbar
                { 68,  71,  90, 255}, // scrollbar_cursor
                { 98, 114, 164, 255}, // scrollbar_cursor_hover
                {189, 147, 249, 255}, // scrollbar_cursor_active
                { 68,  71,  90, 255}, // tab_header
                { 40,  42,  54, 255}, // knob
                { 68,  71,  90, 255}, // knob_cursor
                { 98, 114, 164, 255}, // knob_cursor_hover
                { 98, 114, 164, 255}, // knob_cursor_active
            }}},
            // catppuccin_latte
            {{{
                { 76,  79, 105, 255}, // text
                {239, 241, 245, 255}, // window
                {230, 233, 239, 255}, // header
                {230, 233, 239, 255}, // border
                {204, 208, 218, 255}, // button
                {124, 127, 147,  55}, // button_hover
                {156, 160, 176, 255}, // button_active
                {172, 176, 190, 255}, // toggle
                {124, 127, 147,  55}, // toggle_hover
                {223, 142,  29, 255}, // toggle_cursor
                {204, 208, 218, 255}, // select
                {156, 160, 176, 255}, // select_active
                {188, 192, 204, 255}, // slider
                { 23, 146, 153, 255}, // slider_cursor
                { 23, 146, 153, 255}, // slider_cursor_hover
                { 23, 146, 153, 255}, // slider_cursor_active
                {204, 208, 218, 255}, // property
                {204, 208, 218, 255}, // edit
                {136,  57, 239, 255}, // edit_cursor
                {204, 208, 218, 255}, // combo
                {204, 208, 218, 255}, // chart
                { 23, 146, 153, 255}, // chart_color
                {136,  57, 239, 255}, // chart_color_highlight
                {204, 208, 218, 255}, // scrollbar
                {156, 160, 176, 255}, // scrollbar_cursor
                {136,  57, 239, 255}, // scrollbar_cursor_hover
                {136,  57, 239, 255}, // scrollbar_cursor_active
                {204, 208, 218, 255}, // tab_header
                {188, 192, 204, 255}, // knob
                {234, 118, 203, 255}, // knob_cursor
                {234, 118, 203, 255}, // knob_cursor_hover
                {234, 118, 203, 255}, // knob_cursor_active
            }}},
            // catppuccin_frappe
            {{{
                {198, 208, 245, 255}, // text
                { 48,  52,  70, 255}, // window
                { 41,  44,  60, 255}, // header
                { 41,  44,  60, 255}, // border
                { 65,  69,  89, 255}, // button
                {131, 139, 167, 255}, // button_hover
                {115, 121, 148, 255}, // button_active
                { 98, 104, 128, 255}, // toggle
                {148, 156, 187, 255}, // toggle_hover
                {244, 184, 228, 255}, // toggle_cursor
                { 65,  69,  89, 255}, // select
                {115, 121, 148, 255}, // select_active
                { 81,  87, 109, 255}, // slider
                {166, 209, 137, 255}, // slider_cursor
                {166, 209, 137, 255}, // slider_cursor_hover
                {166, 209, 137, 255}, // slider_cursor_active
                { 65,  69,  89, 255}, // property
                { 65,  69,  89, 255}, // edit
                {244, 184, 228, 255}, // edit_cursor
                { 65,  69,  89, 255}, // combo
                { 65,  69,  89, 255}, // chart
                {186, 187, 241, 255}, // chart_color
                {244, 184, 228, 255}, // chart_color_highlight
                { 65,  69,  89, 255}, // scrollbar
                {115, 121, 148, 255}, // scrollbar_cursor
                {186, 187, 241, 255}, // scrollbar_cursor_hover
                {186, 187, 241, 255}, // scrollbar_cursor_active
                { 65,  69,  89, 255}, // tab_header
                { 81,  87, 109, 255}, // knob
                {244, 184, 228, 255}, // knob_cursor
                {244, 184, 228, 255}, // knob_cursor_hover
                {244, 184, 228, 255}, // knob_cursor_active
            }}},
            // catppuccin_macchiato
            {{{
                {202, 211, 245, 255}, // text
                { 36,  39,  58, 255}, // window
                { 30,  32,  48, 255}, // header
                { 30,  32,  48, 255}, // border
                { 54,  58,  79, 255}, // button
                {128, 135, 162, 255}, // button_hover
                {110, 115, 141, 255}, // button_active
                { 91,  96, 120, 255}, // toggle
                {147, 154, 183, 255}, // toggle_hover
                {238, 212, 159, 255}, // toggle_cursor
                { 54,  58,  79, 255}, // select
                {110, 115, 141, 255}, // select_active
                { 73,  77, 100, 255}, // slider
                {166, 218, 149, 255}, // slider_cursor
                {166, 218, 149, 255}, // slider_cursor_hover
                {166, 218, 149, 255}, // slider_cursor_active
                { 54,  58,  79, 255}, // property
                { 54,  58,  79, 255}, // edit
                {245, 189, 230, 255}, // edit_cursor
                { 54,  58,  79, 255}, // combo
                { 54,  58,  79, 255}, // chart
                {183, 189, 248, 255}, // chart_color
                {238, 212, 159, 255}, // chart_color_highlight
                { 54,  58,  79, 255}, // scrollbar
                {110, 115, 141, 255}, // scrollbar_cursor
                {183, 189, 248, 255}, // scrollbar_cursor_hover
                {183, 189, 248, 255}, // scrollbar_cursor_active
                { 54,  58,  79, 255}, // tab_header
                { 73,  77, 100, 255}, // knob
                {245, 189, 230, 255}, // knob_cursor
                {245, 189, 230, 255}, // knob_cursor_hover
                {245, 189, 230, 255}, // knob_cursor_active
            }}},
            // catppuccin_mocha
            {{{
                {205, 214, 244, 255}, // text
                { 30,  30,  46, 255}, // window
                { 24,  24,  37, 255}, // header
                { 24,  24,  37, 255}, // border
                { 49,  50,  68, 255}, // button
                {127, 132, 156, 255}, // button_hover
                {108, 112, 134, 255}, // button_active
                { 88,  91, 112, 255}, // toggle
                {147, 153, 178, 255}, // toggle_hover
                {180, 190, 254, 255}, // toggle_cursor
                { 49,  50,  68, 255}, // select
                {108, 112, 134, 255}, // select_active
                { 69,  71,  90, 255}, // slider
                {166, 227, 161, 255}, // slider_cursor
                {166, 227, 161, 255}, // slider_cursor_hover
                {166, 227, 161, 255}, // slider_cursor_active
                { 49,  50,  68, 255}, // property
                { 49,  50,  68, 255}, // edit
                {180, 190, 254, 255}, // edit_cursor
                { 49,  50,  68, 255}, // combo
                { 49,  50,  68, 255}, // chart
                {180, 190, 254, 255}, // chart_color
                {245, 194, 231, 255}, // chart_color_highlight
                { 49,  50,  68, 255}, // scrollbar
                {108, 112, 134, 255}, // scrollbar_cursor
                {180, 190, 254, 255}, // scrollbar_cursor_hover
                {245, 194, 231, 255}, // scrollbar_cursor_active
                { 49,  50,  68, 255}, // tab_header
                { 69,  71,  90, 255}, // knob
                {245, 194, 231, 255}, // knob_cursor
                {245, 194, 231, 255}, // knob_cursor_hover
                {245, 194, 231, 255}, // knob_cursor_active
            }}},
        }};
    }

    /**
     * @brief Returns the color table of a theme, to apply as it is (nkx::set_theme) or to change first and then
     * apply (nkx::set_style_colors).
     * @param t The theme.
     */
    [[nodiscard]] constexpr color_table theme_colors(theme_preset t) noexcept {
        return detail::theme_tables[static_cast <std::size_t>(t)];
    }

    /**
     * @brief Rebuilds the whole style from a color table (Nuklear's nk_style_from_table).
     *
     * Everything is reset, not only colors: rounding, padding, borders and style images return to Nuklear's
     * defaults; only the font is kept. So apply a theme first and your own style changes after it, and not while
     * an nkx::style_scope or nkx_style_override is active (it would restore its saved values over the new style).
     *
     * @param ctx The context whose style is rebuilt.
     * @param colors The 32 colors; copied, not kept.
     * @see nkx::set_theme, nkx::theme_colors
     */
    inline void set_style_colors(context_ref ctx, const color_table& colors) {
        std::array <struct nk_color, NK_COLOR_COUNT> table{};
        for (std::size_t i = 0; i < table.size(); ++i) {
            table[i] = colors.colors[i];
        }
        nk_style_from_table(ctx.native(), table.data());
    }

    /**
     * @brief Applies a theme: nkx::set_style_colors() with the theme's table.
     *
     * Like nkx::set_style_colors(), it resets the whole style except the font. theme_preset::standard gives the
     * same style as Nuklear's nk_style_default().
     *
     * @param ctx The context whose style is rebuilt.
     * @param t The theme.
     */
    inline void set_theme(context_ref ctx, theme_preset t) {
        set_style_colors(ctx, theme_colors(t));
    }
}
