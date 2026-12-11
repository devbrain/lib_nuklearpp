#pragma once

/**
 * @file menu.hh
 * @brief The toolkit's menus: menu bars, menus at any title, submenus and context menus, with desktop-style
 * tracking, unclipped popups and painters.
 *
 * Menus track as on the desktop: press a title, drag along the titles and release on an item; or click a title, then
 * click an item. The keyboard works too: Alt alone or F10 lights the first menu bar title, Left and Right move along
 * the titles, Down or Enter opens a menu, Up and Down move in it, Right and Left open and close submenus, Enter
 * chooses, Escape goes back a level, letters choose by mnemonic. The popups belong to the toolkit's popup layer: they
 * are tracked when the frame begins and drawn above every window when it ends, so no window clips them.
 *
 * A menu's body is its scope (nkx_ui_menu, nkx_ui_menu_at, nkx_ui_submenu, nkx_ui_context_menu): it runs only while
 * the menu is open, declaring the items, and once more in the frame an item is chosen, when that item's menu_item()
 * returns true. Shortcuts therefore are taken outside menus (take_key()); an item only shows its shortcut.
 *
 * Items use Windows' markup: `&` before the mnemonic letter (underlined; `&&` is a literal `&`), and a tab before
 * the shortcut text, shown in its own column (`"&Open\tCtrl+O"`).
 *
 * @code
 * nkx_ui_menubar(ui) {
 *     nkx_ui_menu(ui, "&File") {
 *         if (nkx::ui::menu_item(ui, "&Open...", {.shortcut = open_keys})) open();
 *         nkx_ui_submenu(ui, "&Recent") { ... }
 *         nkx::ui::menu_separator(ui);
 *         if (nkx::ui::menu_item(ui, "E&xit")) quit();
 *     }
 *     nkx_ui_menu(ui, "&View") { nkx::ui::menu_check(ui, "&Status Bar", app.status_bar); }
 * }
 * @endcode
 *
 * How menus look is a menu_painter's business; the context holds one (context::set_menu_painter).
 */

#include <nuklearpp/image_ref.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <optional>
#include <span>
#include <vector>
#include <string>
#include <string_view>

namespace nkx::ui {
    // ===========================================================================================================
    // Items
    // ===========================================================================================================

    /// How a popup differs from its look's usual ones (all zero: it doesn't). Windows 95's Start menu has 32-pixel
    /// items with large icons beside a banner, and its submenus have small icons.
    struct popup_style {
        float item_height{0}; ///< Its items' height in pixels; 0: the look's, or the icons' (plus 4) if taller.
        float icon_size{0};   ///< Room for its items' icons, square, in pixels; 0: none.
        float band{0};        ///< A band this wide inside its left border, which the painter fills (a banner); 0: none.
    };

    /// A menu item's options.
    struct menu_item_options {
        bool disabled{false}; ///< Shown, highlighted under the mouse, but never chosen (the look draws it grayed).
        bool checked{false};  ///< Shows a check mark, or a radio mark with `radio`.
        bool radio{false};    ///< The mark is a radio mark (a dot) instead of a check mark.
        /// Its icon, drawn in its popup's icon column; the popup's style must give it room (popup_style::icon_size).
        /// Its texture must outlive the frame's rendering.
        nkx::optional<image_ref> icon{};
        /// Its identity in its menu, for labels that repeat or change (`.identity = key`). Default: the label up to
        /// its tab.
        id identity{};
        /// Its shortcut, shown in the shortcut column (a `\t` in the label shows that text instead). The item doesn't
        /// take the keys: declare them once and take them with take_key() too,
        /// `constexpr nkx::ui::keys save_keys = "Ctrl+S";`.
        keys shortcut{key::none};
    };

    /// A submenu's options (nkx_ui_submenu).
    struct submenu_options {
        bool disabled{false};                  ///< Shown grayed; it doesn't open.
        nkx::optional<image_ref> icon{};       ///< Its icon, as an item's (menu_item_options::icon).
        popup_style popup{};                   ///< Its popup's style.
        /// Its identity in its menu, for a label that changes ("Recent (3)"), so its popup stays open. Default: the
        /// label up to its tab.
        id identity{};
    };

    /**
     * @brief An item of the menu being built.
     *
     * @param ui The toolkit context.
     * @param text The label, with an optional `&` mnemonic and an optional tab before the shortcut text.
     * @param options Disabled, check mark, icon, identity, shortcut.
     * @return True in the frame it is chosen (by a click, a release after a drag, Enter or its mnemonic); false
     *         outside an open menu.
     */
    [[nodiscard]] NKX_UI_EXPORT bool menu_item(context& ui, std::string_view text, const menu_item_options& options = {});

