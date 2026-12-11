#pragma once

/**
 * @file icon_view.hh
 * @brief Icon views: items shown as icons with titles under them, at their own places or on a grid, selected by a
 * press, activated by a double click or Enter, scrolled by the toolkit's scroll bars, and optionally dragged.
 *
 * The look is the widget painter's (how a title wraps, its padding, its font, how a selected and a focused item are
 * drawn: widget_painter::icon_metrics, icon_title_lines and icon_item). The view's geometry is its
 * icon_view_options (the arrangement, the cell, where the icon and the title sit), which differ between views of
 * one look (a desktop and a folder window, say).
 *
 * The behavior is icon_view_state's: a press selects an item (a press on no item clears the selection, unless
 * icon_view_options::bare_clears is off), a release without moving is a click, a double click or Enter activates,
 * a movable item can be dragged and its move is reported when it is let go; the arrows step through the items, Home
 * and End go to the first and last, and the selection scrolls into view. When the content doesn't fit, the view
 * shows the toolkit's scroll bars (with a corner between two of them). Events are fields of the state
 * (icon_view_events), set when the view is updated and lasting until the next update.
 *
 * Two forms:
 * - the widget, inside a window: nkx::ui::icon_view(ui, name, state, items, bounds) lays the items out, handles
 *   the mouse and the keyboard and paints;
 * - the parts, for applications that route the mouse themselves (a window manager, a desktop under every window):
 *   icon_view_state::lay_out, icon_view_state::update, icon_view_state::paint.
 *
 * @code
 * std::vector<nkx::ui::icon_item> items{{.title = "Notepad", .icon = notepad_image}, {.title = "Clock"}};
 * nkx::ui::icon_view(ui, "files", view_state, items, bounds, {.cell = {75, 75}});
 * if (view_state.activated) {
 *     open(*view_state.activated);   // a double click, or Enter
 * }
 * @endcode
 */

