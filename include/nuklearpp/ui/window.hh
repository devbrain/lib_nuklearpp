#pragma once

/**
 * @file window.hh
 * @brief Framed windows and bars: a frame and caption drawn by a painter, caption buttons, moving, sizing, minimize
 * and maximize policies, a system menu, activation, and the queries a window manager or a taskbar needs.
 *
 * A framed window is a Nuklear window whose frame the toolkit runs. Nuklear keeps the window (its stacking order,
 * clipping and scrolling); the toolkit handles the frame's behavior (hit testing, caption buttons, move and size
 * drags, the system menu, keys such as Alt+F4) before the window's widgets see the mouse; and a window_painter lays
 * out and draws all of the frame. The content goes in the client area, as in any Nuklear window, so core widgets and
 * nkx_ui_menubar work there unchanged.
 *
 * A window's state (window_state) is plain data, either the caller's (so a game can save its layout) or kept by the
 * toolkit under the window's name. Its options (window_options) are given every frame. Events (closed, activated,
 * show_changed, ...) are fields of the state, set while the window is built.
 *
 * @code
 * nkx::ui::window_state inventory{.bounds = {40, 40, 300, 400}};
 *
 * nkx_ui_frame(ui) {
 *     nkx_ui_window(ui, "Inventory", inventory,
 *                   {.title = "Inventory",
 *                    .buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::minimize,
 *                    .sizable = true, .min_size = {200, 150}}) {
 *         // ...widgets, in the client area...
 *     }
 *     if (inventory.closed) {
 *         inventory.show = nkx::ui::show_state::hidden; // the toolkit only reports the close
 *     }
 * }
 * @endcode
 *
 * Bars (nkx_ui_bar) are unframed windows kept on top and not taking activation by default: taskbars, tool strips,
 * screen shades.
 */