    /**
     * @brief A check item: shown checked while `value` is set; chosen, it flips `value`, as checkbox() does.
     *
     * @param ui The toolkit context.
     * @param text The label, as menu_item()'s.
     * @param[in,out] value The state shown and flipped.
     * @param options As menu_item()'s; `checked` and `radio` are set from `value`.
     * @return True in the frame it is chosen.
     */
    NKX_UI_EXPORT bool menu_check(context& ui, std::string_view text, bool& value, const menu_item_options& options = {});

    /**
     * @brief A radio item: shown marked while `selected` equals `value`; chosen, it sets `selected` to `value`, as
     * radio() does.
     *
     * @param ui The toolkit context.
     * @param text The label, as menu_item()'s.
     * @param[in,out] selected The group's selected value.
     * @param value This item's value.
     * @param options As menu_item()'s; `checked` and `radio` are set by the item.
     * @return True in the frame it is chosen.
     */
    NKX_UI_EXPORT bool menu_radio(context& ui, std::string_view text, int& selected, int value,
                                  const menu_item_options& options = {});

    /// Adds a separator line between the items of the menu being built.
    NKX_UI_EXPORT void menu_separator(context& ui);

    // ===========================================================================================================
    // Titles
    // ===========================================================================================================

    /// Where a menu opened from an nkx_ui_menu_at title goes, and how the title behaves. The menu opens at `below`
    /// (its top-left), or above the title, its bottom at `above_y`, when it doesn't fit below; it is moved left to
    /// stay in the viewport.
    struct title_options {
        /// The title's group. Titles of one group switch while the mouse moves along them with a menu open. A
        /// title's identity is its text with its group.
        std::string_view group{};
        nkx::optional<nkx::point> below{};    ///< The menu's top-left; default: the title rectangle's bottom-left.
        /// Where the menu's bottom goes when it opens above the title; default: the title's top.
        std::optional<float> above_y{};
        /// False: a press doesn't open the menu (open_menu() does, e.g. on an icon's click, which a drag mustn't).
        /// The rectangle still takes double clicks and closes the open menu when clicked.
        bool opens_on_press{true};
        /// A system menu box: Alt+Space opens it, and Alt (or F10) lights the first other title of the menu bar, not
        /// this one.
        bool system_box{false};
        popup_style popup{}; ///< Its popup's style (menu bar titles and context menus have the look's).
    };

    /**
     * @brief True while the menu of a title is open, to paint a title the application draws itself.
     * @param ui The toolkit context.
     * @param title The title's text, as declared.
     * @param group The title's group (title_options::group, or a menu bar's); empty: none.
     */
    [[nodiscard]] NKX_UI_EXPORT bool is_menu_open(const context& ui, std::string_view title, std::string_view group = {});

    /**
     * @brief True while the title's menu is open, or the keyboard highlights the title (Alt or F10 lit the menu bar
     * with its menus closed): for applications that paint their titles.
     * @param ui The toolkit context.
     * @param title The title's text, as declared.
     * @param group The title's group; empty: none.
     */
    [[nodiscard]] NKX_UI_EXPORT bool is_menu_lit(const context& ui, std::string_view title, std::string_view group = {});

    /**
     * @brief Opens the menu of a title, as a click would: it stays open until an item is chosen or it is dismissed.
     *
     * For titles whose menu opens on a click rather than a press (title_options::opens_on_press false: an icon). It
     * can be called from anywhere, the frame's top level included. A title declared earlier in the frame opens in
     * the next frame.
     *
     * @param ui The toolkit context.
     * @param title The title's text, as declared.
     * @param group The title's group; empty: none.
     */
    NKX_UI_EXPORT void open_menu(context& ui, std::string_view title, std::string_view group = {});

    /**
     * @brief Opens a context menu as a right click in its trigger does: from the keyboard (an application's
     * shortcut on a focused list).
     *
     * nkx_ui_context_menu opens on Shift+F10 by itself when the focused control lies in its trigger.
     *
     * @param ui The toolkit context.
     * @param name The context menu's name. Call it in the window, and inside the identity scopes, that build the menu:
     *             a context menu's identity is its name within its window and those scopes.
     * @param at Where the menu opens (its top-left), in screen coordinates.
     * @pre Called inside a window (debug builds trap).
     */
    NKX_UI_EXPORT void open_context_menu(context& ui, id name, nkx::point at);