#include <nuklearpp/image_ref.hh>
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

    /// How an icon view places its items.
    enum class icon_arrangement : std::uint8_t {
        positioned, ///< Each item at its own position (icon_item::position); the content spans the items.
        rows,       ///< A grid filled row by row, as wide as the view; it scrolls vertically.
        columns,    ///< A grid filled column by column, as tall as the view; it scrolls horizontally.
    };

    /**
     * @brief An item of an icon view.
     *
     * Its title and images are copied when the view is laid out, so they need to live only through
     * icon_view_state::lay_out (or the nkx::ui::icon_view call).
     */
    struct icon_item {
        std::string_view title;                         ///< The text under the icon; wrapped as the options say.
        // The images are held by value, so a caller keeps no vector of images for the items to point into
        nkx::optional<image_ref> icon{};                ///< The picture, drawn icon_size square; none by default.
        /// The picture drawn instead of `icon` while the item is selected in the active view; none: `icon`.
        nkx::optional<image_ref> selected_icon{};
        nkx::optional<image_ref> overlay{};             ///< A picture drawn over the icon (a shortcut's arrow).
        /// With icon_arrangement::positioned, the item's place in the content (unscrolled, from the view's top
        /// left corner, in pixels); its icon is at this point plus icon_view_options::icon_offset. Ignored on a grid.
        nkx::point position{};
    };

    /// How icon_view_state::update(ui, ...) reads the mouse.
    struct icon_view_input {
        /// A right press selects as a left one does (before a context menu), held while the right button is (its
        /// click is reported on the right button's release); the scroll bars stay the left button's.
        bool right_press{false};
    };

    /**
     * @brief An icon view's geometry and behavior: the arrangement, the cell, where icons and titles sit, dragging,
     * scrolling.
     *
     * All lengths are in pixels.
     */
    struct icon_view_options {
        icon_arrangement arrangement{icon_arrangement::rows}; ///< How the items are placed.
        nkx::size cell{75, 75};      ///< A grid's spacing: each item's cell.
        float icon_size{32};         ///< The icon's side; icons are square.
        /// From an item's position (positioned) or its cell's top left corner (grids) to its icon's top left corner.
        /// A NaN coordinate takes the default: on a grid, centered across the cell and 2 down; positioned, 0.
        nkx::point icon_offset{NAN, NAN};
        float title_gap{4};               ///< From the icon's bottom to the top of its title's box.
        /// From the icon's left edge to its title's center; NaN (the default): half the icon, rounded down.
        float title_center{NAN};
        float title_width{0};             ///< The width titles wrap to; 0: the cell's width less 4.
        bool wrap{true};                  ///< Titles wrap at spaces; false keeps each on one line.
        bool movable{false};              ///< Items can be dragged; icon_view_events::moved reports where to.
        /// A press on no item clears the selection (Windows 95's views); false keeps it (Windows 3.1's Program
        /// Manager). icon_view_events::bare is reported either way.
        bool bare_clears{true};
        /// How far the scroll bars extend over the view's edges (Windows 3.1's overlap the client area's frame
        /// lines by 1); the bars' thickness is the scroll bar painter's.
        float bar_overlap{0};
        scrollbar_options bars{};         ///< The scroll bars' options (live_thumb off: as Program Manager's).
        bool scrollbars{true};            ///< Show scroll bars when the content doesn't fit (a desktop has none).
        float scroll_line{0};             ///< What a scroll arrow scrolls; 0: a quarter of the cell along its axis.
        /// The titles' color (a desktop's contrasts with its background); none: the painter's default.
        std::optional<nkx::color> text{};
        /// The row forms' height (the overloads without bounds): 0 takes the rest of the window, as a list's does.
        float height{0};
    };

    /// What the widget painter says about an icon view's look (widget_painter::icon_metrics returns it).
    struct icon_view_metrics {
        font_ref font{}; ///< The titles' font; none: the font the view is laid out with (the context's).
        float title_pad_x{3};    ///< A title box's padding around its text, left and right.
        float title_pad_y{0};    ///< A title box's extra height, under the text.
    };

    /// What the widget painter is told to draw an item (widget_painter::icon_item). Rectangles are on the screen.
    struct icon_item_view {
        nkx::rect icon{};                         ///< The icon's square.
        /// The picture to draw (the selected picture when it applies); null: none.
        const struct nk_image* image{nullptr};
        const struct nk_image* overlay{nullptr};  ///< The picture to draw over the icon; null: none.
        nkx::rect title{};          ///< The title's box.
        std::span<const std::string> lines;       ///< The title's lines, as wrapped; valid during the call.
        float center_x{0};               ///< Where its lines are centered.
        bool selected{false};                     ///< The item is the selected one.
        bool active{false};              ///< Its view is the active one (a selection shows fully).
        bool focused{false};             ///< The keyboard's focus is on the item.
        bool dragged{false};             ///< It is being dragged (drawn at the mouse).
        std::optional<nkx::color> text{};         ///< The titles' color from the options; none: the painter's default.
        font_ref font{};                          ///< The titles' font.
    };

    /**
     * @brief What happened in an icon view: icon_view_state's events.
     *
     * They are set each time the view is updated (by nkx::ui::icon_view, or icon_view_state::update) and last until
     * the next update, which resets them. Item indices are into the items as last laid out.
     */
    struct icon_view_events {
        std::optional<int> pressed{};    ///< The item pressed (and selected); not set by a double click.
        std::optional<int> clicked{};    ///< The item pressed and released without the mouse moving.
        /// The item double-clicked, or the selected item when Enter was pressed (Enter: nkx::ui::icon_view only).
        std::optional<int> activated{};
        /// A press in the view on no item; the selection is cleared too when icon_view_options::bare_clears is on.
        bool bare{false};
        /// A dragged item let go (movable views only): its index and how far it moved, in pixels.
        std::optional<std::pair<int, nkx::point>> moved{};
        bool scrolled{false};            ///< The scroll position changed (a scroll bar, or the wheel).
    };

    /// How icon_view_state::paint draws the view.
    struct icon_view_paint_options {
        bool active{false};   ///< The view is in the active window: its selection shows fully.
        bool focused{false};  ///< The view has the keyboard's focus: its selected item shows it.
    };

    /**
     * @brief An icon view's state: its selection, its scroll bars, a drag, its items' layout as last laid out, and
     * what happened when it was last updated (its icon_view_events: `state.activated`, ...). Plain data the caller
     * keeps, or the toolkit keeps by name (icon_view_state_of).
     *
     * Used directly (without nkx::ui::icon_view), the frame's order is: lay_out, then update, then paint.
     */
    class NKX_UI_EXPORT icon_view_state : public icon_view_events {
        public:
            int selected{-1};   ///< The selected item's index; -1 when none is.

            /**
             * @brief Lays the items out for this frame: their icons and titles, the scroll bars the content needs
             * and their ranges.
             *
             * The items' titles and images are copied. A selection or a held press past the items is dropped. A
             * dragged item that was let go is drawn where it was dropped until this is called again (by then with
             * its new position).
             * @param painter The widget painter: the titles' metrics and wrapping.
             * @param theme The theme in effect.
             * @param font The titles' font, unless the painter's metrics name another.
             * @param items The items.
             * @param client The view's area including its scroll bars, in screen coordinates.
             * @param options The view's geometry and behavior; copied.
             * @param bars The scroll bars' metrics.
             */
            void lay_out(const widget_painter& painter, const resolved_theme& theme, font_ref font,
                         std::span<const icon_item> items, nkx::rect client, const icon_view_options& options,
                         const scrollbar_metrics& bars);
            /**
             * @brief As above, with the context's widget painter, theme, font and scroll bar metrics.
             * @param ui The toolkit context.
             * @param items The items.
             * @param client The view's area including its scroll bars, in screen coordinates.
             * @param options The view's geometry and behavior; copied.
             */
            void lay_out(const context& ui, std::span<const icon_item> items, nkx::rect client,
                         const icon_view_options& options);

            /**
             * @brief Feeds the mouse to the view, with no rules applied: the caller decides what the view may see.
             *
             * Call it every frame (held scroll arrows repeat by frames). A press on a scroll bar goes to the bar
             * until released. A press while one is held (its release missed) ends the held one first. The wheel
             * scrolls 3 lines a notch while the mouse is over the view: vertical turns along the vertical bar (the
             * horizontal one when there is no vertical one), horizontal turns along the horizontal bar. The events
             * are the state's (`activated`, `clicked`, ...) until the next update.
             * @param mouse The mouse position, in screen coordinates.
             * @param pressed The left button went down this frame.
             * @param double_click A double click happened this frame.
             * @param down The left button is held.
             * @param wheel The wheel's turns this frame, in notches.
             */
            void update(nkx::point mouse, bool pressed, bool double_click, bool down, nkx::point wheel = {0, 0});
            /**
             * @brief Feeds the mouse to the view through the toolkit's input rules, inside the window being built;
             * nkx::ui::icon_view uses it.
             *
             * Presses and the wheel count where the window's visible part is and no window above covers it (an
             * inactive window's view takes them too), and not in a disabled scope. In a disabled scope, or when a
             * modal is open over the window, a held press is cancelled (see cancel()). With Shift, the wheel's
             * vertical turns scroll horizontally.
             * @param ui The toolkit context.
             * @param input How the mouse's buttons are read.
             * @pre A window is being built: a debug build fails a check; a release build resets the events only.
             */
            void update(context& ui, const icon_view_input& input = {});
            /**
             * @brief Feeds the mouse to a view of window `window` updated outside it (a desktop, before its window is
             * built).
             *
             * With no panel being built, the rules go by the window's name: presses and the wheel count where no
             * window above `window` covers the mouse and no modal blocks it (nkx::ui::covered,
             * nkx::ui::blocked_by_modal); a modal blocking it cancels a held press. The window's visible part and
             * disabled scopes are not considered.
             * @param ui The toolkit context.
             * @param window The name of the window the view belongs to.
             * @param input How the mouse's buttons are read.
             */
            void update(context& ui, std::string_view window, const icon_view_input& input = {});

            /**
             * @brief Moves the selection as an arrow key does, and scrolls it into view.
             *
             * On a grid, to the next cell that way, stopping at the grid's edges (no wrapping to the next row or
             * column); positioned, to the nearest item that way. With nothing selected, it selects the first item.
             * @param dx -1 for left, 1 for right, 0 for neither.
             * @param dy -1 for up, 1 for down, 0 for neither.
             * @return True if the selection changed.
             */
            bool step(int dx, int dy);
            /**
             * @brief Selects item `index`, clamped to the items, and scrolls it into view (Home and End use it).
             * @return True if the selection changed; false also when there are no items.
             */
            bool step_to(int index);

            /**
             * @brief Paints the items (clipped to the view) and the scroll bars, but not the view's background,
             * with the context's widget painter, scroll bar painter and theme.
             * @param ui The toolkit context.
             * @param c The canvas to draw on.
             * @param options Whether the view is active and focused.
             */
            void paint(const context& ui, const nkx::canvas& c, const icon_view_paint_options& options = {}) const;
            /**
             * @brief As above, with painters and a theme of the caller's.
             * @param painter The widget painter that draws the items.
             * @param bars The scroll bar painter.
             * @param theme The theme to draw with.
             * @param c The canvas to draw on.
             * @param options Whether the view is active and focused.
             */
            void paint(const widget_painter& painter, const scrollbar_painter& bars, const resolved_theme& theme,
                       const nkx::canvas& c, const icon_view_paint_options& options = {}) const;

            /// Returns the item whose icon or title is under `p` (screen coordinates) within the view, or -1; where
            /// items overlap, the topmost (the last).
            [[nodiscard]] int item_at(nkx::point p) const;
            /// Returns where the items show, in screen coordinates: the client area less the scroll bars.
            [[nodiscard]] nkx::rect view() const noexcept { return m_view; }
            /// Returns item `i`'s icon square on the screen (scrolled); an empty rectangle for an index out of range.
            [[nodiscard]] nkx::rect icon_rect(int i) const;
            /// Returns item `i`'s title box on the screen (scrolled); an empty rectangle for an index out of range.
            [[nodiscard]] nkx::rect title_rect(int i) const;
            /// Returns true if `p` (screen coordinates) is on one of the scroll bars shown.
            [[nodiscard]] bool on_scrollbar(nkx::point p) const;
            /// Returns true while a press on a scroll bar or an item is held.
            [[nodiscard]] bool captured() const noexcept;
            /**
             * @brief Lets a held press go without its release: no click, no move, and no scrolling past what it
             * already did.
             *
             * The widget forms call it while disabled or under a modal; a press must start anew afterwards.
             */
            void cancel() noexcept;
            /// Returns the vertical scroll bar's state (its position is the vertical scroll, in pixels).
            [[nodiscard]] scrollbar_state& vertical() noexcept { return m_vbar; }
            /// Returns the horizontal scroll bar's state (its position is the horizontal scroll, in pixels).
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
                std::optional<image_ref> image;
                std::optional<image_ref> selected_image;
                std::optional<image_ref> overlay;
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
     * @brief The icon view widget: an icon view at `bounds` in the window being built.
     *
     * Every frame it lays the items out, reads the keyboard and the mouse, and paints the items and scroll bars
     * (the background is the application's). It is a Tab stop, focused under `name`; with the focus it takes the
     * arrows (icon_view_state::step), Home, End and Enter (which activates the selected item). It takes the mouse
     * as icon_view_state::update(ui) does: where no window above covers it, an inactive window's view too. It paints
     * as active when its window is the active one, and as focused when it has the keyboard's focus. Its events are
     * the state's fields until the next call.
     * @param ui The toolkit context.
     * @param name The view's identity for the keyboard's focus.
     * @param state The view's state, kept by the caller.
     * @param items The items; read during the call only.
     * @param bounds The view's area including its scroll bars, in screen coordinates.
     * @param options The view's geometry and behavior.
     * @pre A window is being built: a debug build fails a check; a release build resets the events and does nothing
     * else.
     */
    NKX_UI_EXPORT void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                                 nkx::rect bounds, const icon_view_options& options = {});
    /**
     * @brief As above, with the state kept by the toolkit under `name` in the current window; its events are
     * icon_view_state_of(ui, name)'s.
     * @param ui The toolkit context.
     * @param name The view's identity for the keyboard's focus and its kept state's key.
     * @param items The items; read during the call only.
     * @param bounds The view's area including its scroll bars, in screen coordinates.
     * @param options The view's geometry and behavior.
     */
    NKX_UI_EXPORT void icon_view(context& ui, id name, std::span<const icon_item> items, nkx::rect bounds,
                                 const icon_view_options& options = {});
    /**
     * @brief The row form, laid out as lists, trees and property grids are: the view takes the next row,
     * `options.height` tall (0: the rest of the window) and as wide as the window's content.
     * @param ui The toolkit context.
     * @param name The view's identity for the keyboard's focus.
     * @param state The view's state, kept by the caller.
     * @param items The items; read during the call only.
     * @param options The view's geometry and behavior, with its height.
     * @pre `options.height >= 0`: a debug build fails a check; a release build resets the events and does nothing
     * else.
     */
    NKX_UI_EXPORT void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                                 const icon_view_options& options = {});
    /**
     * @brief The row form with the state kept by the toolkit under `name` in the current window.
     * @param ui The toolkit context.
     * @param name The view's identity for the keyboard's focus and its kept state's key.
     * @param items The items; read during the call only.
     * @param options The view's geometry and behavior, with its height.
     */
    NKX_UI_EXPORT void icon_view(context& ui, id name, std::span<const icon_item> items,
                                 const icon_view_options& options = {});
    /**
     * @brief Returns the state the toolkit keeps for icon view `name` in the current window (its selection, its
     * scroll, its events).
     *
     * Call it inside the view's window, within the same identity scope as the view. A debug build fails a check
     * outside any window.
     */
    [[nodiscard]] NKX_UI_EXPORT icon_view_state& icon_view_state_of(context& ui, id name);
}
