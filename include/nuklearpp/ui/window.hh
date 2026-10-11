#pragma once

/**
 * @file window.hh
 * @brief Framed windows: a frame and caption drawn by a painter, caption buttons, moving, sizing, minimize and
 * maximize policies, a system menu, activation (docs/design/toolkit.md §7.2)
 *
 * A framed window is a Nuklear window whose frame the toolkit runs: Nuklear keeps the window (its stacking order,
 * clipping and scrolling), the toolkit does the frame's behavior before the window's widgets see the mouse, and a
 * window_painter draws all of the frame. Its content goes in the client area, as in any window.
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace nkx::ui {
    // ===========================================================================================================
    // Options and state
    // ===========================================================================================================

    /// Caption buttons (combine with |)
    enum class caption_buttons : std::uint8_t {
        none = 0,
        close = 1,
        minimize = 2,
        maximize = 4,
    };

    [[nodiscard]] constexpr caption_buttons operator|(caption_buttons a, caption_buttons b) noexcept {
        return static_cast<caption_buttons>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
    }
    [[nodiscard]] constexpr bool has(caption_buttons set, caption_buttons b) noexcept {
        return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(b)) != 0;
    }

    /// What kind of frame: a hint to the painter, which sets the metrics
    enum class frame_kind : std::uint8_t {
        window, ///< a top-level window (a sizing border when sizable)
        dialog, ///< a fixed frame: modals and dialogs
        tool,   ///< a small caption: palettes, HUD panels
        none,   ///< no frame (options.drag_area makes part of the content drag it)
        child,  ///< a child window in an MDI area (nkx_ui_child gives it for `window`: docs/design/toolkit.md §27.1)
    };

    enum class show_state : std::uint8_t { normal, minimized, maximized, hidden };

    /// What the minimize button does
    enum class on_minimize : std::uint8_t {
        collapse, ///< the window shrinks to its caption (the button again restores it)
        hide,     ///< the window is hidden (show_state::hidden); the application shows it again
        report,   ///< only window_state::minimize_requested is set: the application decides (a dock, a taskbar)
        /// An icon: a child window's in its MDI area (docs/design/toolkit.md §27.6), a window's on the desktop (the
        /// viewport, §30.3). window_state::icon_at keeps where; a click opens its system menu, a drag moves it, a
        /// double click restores it
        icon,
    };

    enum class move_mode : std::uint8_t {
        live,    ///< the window follows the mouse
        outline, ///< an outline follows the mouse; the window moves (or is sized) on release
    };

    /**
     * @brief A framed window's state: plain data, so a game can save its layout. The toolkit clears its events when
     * the window is built and sets those that happen, mostly while it is built (a child's `activated`: when its MDI
     * area ends).
     */
    struct window_state {
        nkx::rect bounds{40, 40, 320, 240}; ///< the restored outer rectangle
        show_state show{show_state::normal};
        /// Minimized to an icon (a child's in its area, §27.6; a window's on the desktop, §30.3): where (none: the
        /// first free slot)
        nkx::optional<nkx::point> icon_at{};
        /// Minimized or hidden, a restore shows it maximized: it was maximized when last shown (the toolkit keeps
        /// it as it builds the window, as Windows' WPF_RESTORETOMAXIMIZED: §30.4)
        bool restore_maximized{false};
        // Its events (see above)
        bool closed{false};           ///< the close button, the system menu's Close, Alt+F4 (the window stays: hide it)
        /// Minimizing was asked (its button, the system menu, a key): the application's cue under `report` and
        /// `hide` (the toolkit has changed `show` under `collapse`, `hide` and `icon`)
        bool minimize_requested{false};
        /// The toolkit changed `show` (minimize, maximize, restore: a button, the system menu, a double click, a key;
        /// for an MDI child also its area's rules and commands, set when the area ends); `show` says to what (§29.5)
        bool show_changed{false};
        bool activated{false};        ///< it became the active window
        /// Its icon (a child's or a window's: §30.3) was clicked: its system menu opens (window_options::system_menu's,
        /// when it names one)
        bool icon_clicked{false};
    };

    /// Shows a minimized or hidden window again as it was (maximized, if `restore_maximized`); a maximized one normal
    constexpr void restore(window_state& state) noexcept {
        const bool down = state.show == show_state::minimized || state.show == show_state::hidden;
        state.show = down && state.restore_maximized ? show_state::maximized : show_state::normal;
    }

    struct window_options {
        std::string_view title{};      ///< default: the name
        frame_kind kind{frame_kind::window};
        caption_buttons buttons{caption_buttons::close};
        bool system_box{false};        ///< a box at the caption's left opening the system menu
        /// The window's icon, for painters that show it (Windows 95 draws it small in the system box); its texture
        /// must outlive the frame's rendering
        nkx::optional<struct nk_image> icon{};
        /// The application's menu for the system box, by its title (declared with nkx_ui_menu_at at
        /// window_system_box(), a child's at mdi_state::system_box()): the toolkit lays the box out and paints it
        /// pressed while that menu is lit, leaves presses on it to the menu, and opens it on an icon's click
        /// (§30.2). Empty: the toolkit's own system menu
        std::string_view system_menu{};
        std::string_view system_menu_group{}; ///< that menu's group (a menu bar's, for a box in the bar)
        /// A menu bar row under the caption (§30.1): frame_layout::menu_bar, the client below it. nkx_ui_menubar in
        /// the window's body goes there, and an MDI area in the window takes it as its mdi_options::menu_bar. A
        /// top-level window's (not an MDI child's)
        bool menu_bar{false};
        /// That bar's group (shared with nkx_ui_menu_at titles: system boxes; an MDI area's maximized child's system
        /// menu joins it). Default: the window's name
        std::string_view menu_group{};
        bool movable{true};
        bool sizable{false};
        /// Kept above the windows that aren't (palettes, "Always on Top"); still under modals and menus
        bool on_top{false};
        nkx::size min_size{80, 40};
        nkx::size max_size{0, 0}; ///< 0: unlimited
        on_minimize minimize{on_minimize::collapse};
        move_mode move{move_mode::live};
        float keep_visible{24};        ///< how much of the caption stays inside the viewport
        float snap{0};                 ///< snap to the viewport's and other framed windows' edges within this
        nkx::optional<nkx::rect> maximize_area{}; ///< default: the viewport
        bool close_keys{true};         ///< Alt+F4 closes it (when it is active and closable); false: it doesn't
        bool scrollbars{false};        ///< the client area scrolls
        nkx::optional<nkx::size> padding{}; ///< inside the client area; default: the style's window padding
        /// frame_kind::none: where pressing drags it (relative to the window's top left)
        nkx::optional<nkx::rect> drag_area{};
    };

    // ===========================================================================================================
    // The window painter
    // ===========================================================================================================

    /// The parts of a framed window
    enum class frame_part : std::uint8_t {
        none, client, caption, system_box, close, minimize, maximize, frame,
        left, right, top, bottom, top_left, top_right, bottom_left, bottom_right,
    };

    [[nodiscard]] constexpr bool is_sizing(frame_part p) noexcept { return p >= frame_part::left; }

    /// What a window painter is told
    struct frame_view {
        nkx::rect bounds{};
        std::string_view title;
        frame_kind kind{frame_kind::window};
        caption_buttons buttons{caption_buttons::none};
        bool system_box{false};
        bool sizable{false};
        bool active{false};
        bool maximized{false};      ///< the maximize button shows "restore"
        bool collapsed{false};      ///< minimized to its caption
        frame_part hovered{frame_part::none};
        frame_part pressed{frame_part::none}; ///< a caption button held down with the mouse over it
        bool system_menu_open{false}; ///< its system menu is open
        font_ref font{};
        const struct nk_image* icon{nullptr}; ///< window_options::icon
        /// A maximized child's: where its system box and caption buttons go (its parent's menu bar: §27.6); it has
        /// no frame then
        nkx::optional<nkx::rect> menu_bar{};
        /// Minimized to an icon, a child's or a window's (§27.6, §30.3): `bounds` is the icon (at its place,
        /// icon_slot_metrics' size); the layout's `system_box` is what the mouse takes, `title` where its title goes
        bool iconic{false};
    };

    /// Where icons go, a child's in its MDI area (§27.6) and a window's on the desktop (§30.3): slots of `cell`, the
    /// icon `icon` big in each
    struct icon_slot_metrics {
        nkx::size cell{80, 64};
        nkx::size icon{32, 32};
    };

    /// Where a frame's parts are (screen coordinates); empty rectangles for parts it hasn't
    struct frame_layout {
        nkx::rect caption{};    ///< the caption bar, buttons included
        nkx::rect title{};      ///< where the title goes
        nkx::rect system_box{};
        nkx::rect close{};
        nkx::rect minimize{};
        nkx::rect maximize{};
        nkx::rect client{};
        /// window_options::menu_bar's row: the painter may lay it out, else the toolkit takes it from the client's
        /// top (menu_bar_height() high)
        nkx::rect menu_bar{};
        float grip{0};               ///< sizing: how far in from the outer edge a border takes the mouse
        float corner{0};             ///< sizing: how far along an edge from a corner the corner takes the mouse
    };

    /**
     * @brief How framed windows look. The painter lays the frame out (the toolkit hit-tests that layout) and draws
     * all of it: Nuklear draws none of the frame. The default is flat and derived from nk_style's window header.
     */
    class NKX_UI_EXPORT window_painter {
        public:
            virtual ~window_painter();
            /// A frame: normal, maximized (in its area) or collapsed to its caption
            [[nodiscard]] virtual frame_layout lay_out(const frame_view& v, const resolved_theme& t) const;
            virtual void frame(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                               const resolved_theme& t) const;
            /// A window or a child minimized to an icon (`v.iconic`: §27.6, §30.3): `bounds` is the icon at its place,
            /// the layout's `system_box` what the mouse takes, `title` where its title goes, any caption buttons it
            /// shows
            [[nodiscard]] virtual frame_layout lay_out_icon(const frame_view& v, const resolved_theme& t) const;
            virtual void icon(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                              const resolved_theme& t) const;
            /// A maximized child's controls in its parent's menu bar (`v.menu_bar`: §27.6): no frame, the client the
            /// bounds; the system box and caption buttons in the bar
            [[nodiscard]] virtual frame_layout lay_out_bar_controls(const frame_view& v, const resolved_theme& t) const;
            virtual void bar_controls(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                                      const resolved_theme& t) const;
            /// A move or size outline (move_mode::outline), drawn above every window
            virtual void outline(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& t) const;
            /// Icon slots: a child's in its area (§27.6), a window's on the desktop (§30.3)
            [[nodiscard]] virtual icon_slot_metrics icon_slots(const resolved_theme& t) const;
    };

    [[nodiscard]] NKX_UI_EXPORT const window_painter& default_window_painter();

    /// The part of a laid-out frame under `p` (the toolkit's hit test, for painters' tests)
    [[nodiscard]] NKX_UI_EXPORT frame_part hit_test(const frame_view& v, const frame_layout& l, nkx::point p);

    /// The outer size a frame needs around a client area of `client` (the painter's insets)
    [[nodiscard]] NKX_UI_EXPORT nkx::size outer_size(const context& ui, nkx::size client,
                                                          const window_options& options = {});
    /// The same for an MDI child of `options` (its frame a child's, whatever `options.kind` says, as nkx_ui_child
    /// makes it): its window_state::bounds for a client area of `client` (§32.6)
    [[nodiscard]] NKX_UI_EXPORT nkx::size child_outer_size(const context& ui, nkx::size client,
                                                                const window_options& options = {});

    /**
     * @brief Where a new top-level window goes when the application has no place for it (as CW_USEDEFAULT): each
     * call the next step down and right from `area`'s top left (default: the viewport), a sizable frame's top inset
     * apart, from the top left again past a quarter of the area (§30.4)
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::point next_cascade_position(context& ui, nkx::optional<nkx::rect> area = {});

    /// The desktop's icons (windows minimized with on_minimize::icon) to their slots from the viewport's bottom left,
    /// in the order they are next built, as the MDI area's arrange_icons() (§30.3)
    NKX_UI_EXPORT void arrange_window_icons(context& ui);

    // ===========================================================================================================
    // Activation and the cursor
    // ===========================================================================================================

    /// The framed window `name` is the active one (under a modal: the top modal is)
    [[nodiscard]] NKX_UI_EXPORT bool is_window_active(const context& ui, std::string_view name);
    /// The active framed window's name (under a modal: the top modal's), empty for none or a hidden one; valid while
    /// the window is (Nuklear keeps a name's first NK_WINDOW_MAX_NAME - 1 bytes) (§30.4)
    [[nodiscard]] NKX_UI_EXPORT std::string_view active_window(const context& ui);
    /// Makes framed window `name` active and brings it to the front; a hidden one, or one not built yet, when it is
    /// next built shown (§28.1, §31.7). A new window coming up that frame doesn't take activation from it
    NKX_UI_EXPORT void activate_window(context& ui, std::string_view name);

    /// Starts moving framed window `name` by the keyboard, as its system menu's Move does: the arrow keys move it,
    /// the mouse too; Enter or a click ends, Escape goes back. For applications with their own system menu. Nothing
    /// where the menu grays Move (not movable, not normal: §28.3)
    NKX_UI_EXPORT void begin_keyboard_move(context& ui, std::string_view name);
    /// The same for its Size: the first arrow key picks the border to size
    NKX_UI_EXPORT void begin_keyboard_size(context& ui, std::string_view name);

    /// Where framed window `name`'s system box was laid out last frame (empty without one)
    [[nodiscard]] NKX_UI_EXPORT nkx::rect window_system_box(const context& ui, std::string_view name);

    /**
     * A window above Nuklear window `name` covers `p` (a framed window, a menu, any window begun after it in the
     * stacking order). For applications that read the mouse themselves: a press there isn't theirs.
     */
    [[nodiscard]] NKX_UI_EXPORT bool covered(const context& ui, std::string_view name, nkx::point p);

    /**
     * A modal blocks Nuklear window `name`: the toolkit hides the mouse from it (far off, the button up). For
     * applications that hold a press themselves (an icon_view_state or scrollbar_state updated directly): cancel it
     * then, as Windows cancels a capture when a modal comes up (docs/design/toolkit.md §17.6).
     */
    [[nodiscard]] NKX_UI_EXPORT bool blocked_by_modal(const context& ui, std::string_view name);

    enum class cursor_shape : std::uint8_t { arrow, size_we, size_ns, size_nwse, size_nesw };

    /// The cursor the frame under the mouse (or the drag going on) wants; after the windows are built
    [[nodiscard]] NKX_UI_EXPORT cursor_shape cursor_hint(const context& ui);

    // ===========================================================================================================
    // The scope (use the macro)
    // ===========================================================================================================

    /// nkx_ui_window's scope: open while its client area is built
    class NKX_UI_EXPORT [[nodiscard]] framed_window {
        public:
            framed_window(context& ui, std::string_view name, window_state& state, const window_options& options = {});
            /// The state kept by the toolkit (pinned under the name)
            framed_window(context& ui, std::string_view name, const window_options& options = {});
            ~framed_window();
            framed_window(const framed_window&) = delete;
            framed_window& operator=(const framed_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            void begin(std::string_view name, window_state& state, const window_options& options);

            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
            bool m_pushed{false}; ///< the frame changed the style, to restore after nk_end (§19.1)
    };

    /// The state of a framed window that keeps its own (nkx_ui_window without a state)
    [[nodiscard]] NKX_UI_EXPORT window_state& window_state_of(context& ui, std::string_view name);

    // ===========================================================================================================
    // Bars
    // ===========================================================================================================

    struct bar_options {
        bool on_top{true};     ///< kept above the windows that aren't (under modals and menus)
        bool activates{false}; ///< a press on it makes it Nuklear's focus and leaves no framed window active
        bool input{true};      ///< its widgets take the mouse (false: a shade, painted only)
    };

    /// nkx_ui_bar's scope: an unframed Nuklear window, open while its content is built
    class NKX_UI_EXPORT [[nodiscard]] bar_window {
        public:
            bar_window(context& ui, std::string_view name, nkx::rect bounds, const bar_options& options = {});
            ~bar_window();
            bar_window(const bar_window&) = delete;
            bar_window& operator=(const bar_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
    };
}

/**
 * @brief A framed window; its body builds the client area while the window is shown and not collapsed. Inside,
 * nkx::content_region(ui) is the client area on the screen, nkx::remaining_height(ui) the height left below the rows.
 *
 * Forms: `nkx_ui_window(ui, "Inventory", state, {.title = "Inventory", .sizable = true}) { ... }` (the caller's
 * window_state) and `nkx_ui_window(ui, "Console", {.kind = nkx::ui::frame_kind::tool}) { ... }` (kept by name)
 */
#define nkx_ui_window(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::framed_window, nkx_ui_window_, toolkit, __VA_ARGS__)

/**
 * @brief A bar: an unframed window at `bounds` (a taskbar, a tool strip, a screen shade), by default kept above the
 * other windows and not taking activation from them: pressing it leaves the active window active. Its body builds
 * its content; Nuklear draws the window's background, the content draws the rest.
 *
 * `nkx_ui_bar(ui, "Taskbar", {0, 572, 800, 28}) { ... }`
 */
#define nkx_ui_bar(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::bar_window, nkx_ui_bar_, toolkit, __VA_ARGS__)