#include <nuklearpp/image_ref.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace nkx::ui {
    // ===========================================================================================================
    // Options and state
    // ===========================================================================================================

    /// The buttons a frame's caption shows: a set of flags, combined with `|` and tested with has().
    enum class caption_buttons : std::uint8_t {
        none = 0,     ///< No caption buttons.
        close = 1,    ///< A close button (sets window_state::closed; also enables Alt+F4 and the system menu's Close).
        minimize = 2, ///< A minimize button (acts as window_options::minimize says).
        maximize = 4, ///< A maximize button, which shows "restore" while the window is maximized.
    };

    /**
     * @brief Combines two sets of caption buttons.
     * @param a The first set.
     * @param b The second set.
     * @return The union of `a` and `b`.
     */
    [[nodiscard]] constexpr caption_buttons operator|(caption_buttons a, caption_buttons b) noexcept {
        return static_cast<caption_buttons>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
    }
    /**
     * @brief Tests a set of caption buttons for a button.
     * @param set The set to test.
     * @param b The button (or buttons) to look for.
     * @return True if `set` contains any of the buttons in `b`.
     */
    [[nodiscard]] constexpr bool has(caption_buttons set, caption_buttons b) noexcept {
        return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(b)) != 0;
    }

    /// What kind of frame a window has: a hint to the painter, which chooses the metrics and the look for each kind.
    enum class frame_kind : std::uint8_t {
        window, ///< A top-level window, with a sizing border when it is sizable.
        dialog, ///< A fixed frame, as modals and dialogs have.
        tool,   ///< A small caption, for palettes and HUD panels.
        none,   ///< No frame at all; window_options::drag_area can make part of the content drag the window.
        /// A child window in an MDI area. nkx_ui_child gives a child this kind when its options say `window` (the
        /// default), so a painter can draw children with metrics of their own.
        child,
    };

    /**
     * @brief How a framed window is shown (window_state::show).
     *
     * - `normal`: at its restored bounds (window_state::bounds);
     * - `minimized`: as window_options::minimize says: collapsed to its caption, hidden, or an icon;
     * - `maximized`: filling the work area or window_options::maximize_area (an MDI child: its area);
     * - `hidden`: not shown; the Nuklear window is kept alive with its state, but nothing is drawn.
     */
    enum class show_state : std::uint8_t { normal, minimized, maximized, hidden };

    /// What the minimize button (and the system menu's Minimize, and minimize from code) does.
    enum class on_minimize : std::uint8_t {
        /// The window shrinks to its caption (show_state::minimized); the minimize button then restores it.
        collapse,
        /// The window is hidden (show_state::hidden); the application shows it again.
        hide,
        /// Only window_state::minimize_requested is set and `show` doesn't change: the application decides what to
        /// do (a dock, a taskbar entry).
        report,
        /**
         * The window becomes an icon (show_state::minimized): an MDI child's in its area, a top-level window's on
         * the desktop (the work area). window_state::icon_at keeps where. A click on the icon opens its system
         * menu, a drag moves it, and a double click restores it; an icon's own minimize button, if the painter
         * gives it one, restores it too.
         */
        icon,
    };

    /// How a window follows the mouse while it is moved or sized.
    enum class move_mode : std::uint8_t {
        live,    ///< The window follows the mouse.
        outline, ///< An outline follows the mouse; the window moves (or is sized) when the button is released.
    };

    /**
     * @brief A framed window's state: plain data, so an application can save and restore its layout.
     *
     * The caller may own it (the nkx_ui_window forms that take a state) or let the toolkit keep it under the window's
     * name (window_state_of()). The caller may change `bounds`, `show` and `icon_at` between builds; the toolkit
     * changes them as the user moves, sizes, minimizes and maximizes the window.
     *
     * The event fields (`closed`, `minimize_requested`, `show_changed`, `activated`, `icon_clicked`,
     * `menu_command`) are reset when the window is built and set during that build when the event happens; they
     * keep their value until the window is next built. An MDI child's `activated` and `show_changed` are the
     * exception: its area sets them when it ends (nkx_ui_mdi's scope), and they last until the area next ends, so
     * the child's body sees them during the next frame's build.
     */
    struct window_state {
        nkx::rect bounds{40, 40, 320, 240}; ///< The restored outer rectangle (an MDI child's: relative to its area).
        show_state show{show_state::normal}; ///< How the window is shown.
        /**
         * Where the window's icon is while it is minimized to one (on_minimize::icon): for a top-level window in
         * screen coordinates, for an MDI child relative to its area. Kept while no other icon is there; empty, or
         * taken by another icon, the icon goes to the first free slot.
         */
        nkx::optional<nkx::point> icon_at{};
        /**
         * Whether a restore shows the window maximized: true when it was maximized when last shown. The toolkit
         * updates it whenever it builds the window shown normal or maximized, so while the window is minimized or
         * hidden it says how it was last shown (as Windows' WPF_RESTORETOMAXIMIZED). restore() honors it.
         */
        bool restore_maximized{false};

        /// Event: the close button, the system menu's Close or the close key (Alt+F4; Ctrl+F4 for an MDI child) was
        /// used. The toolkit only reports it: the window stays until the application hides it or stops building it.
        bool closed{false};
        /**
         * Event: minimizing was asked for (the minimize button, the system menu's Minimize). It is the application's
         * cue under on_minimize::report and on_minimize::hide; under `collapse`, `hide` and `icon` the toolkit has
         * already changed `show`. Not set when the button restores a collapsed window or an icon.
         */
        bool minimize_requested{false};
        /**
         * Event: the toolkit changed `show` (minimize, maximize, restore: by a caption button, the system menu, a
         * double click, a key). `show` says to what. For an MDI child it is also set when its area's rules
         * (maximization moving to the newly active child) or the mdi_state commands changed it.
         */
        bool show_changed{false};
        /// Event: the window became the active one, whatever made it so (a press, activate_window(), a new window
        /// coming up, the active window going away). An MDI child's is set when its area ends.
        bool activated{false};
        /// Event: the window's icon (on_minimize::icon) was clicked without being dragged; its system menu opens (the
        /// application's own, when window_options::system_menu names one).
        bool icon_clicked{false};
        /// Event: an application item of the window's system menu (window_options::system_menu_items) was chosen:
        /// its system_menu_item::id. Empty otherwise.
        std::optional<int> menu_command{};
    };

    /**
     * @brief Restores a window's show state as the toolkit's Restore does.
     *
     * A minimized or hidden window becomes normal, or maximized if window_state::restore_maximized is set; a
     * maximized window becomes normal. A normal window stays normal.
     *
     * @param[in,out] state The window's state; only `show` changes.
     */
    constexpr void restore(window_state& state) noexcept {
        const bool down = state.show == show_state::minimized || state.show == show_state::hidden;
        state.show = down && state.restore_maximized ? show_state::maximized : show_state::normal;
    }

    /**
     * @brief What a system menu item does: one of the toolkit's commands, or `none` for an application item.
     *
     * - `none`: an application item; choosing it sets window_state::menu_command to the item's id;
     * - `restore`: restores the window (restore());
     * - `move`: moves the window by the keyboard (the arrow keys; Enter or a click ends, Escape cancels);
     * - `size`: sizes the window by the keyboard (the first arrow key picks the border);
     * - `minimize`, `maximize`: as the caption buttons do;
     * - `close`: sets window_state::closed;
     * - `next`: activates the next MDI child, as Ctrl+F6 does (enabled only in an MDI child's menu).
     */
    enum class system_command : std::uint8_t { none, restore, move, size, minimize, maximize, close, next };

    /**
     * @brief An item of a system menu the application supplies (window_options::system_menu_items).
     *
     * The toolkit shows the items in their order wherever the window's system menu opens (its system box, its icon,
     * a maximized MDI child's box in the menu bar), grays the standard commands by the window's state as its own
     * menu does (system_command_enabled()), and runs them; an application item is reported in
     * window_state::menu_command.
     */
    struct system_menu_item {
        /// The item's text, with its `&` mnemonic letter and an optional `\t` shortcut column ("&Close\tAlt+F4").
        /// It must stay valid while the menu is built (the frame's build).
        std::string_view text{};
        system_command command{system_command::none}; ///< What the item does.
        int id{0};             ///< An application item's (command `none`) identifier, reported in menu_command.
        bool disabled{false};  ///< Grays an application item; the toolkit's commands are grayed by the state.
        bool separator{false}; ///< The item is a separator line; its other fields are ignored.
    };

    /// A framed window's options, given each time it is built.
    struct window_options {
        std::string_view title{};            ///< The caption's text; empty: the window's name.
        frame_kind kind{frame_kind::window}; ///< The kind of frame (a hint to the painter).
        caption_buttons buttons{caption_buttons::close}; ///< The caption's buttons.
        bool system_box{false}; ///< A box at the caption's left that opens the system menu.
        /// The window's icon, for painters that show it (Windows 95 draws it small in the system box). Its texture
        /// must outlive the frame's rendering.
        nkx::optional<image_ref> icon{};
        /**
         * The title of the application's own menu for the system box, declared with nkx_ui_menu_at at
         * window_system_box() (an MDI child's at mdi_state::system_box()). The toolkit lays the box out, paints it
         * pressed while that menu is open, leaves presses on it to the menu, and opens the menu when the window's
         * icon is clicked. Empty: the toolkit's own system menu.
         */
        std::string_view system_menu{};
        std::string_view system_menu_group{}; ///< The group of `system_menu` (a menu bar's, for a box in the bar).
        /**
         * Items for the toolkit's system menu, replacing its own (for an application's texts, say Windows 3.1's
         * USER.EXE ones, or items of its own) wherever that menu opens. The standard commands are grayed and run by
         * the toolkit; an application item is reported in window_state::menu_command. Empty: the toolkit's own
         * items (Restore, Move, Size, Minimize, Maximize, Close; Move and Close for a dialog; Next for an MDI
         * child). Not used when `system_menu` is set. The span and the texts must stay valid while the window is
         * built.
         */
        std::span<const system_menu_item> system_menu_items{};
        /**
         * A menu bar row under the caption (frame_layout::menu_bar); the client area starts below it. An
         * nkx_ui_menubar in the window's body goes there by default, and an MDI area in the window takes the row as
         * its mdi_options::menu_bar. The window's system menu joins the bar's group, so Left and Right move between
         * them. Top-level windows only: an MDI child with a menu bar row fails a debug check.
         */
        bool menu_bar{false};
        /// The group of the `menu_bar` row's titles, which nkx_ui_menu_at titles (system boxes) may share; a
        /// maximized MDI child's system menu in the bar joins it. Empty: the window's name.
        std::string_view menu_group{};
        bool movable{true};  ///< The caption drags the window, and the system menu's Move is enabled.
        bool sizable{false}; ///< The borders and corners size the window, and the system menu's Size is enabled.
        /// Kept above the windows that aren't (palettes, "Always on Top"), still under modals and menus. Not for an
        /// MDI child.
        bool on_top{false};
        nkx::size min_size{80, 40}; ///< The smallest outer size sizing allows (pixels).
        nkx::size max_size{0, 0};   ///< The largest outer size sizing allows (pixels); 0 in a dimension: unlimited.
        on_minimize minimize{on_minimize::collapse}; ///< What minimizing does.
        move_mode move{move_mode::live};             ///< How moves and sizes follow the mouse.
        /// How much of the caption stays inside the viewport (an MDI child's: its area) when the window is moved
        /// (pixels); its top stays inside too. 0: no limit.
        float keep_visible{24};
        /// While moving, the frame snaps to the viewport's edges and to other framed windows' edges within this
        /// distance (pixels); 0: no snapping.
        float snap{0};
        /// The rectangle a maximized window fills (screen coordinates). Default: the work area
        /// (context::work_area()). Not for an MDI child, which fills its area.
        nkx::optional<nkx::rect> maximize_area{};
        /// Alt+F4 (Ctrl+F4 for an MDI child) closes the window while it is active and has a close button; false: it
        /// doesn't.
        bool close_keys{true};
        bool scrollbars{false};              ///< The client area scrolls (Nuklear's scroll bars).
        /// The padding inside the client area; default: the Nuklear style's window padding.
        nkx::optional<nkx::size> padding{};
        /// For frame_kind::none: the part of the window that drags it when pressed, relative to the window's top left.
        nkx::optional<nkx::rect> drag_area{};
        /**
         * The control focused when the window is first shown, and when the `bool& open` form shows it again: its
         * identity, as set_focus() takes it. When the window is restored from hidden or minimized otherwise, the
         * keyboard is where it was, as Windows keeps a window's focus. A window that comes up inactive (another
         * window activated in that frame, or a modal open) doesn't take the keyboard: the control is what it gives
         * the focus to once it has it. For top-level windows and modals; an MDI child ignores it.
         */
        id initial_focus{};
    };

    /**
     * @brief Whether a system menu command applies to a frame (the toolkit grays the others).
     *
     * - `restore`: unless the window is shown normal;
     * - `move`: when movable, unless maximized (an icon moves too);
     * - `size`: when sizable and shown normal;
     * - `minimize` / `maximize`: with the matching caption button, unless already minimized / maximized;
     * - `close`: with a close button;
     * - `next`: when `next` is true;
     * - `none` (an application item): always.
     *
     * @param state The window's state.
     * @param options The window's options.
     * @param command The command to test.
     * @param next Whether `next` applies: an MDI child with another shown child.
     * @return True if the command is enabled.
     */
    [[nodiscard]] NKX_UI_EXPORT bool system_command_enabled(const window_state& state, const window_options& options,
                                                            system_command command, bool next = false) noexcept;

    // ===========================================================================================================
    // The window painter
    // ===========================================================================================================

    /**
     * @brief The parts of a framed window, as the hit test finds them under the mouse.
     *
     * - `none`: not on the frame;
     * - `client`: the client area, and the menu bar row (its titles are the body's);
     * - `caption`: the caption bar outside its buttons;
     * - `system_box`: the system box (an icon's: the icon);
     * - `close`, `minimize`, `maximize`: the caption buttons (`maximize` also when it shows "restore");
     * - `frame`: the frame outside the other parts (a border that doesn't size);
     * - `left`, `right`, `top`, `bottom`, `top_left`, `top_right`, `bottom_left`, `bottom_right`: the sizing borders
     *   and corners (is_sizing()).
     */
    enum class frame_part : std::uint8_t {
        none, client, caption, system_box, close, minimize, maximize, frame,
        left, right, top, bottom, top_left, top_right, bottom_left, bottom_right,
    };

    /**
     * @brief Tells whether a frame part is a sizing border or corner.
     * @param p The part.
     * @return True for frame_part::left and the parts after it.
     */
    [[nodiscard]] constexpr bool is_sizing(frame_part p) noexcept { return p >= frame_part::left; }

    /// What a window painter is told about the frame it lays out and draws.
    struct frame_view {
        nkx::rect bounds{};                    ///< The frame's outer rectangle, on the screen.
        std::string_view title;                ///< The caption's text.
        frame_kind kind{frame_kind::window};   ///< The kind of frame.
        caption_buttons buttons{caption_buttons::none}; ///< The caption buttons to lay out.
        bool system_box{false};                ///< Whether the frame has a system box.
        bool sizable{false};                   ///< Whether the borders size it (false while maximized or minimized).
        bool active{false};                    ///< Whether it is the active window (inactive captions are dimmed).
        bool maximized{false};                 ///< Maximized: the maximize button shows "restore".
        bool collapsed{false};                 ///< Minimized to its caption.
        frame_part hovered{frame_part::none};  ///< The part under the mouse.
        frame_part pressed{frame_part::none};  ///< A caption button held down with the mouse over it.
        bool system_menu_open{false};          ///< Its system menu is open (the box is drawn pressed).
        font_ref font{};                       ///< The font for the title.
        const struct nk_image* icon{nullptr};  ///< window_options::icon, or null.
        /// For a maximized MDI child whose area has a menu bar: the bar's rectangle (screen coordinates), where its
        /// system box and caption buttons go. The child has no frame then.
        nkx::optional<nkx::rect> menu_bar{};
        /// Minimized to an icon (a child's in its area, a window's on the desktop): `bounds` is the icon at its
        /// place (icon_slot_metrics::icon's size); the layout's `system_box` is what the mouse takes and `title`
        /// where the title goes.
        bool iconic{false};
    };

    /// Where icons go, an MDI child's in its area and a window's on the desktop: slots of `cell`, from the bottom
    /// left, each holding an icon of size `icon`.
    struct icon_slot_metrics {
        nkx::size cell{80, 72}; ///< The size of a slot (pixels): an icon and a title of up to two lines.
        nkx::size icon{32, 32}; ///< The size of the icon in a slot (pixels).
    };

    /// Where a frame's parts are (screen coordinates); a part the frame doesn't have is an empty rectangle.
    struct frame_layout {
        nkx::rect caption{};    ///< The caption bar, buttons included.
        nkx::rect title{};      ///< Where the title goes.
        nkx::rect system_box{}; ///< The system box (an icon's: the part the mouse takes).
        nkx::rect close{};      ///< The close button.
        nkx::rect minimize{};   ///< The minimize button.
        nkx::rect maximize{};   ///< The maximize (or restore) button.
        nkx::rect client{};     ///< The client area, below the menu bar row if there is one.
        /// window_options::menu_bar's row. The painter may lay it out; otherwise the toolkit takes it from the top
        /// of the painter's client area, menu_bar_height() high, and moves the client area down.
        nkx::rect menu_bar{};
        float grip{0};   ///< Sizing: how far in from the outer edge a border takes the mouse (pixels).
        float corner{0}; ///< Sizing: how far along an edge from a corner the corner takes the mouse (pixels).
    };

    /**
     * @brief How framed windows look. The painter lays the frame out (the toolkit hit-tests that layout) and draws
     * all of it: Nuklear draws none of the frame.
     *
     * Every method has a default, so a look overrides only what it changes. The default look is flat and derived
     * from nk_style's window header (the theme's caption and frame colors). Install a painter with
     * context::set_window_painter().
     */
    class NKX_UI_EXPORT window_painter {
        public:
            virtual ~window_painter();
            /**
             * @brief Lays out a frame: normal, maximized (in its area) or collapsed to its caption.
             * @param v The frame.
             * @param t The resolved theme.
             * @return Where the frame's parts are; the toolkit hit-tests them.
             */
            [[nodiscard]] virtual frame_layout lay_out(const frame_view& v, const resolved_theme& t) const;
            /**
             * @brief Draws a frame laid out by lay_out(): caption, title, buttons, system box and borders.
             * @param c The canvas to draw on.
             * @param v The frame.
             * @param l Its layout.
             * @param t The resolved theme.
             */
            virtual void frame(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                               const resolved_theme& t) const;
            /**
             * @brief Lays out a window or an MDI child minimized to an icon (`v.iconic`).
             * @param v The icon's view: `bounds` is the icon at its place.
             * @param t The resolved theme.
             * @return The layout: `system_box` is what the mouse takes, `title` where the title goes, and any
             * caption buttons the icon shows.
             */
            [[nodiscard]] virtual frame_layout lay_out_icon(const frame_view& v, const resolved_theme& t) const;
            /**
             * @brief Draws an icon laid out by lay_out_icon(), with its title.
             * @param c The canvas to draw on.
             * @param v The icon's view.
             * @param l Its layout.
             * @param t The resolved theme.
             */
            virtual void icon(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                              const resolved_theme& t) const;
            /**
             * @brief Lays out a maximized MDI child's controls in its parent's menu bar (`v.menu_bar` set).
             * @param v The child's view.
             * @param t The resolved theme.
             * @return The layout: no frame, the client area the child's bounds, the system box and caption buttons in
             * the bar.
             */
            [[nodiscard]] virtual frame_layout lay_out_bar_controls(const frame_view& v, const resolved_theme& t) const;
            /**
             * @brief Draws the controls laid out by lay_out_bar_controls().
             * @param c The canvas to draw on.
             * @param v The child's view.
             * @param l Its layout.
             * @param t The resolved theme.
             */
            virtual void bar_controls(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                                      const resolved_theme& t) const;
            /**
             * @brief Draws a move or size outline (move_mode::outline), above every window.
             * @param c The canvas to draw on.
             * @param bounds The outline's rectangle (screen coordinates).
             * @param t The resolved theme.
             */
            virtual void outline(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& t) const;
            /**
             * @brief The icon slots, for MDI children's icons in their area and windows' icons on the desktop.
             * @param t The resolved theme.
             * @return The slot and icon sizes.
             */
            [[nodiscard]] virtual icon_slot_metrics icon_slots(const resolved_theme& t) const;
    };

    /// Returns the default window painter (window_painter's own methods); it lives as long as the program.
    [[nodiscard]] NKX_UI_EXPORT const window_painter& default_window_painter();

    /**
     * @brief The part of a laid-out frame under a point: the toolkit's own hit test, for painters' tests.
     * @param v The frame.
     * @param l Its layout, as the painter gave it.
     * @param p The point (screen coordinates).
     * @return The part, or frame_part::none outside the frame.
     */
    [[nodiscard]] NKX_UI_EXPORT frame_part hit_test(const frame_view& v, const frame_layout& l, nkx::point p);

    /**
     * @brief The outer size a framed window needs around a client area: the current painter's insets added.
     * @param ui The toolkit context (its window painter, theme and font).
     * @param client The client area's size (pixels).
     * @param options The window's options (kind, buttons, system box, sizable, menu bar row).
     * @return The outer size, for window_state::bounds.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::size outer_size(const context& ui, nkx::size client,
                                                          const window_options& options = {});
    /**
     * @brief As outer_size(), for an MDI child: its frame is a child's when `options.kind` is `window` (as
     * nkx_ui_child makes it), and it has no menu bar row.
     * @param ui The toolkit context.
     * @param client The client area's size (pixels).
     * @param options The child's options.
     * @return The outer size, for the child's window_state::bounds.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::size child_outer_size(const context& ui, nkx::size client,
                                                                const window_options& options = {});

    /**
     * @brief Where a new top-level window goes when the application has no place for it (as Windows'
     * CW_USEDEFAULT).
     *
     * Each call returns the next step down and right from the area's top left, one sizable frame's top inset apart,
     * starting again from the top left once the steps would pass a quarter of the area.
     *
     * @param ui The toolkit context (it counts the calls).
     * @param area The area to cascade in (screen coordinates); default: the work area.
     * @return The new window's top left.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::point next_cascade_position(context& ui, nkx::optional<nkx::rect> area = {});

    /// Moves the desktop's icons (windows minimized with on_minimize::icon) to their slots from the work area's
    /// bottom left, in the order the windows are next built, as mdi_state::arrange_icons() does in an MDI area.
    NKX_UI_EXPORT void arrange_window_icons(context& ui);

    // ===========================================================================================================
    // Activation and the cursor
    // ===========================================================================================================

    /**
     * @brief Whether a framed window is the active one.
     * @param ui The toolkit context.
     * @param name The window's name.
     * @return True if `name` is the active window; while a modal is open, only the top modal is.
     */
    [[nodiscard]] NKX_UI_EXPORT bool is_window_active(const context& ui, std::string_view name);
    /**
     * @brief The active framed window's name (while a modal is open: the top modal's).
     * @param ui The toolkit context.
     * @return The name, or empty when no window is active or the active one is hidden.
     * @note The view is Nuklear's copy of the name (its first NK_WINDOW_MAX_NAME - 1 bytes) and stays valid while
     * the window exists.
     */
    [[nodiscard]] NKX_UI_EXPORT std::string_view active_window(const context& ui);
    /**
     * @brief Makes a framed window active and brings it to the front.
     *
     * A hidden window, or one not built yet, is activated when it is next built shown; a later activate_window()
     * call for another window replaces that pending request. A new window coming up in the same frame doesn't take
     * the activation from it.
     *
     * @param ui The toolkit context.
     * @param name The window's name.
     */
    NKX_UI_EXPORT void activate_window(context& ui, std::string_view name);

    /**
     * @brief Starts moving a framed window by the keyboard, as its system menu's Move does.
     *
     * The arrow keys move it, and so does the mouse; Enter or a click ends the move, Escape puts it back. For
     * applications with their own system menu. Does nothing where the toolkit's menu grays Move (see
     * system_command_enabled(): not movable, or maximized; an icon moves), or for a window not built yet.
     *
     * @param ui The toolkit context.
     * @param name The window's name.
     */
    NKX_UI_EXPORT void begin_keyboard_move(context& ui, std::string_view name);
    /**
     * @brief As begin_keyboard_move(), for the system menu's Size: the first arrow key picks the border to size.
     *
     * Does nothing unless the window is sizable and shown normal.
     *
     * @param ui The toolkit context.
     * @param name The window's name.
     */
    NKX_UI_EXPORT void begin_keyboard_size(context& ui, std::string_view name);

    /// A framed window the toolkit knows, as window_list() reports it (for a taskbar).
    struct window_entry {
        std::string name;                      ///< The window's name, as it is built.
        std::string title;                     ///< Its caption's text (its name when it has no title).
        nkx::optional<image_ref> icon{};       ///< Its window_options::icon.
        show_state show{show_state::normal};   ///< How it is shown.
        bool active{false};                    ///< Whether it is the active window.
    };

    /**
     * @brief The application's framed windows, for a taskbar.
     *
     * Lists the windows of frame_kind::window (not tool windows, dialogs or bars) built this frame or the last,
     * hidden ones included, in the order they were first built. A window closed by its frame (close button, Alt+F4,
     * the system menu's Close) leaves the list in that same frame, so a taskbar built after it shows no button for
     * it; a window the `bool& open` form hides isn't listed.
     *
     * @param ui The toolkit context.
     * @return The entries, which own their strings.
     */
    [[nodiscard]] NKX_UI_EXPORT std::vector<window_entry> window_list(const context& ui);

    /**
     * @brief A framed window's frame as last laid out, on the screen: its client area, caption, boxes and menu bar
     * row (an icon's layout when it is minimized to one).
     * @param ui The toolkit context.
     * @param name The window's name.
     * @return This frame's layout once the window is built, else last frame's; none when it isn't shown.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::optional<frame_layout> window_frame_layout(const context& ui,
                                                                                std::string_view name);

    /**
     * @brief Where a framed window's system box was last laid out (screen coordinates): where an application's own
     * system menu (window_options::system_menu) is declared with nkx_ui_menu_at.
     * @param ui The toolkit context.
     * @param name The window's name.
     * @return The box, or an empty rectangle when the window has none.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::rect window_system_box(const context& ui, std::string_view name);

    /**
     * @brief Whether a window above a Nuklear window covers a point (a framed window, a menu, any window after it in
     * the stacking order).
     *
     * For applications that read the mouse themselves: a press at a covered point isn't theirs.
     *
     * @param ui The toolkit context.
     * @param name The Nuklear window's name.
     * @param p The point (screen coordinates).
     * @return True if a window above `name` covers `p`; false if `name` doesn't exist.
     */
    [[nodiscard]] NKX_UI_EXPORT bool covered(const context& ui, std::string_view name, nkx::point p);

    /**
     * @brief Whether a modal blocks a Nuklear window: the toolkit hides the mouse from it (far off, buttons up).
     *
     * For applications that hold a press themselves (an icon_view_state or scrollbar_state updated directly): cancel
     * the press when this turns true, as Windows cancels a mouse capture when a modal dialog comes up.
     *
     * @param ui The toolkit context.
     * @param name The Nuklear window's name.
     * @return True if a modal open above it blocks `name`.
     */
    [[nodiscard]] NKX_UI_EXPORT bool blocked_by_modal(const context& ui, std::string_view name);

    /**
     * @brief The mouse cursor a frame wants (cursor_hint()); the application sets the actual cursor.
     *
     * - `arrow`: the ordinary arrow;
     * - `size_we`: sizing left and right (a left or right border);
     * - `size_ns`: sizing up and down (a top or bottom border);
     * - `size_nwse`: sizing diagonally along the top left to bottom right corners;
     * - `size_nesw`: sizing diagonally along the top right to bottom left corners.
     */
    enum class cursor_shape : std::uint8_t { arrow, size_we, size_ns, size_nwse, size_nesw };

    /**
     * @brief The cursor the frame under the mouse (or the move or size going on) wants.
     * @param ui The toolkit context.
     * @return The shape; ask after the windows are built.
     */
    [[nodiscard]] NKX_UI_EXPORT cursor_shape cursor_hint(const context& ui);

    // ===========================================================================================================
    // The scope (use the macro)
    // ===========================================================================================================

    /**
     * @brief nkx_ui_window's scope: the framed window is begun when it is made and ended when it is destroyed; it
     * tests true while the client area is to be built (shown, not collapsed, not an icon).
     *
     * Use it at the frame's top level, not inside another window (a debug check fails otherwise, and in release
     * builds nothing is built).
     */
    class NKX_UI_EXPORT [[nodiscard]] framed_window {
        public:
            /**
             * @brief A window with the caller's state.
             * @param ui The toolkit context.
             * @param name The window's name: its identity (Nuklear's window name), and its title by default.
             * @param state The window's state; it must outlive the scope.
             * @param options The window's options.
             */
            framed_window(context& ui, std::string_view name, window_state& state, const window_options& options = {});
            /**
             * @brief A window whose state the toolkit keeps, pinned under its name (window_state_of()).
             * @param ui The toolkit context.
             * @param name The window's name.
             * @param options The window's options.
             */
            framed_window(context& ui, std::string_view name, const window_options& options = {});
            /**
             * @brief A window shown while the caller's flag is true.
             *
             * While `open` is false the window is hidden, its state kept, and it isn't listed by window_list(). Its
             * close (window_state::closed) sets `open` to false, hiding it from the next frame. When `open` turns
             * true again the window comes up as a new window does: active and on top, its
             * window_options::initial_focus focused.
             *
             * @param ui The toolkit context.
             * @param name The window's name.
             * @param[in,out] open Whether the window is shown.
             * @param state The window's state; it must outlive the scope.
             * @param options The window's options.
             */
            framed_window(context& ui, std::string_view name, bool& open, window_state& state,
                          const window_options& options = {});
            /**
             * @brief As above, with the state kept by the toolkit under the name.
             * @param ui The toolkit context.
             * @param name The window's name.
             * @param[in,out] open Whether the window is shown.
             * @param options The window's options.
             */
            framed_window(context& ui, std::string_view name, bool& open, const window_options& options = {});
            /// Ends the window (and restores the Nuklear style the frame changed).
            ~framed_window();
            framed_window(const framed_window&) = delete;
            framed_window& operator=(const framed_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the client area is to be built: the window is shown, not collapsed and not an icon.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            void begin(std::string_view name, window_state& state, const window_options& options);
            void begin_open(std::string_view name, bool& open, window_state& state, const window_options& options);

            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
            /// The frame changed the Nuklear style directly (not on Nuklear's fixed-depth style stack): restore it
            /// after nk_end.
            bool m_pushed{false};
    };

    /**
     * @brief The state of a framed window that keeps its own (nkx_ui_window without a state): pinned in the context
     * under the window's name until context::forget().
     * @param ui The toolkit context.
     * @param name The window's name.
     * @return The state; the reference stays valid while the entry lives.
     */
    [[nodiscard]] NKX_UI_EXPORT window_state& window_state_of(context& ui, std::string_view name);

    // ===========================================================================================================
    // Bars
    // ===========================================================================================================

    /// A bar's options (nkx_ui_bar).
    struct bar_options {
        bool on_top{true};     ///< Kept above the windows that aren't (still under modals and menus).
        bool activates{false}; ///< A press on it makes it Nuklear's focus and leaves no framed window active.
        bool input{true};      ///< Its widgets take the mouse; false: it is only painted (a screen shade).
    };

    /**
     * @brief nkx_ui_bar's scope: an unframed Nuklear window, begun when made and ended when destroyed; it tests true
     * while its content is to be built.
     *
     * Use it at the frame's top level (a debug check fails otherwise).
     */
    class NKX_UI_EXPORT [[nodiscard]] bar_window {
        public:
            /**
             * @brief Begins a bar.
             * @param ui The toolkit context.
             * @param name The bar's Nuklear window name.
             * @param bounds Its rectangle (screen coordinates), set every frame.
             * @param options Its options.
             */
            bar_window(context& ui, std::string_view name, nkx::rect bounds, const bar_options& options = {});
            /// Ends the bar's window.
            ~bar_window();
            bar_window(const bar_window&) = delete;
            bar_window& operator=(const bar_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the bar's content is to be built.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
    };
}

/**
 * @brief A framed window; its body builds the client area while the window is shown and not collapsed or an icon.
 *
 * Inside, nkx::content_region(ui) is the client area on the screen and nkx::remaining_height(ui) the height left
 * below the rows. Use it at the frame's top level. The arguments after the context are those of
 * nkx::ui::framed_window's constructors:
 *
 * - `(name, state, options)`: the caller's nkx::ui::window_state;
 * - `(name, options)`: the state kept by the toolkit under the name;
 * - `(name, open, state, options)` and `(name, open, options)`: shown while the caller's `bool open` is true; the
 *   window's close sets it to false.
 *
 * @code
 * nkx_ui_window(ui, "Inventory", state, {.title = "Inventory", .sizable = true}) { ... }
 * nkx_ui_window(ui, "Console", {.kind = nkx::ui::frame_kind::tool}) { ... }
 * nkx_ui_window(ui, "Notes", app.notes_open, app.notes, {.sizable = true}) { ... }
 * @endcode
 */
#define nkx_ui_window(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::framed_window, nkx_ui_window_, toolkit, __VA_ARGS__)

/**
 * @brief A bar: an unframed window at `bounds` (a taskbar, a tool strip, a screen shade).
 *
 * By default it is kept above the other windows and doesn't take activation from them: pressing it leaves the
 * active window active (see nkx::ui::bar_options). Its body builds its content; Nuklear draws the window's
 * background and the content draws the rest. Use it at the frame's top level.
 *
 * @code
 * nkx_ui_bar(ui, "Taskbar", {0, 572, 800, 28}) { ... }
 * nkx_ui_bar(ui, "Shade", ui.viewport(), {.input = false}) { ... }
 * @endcode
 */
#define nkx_ui_bar(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::bar_window, nkx_ui_bar_, toolkit, __VA_ARGS__)
