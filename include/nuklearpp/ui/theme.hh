#pragma once

/**
 * @file theme.hh
 * @brief The toolkit theme: the colors and metrics the default painter draws with. Every slot is derived from the
 * nk_style in effect when painting unless it is set (docs/design/toolkit.md §6.2).
 */

#include <nuklearpp/context.hh>
#include <nuklearpp/nuklear.hh>

#include <nuklearpp_ui_export.h>

#include <optional>

namespace nkx::ui {
    /**
     * @brief Overrides of the toolkit's look. An unset slot is derived from the current nk_style, so
     * nkx::set_theme and a window's nkx_style_override reach toolkit widgets with no extra step.
     *
     * @code
     * ui.set_theme_overrides({.menu_highlight = nk_rgb(0, 0, 128), .menu_highlight_text = nk_rgb(255, 255, 255)});
     * nkx_ui_theme_override(ui, {.separator = nk_rgb(255, 0, 0)}) { ... }
     * @endcode
     */
    struct NKX_UI_EXPORT theme {
        // Menus (popups and the menu bar)
        std::optional<struct nk_color> menu_background{};     ///< <- contextual_button.normal (a color item, else window.background)
        std::optional<struct nk_color> menu_text{};           ///< <- contextual_button.text_normal
        std::optional<struct nk_color> menu_highlight{};      ///< <- contextual_button.hover (a color item, else menu_text)
        std::optional<struct nk_color> menu_highlight_text{}; ///< <- contextual_button.text_hover
        std::optional<struct nk_color> disabled_text{};       ///< <- menu_text faded by contextual_button.disabled_factor
        std::optional<struct nk_color> separator{};           ///< <- window.border_color
        std::optional<struct nk_color> popup_border{};        ///< <- window.menu_border_color

        // Tabs, lists, dividers
        /// The current tab, joined to its page <- window.fixed_background (a color item, else window.background)
        std::optional<struct nk_color> tab_active{};
        std::optional<struct nk_color> tab_inactive{};      ///< <- tab.background (a color item, else button.normal)
        std::optional<struct nk_color> tab_text{};          ///< <- tab.text
        std::optional<struct nk_color> selection{};         ///< selected list rows <- selectable.normal_active
        std::optional<struct nk_color> selection_text{};    ///< <- selectable.text_normal_active
        std::optional<struct nk_color> list_text{};         ///< <- text.color
        std::optional<struct nk_color> header_background{}; ///< list headers <- button.normal
        std::optional<struct nk_color> header_text{};       ///< <- button.text_normal
        std::optional<struct nk_color> divider{};           ///< splitter grips, separators, header lines <- window.border_color
        std::optional<struct nk_color> focus_ring{};        ///< <- text.color
        // Scroll bars (the toolkit's: nkx::ui::scrollbar_painter)
        std::optional<struct nk_color> scrollbar_track{};   ///< <- divider
        std::optional<struct nk_color> scrollbar_thumb{};   ///< the thumb and the arrows' boxes <- header_background
        std::optional<struct nk_color> scrollbar_arrow{};   ///< the arrows <- header_text

        // Framed windows
        std::optional<struct nk_color> caption_active{};        ///< <- window.header.active (a color item, else header.normal)
        std::optional<struct nk_color> caption_inactive{};      ///< <- window.header.normal (a color item, else window.background)
        std::optional<struct nk_color> caption_text_active{};   ///< <- window.header.label_active
        std::optional<struct nk_color> caption_text_inactive{}; ///< <- window.header.label_normal
        std::optional<struct nk_color> frame{};                 ///< frame lines and move outlines <- window.border_color

        // Message box icons: fixed defaults (nk_style has nothing alike)
        std::optional<struct nk_color> message_info{};    ///< blue
        std::optional<struct nk_color> message_warning{}; ///< amber
        std::optional<struct nk_color> message_error{};   ///< red

        // Metrics, in UI units
        std::optional<float> menu_item_height{};   ///< <- font height + contextual_button.padding.y * 2
        std::optional<float> menu_item_padding{};  ///< left and right of an item's text <- contextual_button.padding.x
        std::optional<float> separator_height{};   ///< <- half the font height, at least 3
        std::optional<float> popup_border_width{}; ///< <- window.menu_border

        /// These overrides with `over`'s set slots replacing them
        [[nodiscard]] theme merged(const theme& over) const;
    };

    /// Every slot of the theme, resolved
    struct resolved_theme {
        struct nk_color menu_background;
        struct nk_color menu_text;
        struct nk_color menu_highlight;
        struct nk_color menu_highlight_text;
        struct nk_color disabled_text;
        struct nk_color separator;
        struct nk_color popup_border;
        struct nk_color tab_active;
        struct nk_color tab_inactive;
        struct nk_color tab_text;
        struct nk_color selection;
        struct nk_color selection_text;
        struct nk_color list_text;
        struct nk_color header_background;
        struct nk_color header_text;
        struct nk_color divider;
        struct nk_color focus_ring;
        struct nk_color scrollbar_track;
        struct nk_color scrollbar_thumb;
        struct nk_color scrollbar_arrow;
        struct nk_color caption_active;
        struct nk_color caption_inactive;
        struct nk_color caption_text_active;
        struct nk_color caption_text_inactive;
        struct nk_color frame;
        struct nk_color message_info;
        struct nk_color message_warning;
        struct nk_color message_error;
        float menu_item_height;
        float menu_item_padding;
        float separator_height;
        float popup_border_width;
    };

    /// `overrides` resolved against the context's current style (and its font)
    [[nodiscard]] NKX_UI_EXPORT resolved_theme resolve(const theme& overrides, context_ref ctx);
}
