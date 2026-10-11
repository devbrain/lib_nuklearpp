#pragma once

/**
 * @file icon_view.hh
 * @brief Icon views: items shown as icons with titles under them, at their own places or on a grid, selected by a
 * press, activated by a double click or Enter, scrolled by the toolkit's scroll bars, and optionally dragged
 * (docs/design/toolkit.md §7.7)
 *
 * The look is the widget painter's (how a title wraps, its padding, its font, a selected and a focused item); the
 * view's geometry is its options (the arrangement, the cell, where the icon and the title sit), which differ between
 * views of one look.
 *
 * Two forms. The widget, inside a window: `nkx::ui::icon_view(ui, name, state, items, bounds)` handles the mouse
 * and the keyboard and paints. The parts, for applications that route the mouse themselves (a window manager, a
 * desktop under every window): `state.lay_out(...)`, `state.update(...)`, `state.paint(...)`.
 */

#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/scrollbar.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nkx::ui {
    class widget_painter;

    enum class icon_arrangement : std::uint8_t {
        positioned, ///< each item at its own position (icon_item::position)
        rows,       ///< a grid filled row by row, as wide as the view
        columns,    ///< a grid filled column by column, as tall as the view
    };

    /// An item of an icon view (its images are copied when laid out: they need to live only through lay_out)
    struct icon_item {
        std::string_view title;
        // The images by value (§26.5): a caller keeps no vector of images for the items to point into
        nkx::optional<struct nk_image> icon{};          ///< icon_size square
        nkx::optional<struct nk_image> selected_icon{}; ///< drawn when selected in an active view (none: `icon`)
        nkx::optional<struct nk_image> overlay{};       ///< drawn over the icon (a shortcut's arrow)
        nkx::point position{};                     ///< icon_arrangement::positioned: in the content, unscrolled
    };

    /// How icon_view_state::update(ui, ...) reads the mouse
    struct icon_view_input {
        /// A right press selects as a left one does (before a context menu), held while the right button is; the
        /// scroll bars stay the left button's
        bool right_press{false};
    };

    struct icon_view_options {
        icon_arrangement arrangement{icon_arrangement::rows};
        nkx::size cell{75, 75};      ///< a grid's spacing
        float icon_size{32};
        /// From an item's position (positioned) or its cell's corner (grids) to its icon; a grid's default (NAN):
        /// centered across the cell, 2 down
        nkx::point icon_offset{NAN, NAN};
        float title_gap{4};               ///< from the icon's bottom to its title's box
        float title_center{NAN};          ///< from the icon's left to its title's center (default: half the icon)
        float title_width{0};             ///< what titles wrap to (0: the cell's width less 4)
        bool wrap{true};                  ///< titles wrap at spaces (else one line)
        bool movable{false};              ///< items can be dragged (state.moved reports where to)
        /// A press on no item clears the selection (Windows 95's views); false keeps it (Windows 3.1's Program
        /// Manager): `bare` is reported either way
        bool bare_clears{true};
        /// Scroll bars over the view's edges (Windows 3.1's overlap the client area's frame lines by 1); the bars'
        /// thickness is the scroll bar painter's
        float bar_overlap{0};
        scrollbar_options bars{};         ///< its scroll bars' (live_thumb off: Program Manager's)
        bool scrollbars{true};            ///< scroll bars when the content doesn't fit (a desktop has none)
        float scroll_line{0};             ///< what an arrow scrolls (0: a quarter of the cell)
        std::optional<nkx::color> text{}; ///< the titles' color (a desktop's contrasts with its background)
        float height{0};                  ///< the row form's height (0: the rest of the window), as a list's (§32.6)
    };

    /// What the painter says about an icon view's look
    struct icon_view_metrics {
        font_ref font{}; ///< the titles' (default: the context's)
        float title_pad_x{3};    ///< a title's box around its text, left and right
        float title_pad_y{0};    ///< and its extra height, under the text
    };

    /// What the painter is told to draw an item
    struct icon_item_view {
        nkx::rect icon{};
        const struct nk_image* image{nullptr};
        const struct nk_image* overlay{nullptr};
        nkx::rect title{};          ///< its box
        std::span<const std::string> lines;
        float center_x{0};               ///< where its lines are centered
        bool selected{false};
        bool active{false};              ///< its view is the active one (a selection shows fully)
        bool focused{false};             ///< the keyboard's focus is on the item
        bool dragged{false};             ///< it is being dragged (drawn at the mouse)
        std::optional<nkx::color> text{};
        font_ref font{};
    };

    /// What happened in an icon view: icon_view_state's events, set when it is updated (by icon_view, or its
    /// update), lasting until the next update (§32.5)
    struct icon_view_events {
        std::optional<int> pressed{};    ///< an item pressed (and selected)
        std::optional<int> clicked{};    ///< pressed and released without moving
        std::optional<int> activated{};  ///< double-clicked, or Enter
        bool bare{false};   ///< a press on no item (the selection is cleared)
        /// A dragged item let go: its index and how far it moved
        std::optional<std::pair<int, nkx::point>> moved{};
        bool scrolled{false};
    };

    /// How icon_view_state::paint draws the view: `active`, it is the active one (its selection shows so);
    /// `focused`, the keyboard is on it
    struct icon_view_paint_options {
        bool active{false};
        bool focused{false};
    };

    /**
     * @brief An icon view's state: its selection, its scroll bars, a drag, its items' layout as last laid out, and
     * what happened when it was last updated (its icon_view_events: `state.activated`, ...). Plain data the caller
     * keeps.
     */
    class NKX_UI_EXPORT icon_view_state : public icon_view_events {
        public:
            int selected{-1};

            /// Lays the items out in `client` (screen coordinates) for this frame: their icons and titles, the scroll
            /// bars the content needs and their ranges. `painter`, `theme`, `font`: the look (the context's:
            /// lay_out(ui, ...)). A selection or a held press past the items is dropped; a dragged item let go is
            /// drawn where it was dropped until this is called again (with its new position)
            void lay_out(const widget_painter& painter, const resolved_theme& theme, font_ref font,
                         std::span<const icon_item> items, nkx::rect client, const icon_view_options& options,
                         const scrollbar_metrics& bars);
            void lay_out(const context& ui, std::span<const icon_item> items, nkx::rect client,
                         const icon_view_options& options);

            /// The mouse: `pressed` and `double_click` this frame, `down` held, `wheel` notches; call it every frame
            /// (held scroll arrows repeat by frames). A press while one is held ends the held one first. Its events
            /// are the state's (`activated`, `clicked`, ...) until the next update
            void update(nkx::point mouse, bool pressed, bool double_click, bool down, nkx::point wheel = {0, 0});
            /// The mouse through the toolkit's rules (docs/design/toolkit.md §22.3), inside the window being built:
            /// presses and the wheel where the window shows and nothing covers it; a held press cancelled under a
            /// modal or in a disabled scope (nkx::ui::icon_view is this, the keyboard and the paint)
            void update(context& ui, const icon_view_input& input = {});
            /// For a view of window `window` updated outside it (a desktop, before its window is built): with no panel
            /// being built, the rules by the window's name (nkx::ui::covered, nkx::ui::blocked_by_modal), without the
            /// visible part or a disabled scope
            void update(context& ui, std::string_view window, const icon_view_input& input = {});

            /// The keyboard's moves: the arrows to the next cell that way on a grid (stopping at its edges), to the
            /// nearest item that way when positioned; Home and End; true if the selection moved (it scrolls into
            /// view)
            bool step(int dx, int dy);
            bool step_to(int index);

            /// Paints the items and the scroll bars (not the view's background)
            void paint(const context& ui, const nkx::canvas& c, const icon_view_paint_options& options = {}) const;
            void paint(const widget_painter& painter, const scrollbar_painter& bars, const resolved_theme& theme,
                       const nkx::canvas& c, const icon_view_paint_options& options = {}) const;

            /// The item whose icon or title is under `p`, or -1 (the topmost: the last)
            [[nodiscard]] int item_at(nkx::point p) const;
            /// Where the items show: the client area less the scroll bars
            [[nodiscard]] nkx::rect view() const noexcept { return m_view; }
            /// Item `i`'s icon and title box, on the screen
            [[nodiscard]] nkx::rect icon_rect(int i) const;
            [[nodiscard]] nkx::rect title_rect(int i) const;
            [[nodiscard]] bool on_scrollbar(nkx::point p) const;
            /// A press on a scroll bar or an item is held
            [[nodiscard]] bool captured() const noexcept;
            /// Lets a held press go without its release: no click, no move, no scrolling past what it did (the
            /// widget calls it while disabled: docs/design/toolkit.md §16.2)
            void cancel() noexcept;
            [[nodiscard]] scrollbar_state& vertical() noexcept { return m_vbar; }
            [[nodiscard]] scrollbar_state& horizontal() noexcept { return m_hbar; }

        private:
            /// update(mouse, ...)'s work: the events
            [[nodiscard]] icon_view_events read(nkx::point mouse, bool pressed, bool double_click, bool down,
                                                nkx::point wheel);
            friend icon_view_events read_view_mouse(context& ui, icon_view_state& state, bool takes, bool bar_held,
                                                    const icon_view_input& input);

            struct placed {
                nkx::rect icon{};          ///< unscrolled, from the client's corner
                nkx::rect title{};
                float center_x{0};
                std::vector<std::string> lines;
                std::optional<struct nk_image> image;
                std::optional<struct nk_image> selected_image;
                std::optional<struct nk_image> overlay;
            };
            [[nodiscard]] nkx::point scroll() const noexcept;
            void scroll_into_view(int i);

            std::vector<placed> m_items;
            icon_view_options m_options;
            scrollbar_metrics m_bars;
            const struct nk_user_font* m_font{nullptr};
            struct nk_rect m_client{};
            struct nk_rect m_view{};
            struct nk_rect m_vbar_rect{};
            struct nk_rect m_hbar_rect{};
            struct nk_rect m_corner{};
            scrollbar_state m_vbar{scroll_axis::vertical};
            scrollbar_state m_hbar{scroll_axis::horizontal};
            int m_columns{1};
            int m_rows{1};
            // A press on an item: held, maybe dragging it
            int m_pressed{-1};
            struct nk_vec2 m_press{};
            struct nk_vec2 m_drag{};
            bool m_moved{false};
            int m_dropped{-1}; ///< a dragged item let go: drawn at m_drag until laid out again
            bool m_on_bar{false};
    };

    /**
     * The widget: an icon view at `bounds` (screen coordinates) in the window being built, kept under `name` for the
     * keyboard's focus. It takes the mouse where no window above covers it (an inactive window's view too), the
     * arrows, Home, End and Enter when focused, and paints its items and scroll bars (its background is the
     * application's): active when its window is the active one, focused when the keyboard's focus is on it.
     */
    NKX_UI_EXPORT void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                                 nkx::rect bounds, const icon_view_options& options = {});
    /// The same with its state kept under `name` in the current window (docs/design/toolkit.md §21.2): its events
    /// are icon_view_state_of(ui, name)'s
    NKX_UI_EXPORT void icon_view(context& ui, id name, std::span<const icon_item> items, nkx::rect bounds,
                                 const icon_view_options& options = {});
    /// The row forms, as lists, trees and property grids are laid out: in the next row, `options.height` tall (0: the
    /// rest of the window) and as wide as the window's content (§32.6)
    NKX_UI_EXPORT void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                                 const icon_view_options& options = {});
    NKX_UI_EXPORT void icon_view(context& ui, id name, std::span<const icon_item> items,
                                 const icon_view_options& options = {});
    /// The kept state of icon view `name` in the current window (its selection, its scroll)
    [[nodiscard]] NKX_UI_EXPORT icon_view_state& icon_view_state_of(context& ui, id name);
}