    /**
     * @brief True in the frame a double click landed on a title. The first click opened its menu; the double click
     * closes it. For system menu boxes, where a double click means Close.
     * @param ui The toolkit context.
     * @param title The title's text, as declared.
     * @param group The title's group; empty: none.
     */
    [[nodiscard]] NKX_UI_EXPORT bool menu_double_clicked(const context& ui, std::string_view title,
                                                         std::string_view group = {});

    // ===========================================================================================================
    // Painters
    // ===========================================================================================================

    /// What a menu's layout needs from its look. All lengths are in pixels.
    struct menu_metrics {
        font_ref font{}; ///< The items' and titles' font.
        float border{1};           ///< The border around a popup.
        float item_height{20};     ///< An item's height.
        float separator_height{7}; ///< A separator's height.
        float label_left{20};      ///< From the border (or the band) to the label: the check mark's column.
        float shortcut_gap{16};    ///< From the widest label to the shortcut column.
        float right_margin{16};    ///< After the widest shortcut (or label), to the border: the submenu arrow's column.
        float title_padding{8};    ///< A bar title's text from its left and right edges.
        float submenu_overlap{0};  ///< How far a submenu overlaps its parent popup.
        float band{0};             ///< A band inside the left border, before the items (popup_style::band).
        float icon_size{0};        ///< The items' icons, square (popup_style::icon_size); 0: none.
        // The menu bar's layout
        float bar_height{0};       ///< The bar's titles' height; 0: item_height.
        /// The bar's line under its titles (the painter's `bar` draws it); menus drop below it.
        float bar_line{0};
        float bar_inset{0};        ///< From the bar's left to its first title.
        /// How far a bar's menu overlaps the bar's bottom (Windows 3.1's border covers its line).
        float bar_overlap{0};
    };

    /// What a popup's item is: a `command` that is chosen, a `separator` line, or a `submenu` item that opens
    /// another popup.
    enum class menu_item_kind : std::uint8_t { command, separator, submenu };

    /// What a menu painter is told to draw an item.
    struct menu_item_view {
        std::string_view label;    ///< The label, with `&` marks.
        std::string_view shortcut; ///< The shortcut text (after the tab, or from the item's `shortcut`); empty: none.
        menu_item_kind kind{menu_item_kind::command}; ///< Command, separator or submenu.
        bool grayed{false};        ///< Disabled: drawn grayed.
        bool checked{false};       ///< Shows a mark.
        bool radio{false};         ///< The mark is a radio mark.
        bool highlighted{false};   ///< Under the mouse or the keyboard's highlight.
        nkx::rect bounds{};   ///< The item, the full inner width after the band, in screen coordinates.
        const struct nk_image* icon{nullptr}; ///< Its icon; null: none.
    };

    /// What a menu painter is told to draw a popup.
    struct menu_popup_view {
        nkx::rect bounds{};   ///< The popup, its border included, in screen coordinates.
        float label_x{0};          ///< Where labels start (screen x).
        float shortcut_x{0};       ///< Where shortcut texts start (screen x).
        std::span<const menu_item_view> items; ///< Its items, top to bottom.
    };

    /// What a menu painter is told to draw a menu bar title.
    struct menu_title_view {
        nkx::rect bounds{};   ///< The title, in screen coordinates.
        std::string_view text;     ///< The title's text, with `&` marks.
        bool open{false};          ///< Lit: its menu is open, or the keyboard highlights it.
        bool hovered{false};       ///< The mouse is over it.
    };

