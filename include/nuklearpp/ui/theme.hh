#pragma once

/**
 * @file theme.hh
 * @brief The toolkit theme: the colors and metrics the toolkit's default painters draw with.
 *
 * Every slot is derived from the nk_style in effect when painting, unless it is set. So nkx::set_theme and a window's
 * nkx_style_override reach the toolkit's widgets with no extra step, and the toolkit's look can't drift from
 * Nuklear's. The application sets overrides on the context (context::set_theme_overrides); nkx_ui_theme_override
 * layers more for a part of the UI. Painters receive the theme resolved (resolved_theme). Engines' painters may
 * ignore it and use their own exact look.
 */

#include <nuklearpp/color.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/nuklear.hh>

#include <nuklearpp_ui_export.h>

#include <optional>

namespace nkx::ui {
    /**
     * @brief Overrides of the toolkit's look. An unset slot is derived from the current nk_style when painting, as
     * each slot's comment says (`<-` the style's field it comes from), so nkx::set_theme and a window's
     * nkx_style_override reach toolkit widgets with no extra step.
     *
     * Where a slot is derived from a style item that may be an image ("a color item, else ..."), the fallback applies
     * when the item isn't a plain color.
     *
     * @code
     * ui.set_theme_overrides({.menu_highlight = nk_rgb(0, 0, 128), .menu_highlight_text = nk_rgb(255, 255, 255)});
     * nkx_ui_theme_override(ui, {.separator = nk_rgb(255, 0, 0)}) { ... }
     * @endcode
     */
    struct NKX_UI_EXPORT theme {
        // Menus (popups and the menu bar)
        /// A popup's background <- contextual_button.normal (a color item, else window.background).
        std::optional<nkx::color> menu_background{};
        std::optional<nkx::color> menu_text{};           ///< Items' and titles' text <- contextual_button.text_normal.
        /// The highlighted item's or lit title's background <- contextual_button.hover (a color item, else menu_text).
        std::optional<nkx::color> menu_highlight{};
        std::optional<nkx::color> menu_highlight_text{}; ///< Highlighted text <- contextual_button.text_hover.
        /// Disabled items' text <- menu_text faded by contextual_button.disabled_factor.
        std::optional<nkx::color> disabled_text{};
        std::optional<nkx::color> separator{};           ///< Menu separators <- window.border_color.
        std::optional<nkx::color> popup_border{};        ///< A popup's border <- window.menu_border_color.

        // Tabs, lists, dividers
        /// The current tab, joined to its page <- window.fixed_background (a color item, else window.background).
        std::optional<nkx::color> tab_active{};
        /// The other tabs <- tab.background (a color item, else button.normal, else as tab_active's default).
        std::optional<nkx::color> tab_inactive{};
        std::optional<nkx::color> tab_text{};          ///< Tabs' labels <- tab.text.
        /// Selected list rows' background <- selectable.normal_active (a color item, else menu_highlight).
        std::optional<nkx::color> selection{};
        std::optional<nkx::color> selection_text{};    ///< Selected rows' text <- selectable.text_normal_active.
        std::optional<nkx::color> list_text{};         ///< Rows' and status bar text <- text.color.
        /// List headers' background <- button.normal (a color item, else as tab_active's default).
        std::optional<nkx::color> header_background{};
        std::optional<nkx::color> header_text{};       ///< List headers' text <- button.text_normal.
        /// Splitter grips, tab and status bar lines, header dividers <- window.border_color.
        std::optional<nkx::color> divider{};
        std::optional<nkx::color> focus_ring{};        ///< The keyboard focus's ring <- text.color.
        // Scroll bars (the toolkit's: nkx::ui::scrollbar_painter)
        std::optional<nkx::color> scrollbar_track{};   ///< The track <- divider.
        std::optional<nkx::color> scrollbar_thumb{};   ///< The thumb and the arrows' boxes <- header_background.
        std::optional<nkx::color> scrollbar_arrow{};   ///< The arrows <- header_text.