    /**
     * @brief How menus look. The toolkit lays out, tracks and calls these; a painter only draws.
     *
     * Each method has the default look (flat, Nuklear-like, from the toolkit theme), so a painter overrides only what
     * it changes. The context holds one: context::set_menu_painter (null: the default). The painter must outlive its
     * use.
     */
    class NKX_UI_EXPORT menu_painter {
        public:
            virtual ~menu_painter();
            /// Returns the metrics for the theme and the font in effect. By default from the theme's menu values: its
            /// item height, separator height and border width; the check and arrow columns from its padding and the
            /// font's height.
            [[nodiscard]] virtual menu_metrics metrics(const resolved_theme& theme, font_ref font) const;
            /**
             * @brief Returns the metrics of a popup of `style`, from the usual ones `m`.
             *
             * By default: the style's band and icon size (what it leaves at zero stays `m`'s); items as tall as the
             * style says, else tall enough for the icons; the labels after the icons.
             */
            [[nodiscard]] virtual menu_metrics popup_metrics(const menu_metrics& m, const popup_style& style) const;
            /// Draws a popup: its background, its border, its items. By default flat, Nuklear-like, from the theme.
            virtual void popup(const nkx::canvas& c, const menu_popup_view& view, const menu_metrics& m,
                               const resolved_theme& theme) const;
            /// Draws a bar title. By default its text, on the highlight while it is lit.
            virtual void bar_title(const nkx::canvas& c, const menu_title_view& view, const menu_metrics& m,
                                   const resolved_theme& theme) const;
            /// Returns a bar title's width for its text (with `&` marks). By default the text and `title_padding` on
            /// each side.
            [[nodiscard]] virtual float title_width(const menu_metrics& m, std::string_view text) const;
            /// Draws the bar under its titles (its background, its line), at `bounds` in screen coordinates. By default
            /// nothing (the window's background shows).
            virtual void bar(const nkx::canvas& c, nkx::rect bounds, const menu_metrics& m,
                             const resolved_theme& theme) const;
    };

    /// An item, as the popup layout sees it.
    struct popup_item_desc {
        std::string_view label;    ///< The label, with `&` marks.
        std::string_view shortcut; ///< The shortcut text; empty: none.
        menu_item_kind kind{menu_item_kind::command}; ///< Command, separator or submenu.
    };

    /// A popup's geometry, as lay_out_popup() computes it.
    struct popup_geometry {
        nkx::rect bounds{};         ///< The popup, its border included.
        float label_x{0};           ///< Where labels start.
        float shortcut_x{0};        ///< Where shortcut texts start.
        std::vector<nkx::rect> items; ///< Each item's rectangle, in the items' order.
    };

    /**
     * @brief The layout every popup gets, for painters and their tests.
     *
     * A border; the band; items as tall as the metrics say (separators `separator_height`); labels at `label_left`
     * from the band (or the border); shortcut texts left-aligned in a column `shortcut_gap` after the widest label;
     * `right_margin` after the widest shortcut (or label).
     *
     * @param items The items, top to bottom.
     * @param m The popup's metrics.
     * @param at The popup's top-left.
     * @return The popup's bounds, its label and shortcut columns and its items' rectangles.
     */
    [[nodiscard]] NKX_UI_EXPORT popup_geometry lay_out_popup(std::span<const popup_item_desc> items, const menu_metrics& m,
                                                           nkx::point at);

    /// True while any menu (a bar's, a title's, a context menu) is open.
    [[nodiscard]] NKX_UI_EXPORT bool any_menu_open(const context& ui);

    /// Returns the default painter (menu_painter's own methods): flat, Nuklear-like, from the toolkit theme.
    [[nodiscard]] NKX_UI_EXPORT const menu_painter& default_menu_painter();


    /// A text with `&` marks taken apart.
    struct mnemonic_text {
        std::string plain;                   ///< The text as drawn: the marks gone, `&&` one `&`.
        std::size_t mark{std::string::npos}; ///< The marked letter's first byte in `plain`, or npos.
    };

    /// Returns `text`'s marks taken apart: a look that draws its own underline (GDI's) finds the letter there.
    [[nodiscard]] NKX_UI_EXPORT mnemonic_text parse_mnemonics(std::string_view text);

    /// Returns `text` escaped to show as it is where `&` marks a mnemonic (a file's name in a menu): each `&` doubled.
    [[nodiscard]] NKX_UI_EXPORT std::string escape_mnemonics(std::string_view text);

    /**
     * @brief Draws text with `&` marks: the marked letter underlined, `&&` a literal `&`.
     * @param c The canvas.
     * @param font The font; null draws nothing.
     * @param text The text, with `&` marks.
     * @param at The text's top-left.
     * @param color The text's and the underline's color.
     */
    NKX_UI_EXPORT void draw_mnemonic_text(const nkx::canvas& c, font_ref font, std::string_view text,
                                          nkx::point at, nkx::color color);

    /// Returns a menu bar's height as the menu painter lays it out: its titles and the line under them.
    [[nodiscard]] NKX_UI_EXPORT float menu_bar_height(const context& ui);

    /// Returns the width of text with `&` marks in `font` (the marks don't count).
    [[nodiscard]] NKX_UI_EXPORT float mnemonic_text_width(font_ref font, std::string_view text);

    // ===========================================================================================================
    // Scopes (use the macros)
    // ===========================================================================================================

    /// A menu bar's options (nkx_ui_menubar).
    struct menubar_options {
        /// The bar's rectangle, in screen coordinates, in the window being built. Default: the frame's menu bar row
        /// (window_options::menu_bar) when the bar is in the framed window's own body, else a menu bar at the
        /// window's top (Nuklear's).
        nkx::optional<nkx::rect> bounds{};
        /**
         * Its titles' group, shared with nkx_ui_menu_at titles of the same group (system menu boxes). Default: the
         * frame row's window_options::menu_group, else the window's name (`open_menu(ui, "&File", "Editor")`: a
         * framed window's whole name, a core window's as Nuklear keeps it, its first 63 bytes). In an MDI child, and
         * for a second bar in a window whose frame has a menu bar row, the default is a group of the bar's own,
         * which has no name: give one to reach it.
         */
        std::string_view group{};
        /// Room before the first title, in pixels, the painter's inset included (a maximized child's box).
        float indent{0};
    };

    /// nkx_ui_menubar's scope: a menu bar, its titles laid out left to right as the menu painter says.
    class NKX_UI_EXPORT [[nodiscard]] menubar {
        public:
            /**
             * @brief Begins the bar and draws its background.
             * @param ui The toolkit context.
             * @param options Its rectangle, group and indent.
             * @pre Inside a window (debug builds trap; release builds make a bar that does nothing).
             */
            explicit menubar(context& ui, const menubar_options& options = {});
            /// Ends the bar.
            ~menubar();
            menubar(const menubar&) = delete;
            menubar& operator=(const menubar&) = delete;

        private:
            context& m_ui;
            bool m_placed{false};
            nkx::optional<nkx::rect> m_outer_clip{}; ///< the frame's row: the body's clip, set back at the end
    };

    /// The scope of a menu, open while its body is built. bar_menu, menu_at, submenu and context_menu name its forms
    /// (nkx_ui_menu, nkx_ui_menu_at, nkx_ui_submenu, nkx_ui_context_menu).
    class NKX_UI_EXPORT [[nodiscard]] menu {
        public:
            struct in_bar_tag {};  ///< Selects the menu bar title form.
            struct at_tag {};      ///< Selects the title-anywhere form.
            struct submenu_tag {}; ///< Selects the submenu form.
            struct context_tag {}; ///< Selects the context menu form.

            /// A menu bar title (bar_menu). Inside nkx_ui_menubar (debug builds trap otherwise).
            menu(in_bar_tag, context& ui, std::string_view title);
            /// A title the application lays out at `hot`, in screen coordinates (menu_at).
            menu(at_tag, context& ui, std::string_view title, nkx::rect hot, const title_options& options = {});
            /// A submenu item of the open menu being built (submenu).
            menu(submenu_tag, context& ui, std::string_view label, const submenu_options& options = {});
            /// A context menu that a right click in `trigger`, in screen coordinates, opens (context_menu).
            menu(context_tag, context& ui, id name, nkx::rect trigger);
            /// Ends the menu's scope.
            ~menu();
            menu(const menu&) = delete;
            menu& operator=(const menu&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the menu is open, and in the frame one of its items is chosen: its body declares the items.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            bool m_open{false};
    };

    // The four forms by name (the tags stay the macros' and these types' business)

    /// nkx_ui_menu's scope: a menu bar title.
    class [[nodiscard]] bar_menu : public menu {
        public:
            /**
             * @brief Adds the title to the enclosing menu bar and opens its scope while its menu is open.
             * @param ui The toolkit context.
             * @param title The title's text, with an optional `&` mnemonic; with the bar's group, its identity.
             * @pre Inside nkx_ui_menubar (debug builds trap).
             */
            bar_menu(context& ui, std::string_view title)
                : menu(in_bar_tag{}, ui, title) {
            }
    };

    /// nkx_ui_menu_at's scope: a title the application lays out itself.
    class [[nodiscard]] menu_at : public menu {
        public:
            /**
             * @brief Declares the title and opens its scope while its menu is open.
             * @param ui The toolkit context.
             * @param title The title's text; with `options.group`, the menu's identity, application-wide.
             * @param hot The rectangle that opens the menu when pressed, in screen coordinates (the application
             *            draws it).
             * @param options Group, placement, press behavior, system box, popup style.
             */
            menu_at(context& ui, std::string_view title, nkx::rect hot, const title_options& options = {})
                : menu(at_tag{}, ui, title, hot, options) {
            }
    };