        // Framed windows
        /// The active window's caption <- window.header.active (a color item, else caption_inactive).
        std::optional<nkx::color> caption_active{};
        /// Inactive windows' captions <- window.header.normal (a color item, else as tab_active's default).
        std::optional<nkx::color> caption_inactive{};
        std::optional<nkx::color> caption_text_active{};   ///< The active caption's text <- window.header.label_active.
        std::optional<nkx::color> caption_text_inactive{}; ///< Inactive captions' text <- window.header.label_normal.
        std::optional<nkx::color> frame{};                 ///< Frame lines and move outlines <- window.border_color.

        // Message box icons: fixed defaults (nk_style has nothing alike)
        std::optional<nkx::color> message_info{};    ///< The information icon; default blue (40, 110, 220).
        std::optional<nkx::color> message_warning{}; ///< The warning icon; default amber (230, 160, 20).
        std::optional<nkx::color> message_error{};   ///< The error icon; default red (210, 40, 40).

        // Metrics, in pixels
        /// A menu item's height <- the font's height + contextual_button.padding.y * 2.
        std::optional<float> menu_item_height{};
        std::optional<float> menu_item_padding{};  ///< Left and right of an item's text <- contextual_button.padding.x.
        std::optional<float> separator_height{};   ///< A menu separator's height <- half the font's height, at least 3.
        std::optional<float> popup_border_width{}; ///< A popup's border <- window.menu_border.

        /// Returns these overrides with `over`'s set slots replacing them.
        [[nodiscard]] theme merged(const theme& over) const;
    };

    /// Every slot of the theme, resolved: an override where one is set, else derived from the style (see theme).
    struct resolved_theme {
        nkx::color menu_background;     ///< See theme::menu_background.
        nkx::color menu_text;           ///< See theme::menu_text.
        nkx::color menu_highlight;      ///< See theme::menu_highlight.
        nkx::color menu_highlight_text; ///< See theme::menu_highlight_text.
        nkx::color disabled_text;       ///< See theme::disabled_text.
        nkx::color separator;           ///< See theme::separator.
        nkx::color popup_border;        ///< See theme::popup_border.
        nkx::color tab_active;          ///< See theme::tab_active.
        nkx::color tab_inactive;        ///< See theme::tab_inactive.
        nkx::color tab_text;            ///< See theme::tab_text.
        nkx::color selection;           ///< See theme::selection.
        nkx::color selection_text;      ///< See theme::selection_text.
        nkx::color list_text;           ///< See theme::list_text.
        nkx::color header_background;   ///< See theme::header_background.
        nkx::color header_text;         ///< See theme::header_text.
        nkx::color divider;             ///< See theme::divider.
        nkx::color focus_ring;          ///< See theme::focus_ring.
        nkx::color scrollbar_track;     ///< See theme::scrollbar_track.
        nkx::color scrollbar_thumb;     ///< See theme::scrollbar_thumb.
        nkx::color scrollbar_arrow;     ///< See theme::scrollbar_arrow.
        nkx::color caption_active;      ///< See theme::caption_active.
        nkx::color caption_inactive;    ///< See theme::caption_inactive.
        nkx::color caption_text_active; ///< See theme::caption_text_active.
        nkx::color caption_text_inactive; ///< See theme::caption_text_inactive.
        nkx::color frame;               ///< See theme::frame.
        nkx::color message_info;        ///< See theme::message_info.
        nkx::color message_warning;     ///< See theme::message_warning.
        nkx::color message_error;       ///< See theme::message_error.
        float menu_item_height;         ///< See theme::menu_item_height.
        float menu_item_padding;        ///< See theme::menu_item_padding.
        float separator_height;         ///< See theme::separator_height.
        float popup_border_width;       ///< See theme::popup_border_width.
    };

    /**
     * @brief Resolves theme overrides against a context's current style and font.
     * @param overrides The overrides; unset slots are derived.
     * @param ctx The context whose current style (and its font) the derived slots come from.
     * @return Every slot, resolved.
     */
    [[nodiscard]] NKX_UI_EXPORT resolved_theme resolve(const theme& overrides, context_ref ctx);
    /// As resolve(), from a given Nuklear style instead of the context's current one.
    [[nodiscard]] NKX_UI_EXPORT resolved_theme resolve_style(const theme& overrides, const struct nk_style& style);
}