    /// nkx_ui_submenu's scope: an item opening another popup at its side.
    class [[nodiscard]] submenu : public menu {
        public:
            /**
             * @brief Adds the submenu item to the menu being built and opens its scope while the submenu is open.
             * @param ui The toolkit context.
             * @param label The item's label, with an optional `&` mnemonic.
             * @param options Disabled (it doesn't open), icon, popup style, identity.
             */
            submenu(context& ui, std::string_view label, const submenu_options& options = {})
                : menu(submenu_tag{}, ui, label, options) {
            }
    };

    /// nkx_ui_context_menu's scope: a right click in a trigger rectangle opens it at the mouse.
    class [[nodiscard]] context_menu : public menu {
        public:
            /**
             * @brief Declares the trigger and opens the scope while the menu is open.
             *
             * The menu opens where the right button is released over the visible part of `trigger` (the last trigger
             * declared there wins), or under the focused control on Shift+F10 when that control lies in `trigger`.
             *
             * @param ui The toolkit context.
             * @param name The menu's name: its identity within the window being built and the identity scopes open.
             * @param trigger The rectangle a right click opens it in, in screen coordinates.
             */
            context_menu(context& ui, id name, nkx::rect trigger)
                : menu(context_tag{}, ui, name, trigger) {
            }
    };
}

/**
 * @brief A menu bar: its nkx_ui_menu titles go left to right, as wide as the menu painter says, at the window's top,
 * in the frame's menu bar row, or at a rectangle the application gives (menubar_options).
 *
 * The body always runs. Use it inside a window.
 *
 * @code
 * nkx_ui_menubar(ui) {
 *     nkx_ui_menu(ui, "&File") { ... }
 *     nkx_ui_menu(ui, "&Edit") { ... }
 * }
 * nkx_ui_menubar(ui, {.bounds = bar, .group = "main"}) { ... }
 * @endcode
 */
#define nkx_ui_menubar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::menubar, nkx_ui_menubar_, toolkit __VA_OPT__(, ) __VA_ARGS__)

/**
 * @brief A menu bar title, inside nkx_ui_menubar; its body runs while its menu is open, declaring the items.
 *
 * @code
 * nkx_ui_menu(ui, "&File") {
 *     if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) open();
 * }
 * @endcode
 */
#define nkx_ui_menu(toolkit, title) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::bar_menu, nkx_ui_menu_, toolkit, title)

/**
 * @brief A title anywhere: `hot` (a screen rectangle the application draws) opens the menu when pressed. For system
 * menu boxes, icons and bars the application lays out itself. The body runs while the menu is open.
 *
 * A title with its group is the menu's identity, application-wide as a window's name is (open_menu() reaches it from
 * anywhere): two windows' boxes need two titles, or a group each.
 *
 * @code
 * nkx_ui_menu_at(ui, "system", box, {.group = "main", .below = {box.x, box.y + box.h}}) { ... }
 * nkx_ui_menu_at(ui, "system", box) { ... } // below the rectangle, no group
 * @endcode
 */
#define nkx_ui_menu_at(toolkit, title, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::menu_at, nkx_ui_menu_at_, toolkit, title, __VA_ARGS__)

/**
 * @brief A submenu: an item of the enclosing menu that opens another popup at its side. The body runs while the
 * submenu is open.
 *
 * @code
 * nkx_ui_submenu(ui, "&Recent") { ... }
 * nkx_ui_submenu(ui, "&Recent", {.disabled = true}) { ... }
 * @endcode
 */
#define nkx_ui_submenu(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::submenu, nkx_ui_submenu_, toolkit, __VA_ARGS__)

/**
 * @brief A context menu: a right click in `trigger` (a screen rectangle) opens it at the mouse; Shift+F10 opens it
 * under the focused control when that control lies in the trigger. The body runs while the menu is open.
 *
 * Its name is its identity within the window being built and the identity scopes open: two windows' context menus
 * of one name are two menus.
 *
 * @code
 * nkx_ui_context_menu(ui, "row", row_bounds) {
 *     if (nkx::ui::menu_item(ui, "&Delete")) remove(row);
 * }
 * @endcode
 */
#define nkx_ui_context_menu(toolkit, name, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::context_menu, nkx_ui_context_menu_, toolkit, name, __VA_ARGS__)
