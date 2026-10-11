#pragma once

/**
 * @file menu.hh
 * @brief The toolkit's menus: menu bars, menus at any title, submenus and context menus, with desktop tracking
 * (press, drag along the titles, release on an item; or click, then click), unclipped popups and painters
 * (docs/design/toolkit.md §5.2, §6)
 *
 * Items use Windows' markup: `&` before the mnemonic letter (underlined; `&&` is a literal `&`), a tab before the
 * shortcut text, shown in its own column (`"&Open\tCtrl+O"`). A chosen item returns true from menu_item in the
 * frame of the click.
 */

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
    class menu_system;

    // ===========================================================================================================
    // Items
    // ===========================================================================================================

    /// How a popup differs from its look's usual ones (all zero: it doesn't): Windows 95's Start menu has 32-pixel
    /// items with large icons beside a banner, its submenus small icons
    struct popup_style {
        float item_height{0}; ///< its items' height (0: the look's, or the icons' if taller)
        float icon_size{0};   ///< room for its items' icons, square (0: none)
        float band{0};        ///< a band this wide inside its left border, which the painter fills (a banner)
    };

    struct menu_item_options {
        bool disabled{false}; ///< shown, highlighted under the mouse, but not chosen (a look draws it grayed)
        bool checked{false}; ///< a check mark (or a radio mark with `radio`)
        bool radio{false};
        /// Its icon, drawn in its popup's icon column (the popup's style gives it room). Its texture must outlive
        /// the frame's rendering
        nkx::optional<struct nk_image> icon{};
        /// Its identity in its menu, for labels that repeat or change (`.identity = key`); default: the label
        id identity{};
        /// Its shortcut, shown in the shortcut column (a `\t` in the label: that text instead): declare the keys
        /// once and take them with the same, `constexpr nkx::ui::keys save_keys = "Ctrl+S";` (§30.2)
        keys shortcut{key::none};
    };

    /// A submenu's options (nkx_ui_submenu)
    struct submenu_options {
        bool disabled{false};
        nkx::optional<struct nk_image> icon{}; ///< as an item's
        popup_style popup{};                   ///< its popup's style
        /// Its identity in its menu, for a label that changes ("Recent (3)"): its popup stays open; default: the label
        id identity{};
    };

    /// An item of the menu being built: true in the frame it is chosen
    [[nodiscard]] NKX_UI_EXPORT bool menu_item(context& ui, std::string_view text, const menu_item_options& options = {});

    /// A check item: chosen, it flips `value`; shown checked while it is set (as checkbox: §30.2). True if chosen
    NKX_UI_EXPORT bool menu_check(context& ui, std::string_view text, bool& value, const menu_item_options& options = {});
    /// A radio item: chosen, it sets `selected` to `value`; shown marked while they are equal (as radio). True if
    /// chosen
    NKX_UI_EXPORT bool menu_radio(context& ui, std::string_view text, int& selected, int value,
                                  const menu_item_options& options = {});

    /// A separator line between items
    NKX_UI_EXPORT void menu_separator(context& ui);

    // ===========================================================================================================
    // Titles
    // ===========================================================================================================

    /// Where a menu opened from a title goes: below the title (`below`, its top-left), or above it when it doesn't
    /// fit (`above_y`, its bottom), moved left to stay in the viewport
    struct title_options {
        std::string_view group{};                 ///< titles of one group switch while the mouse moves along them
        nkx::optional<nkx::point> below{};    ///< default: the title's bottom-left
        std::optional<float> above_y{};           ///< default: the title's top
        /// False: a press doesn't open it (open_menu does, e.g. on an icon's click, which a drag mustn't); the
        /// rectangle still takes double clicks and closes the open menu when clicked
        bool opens_on_press{true};
        /// A system menu box: Alt+Space opens it, and Alt (or F10) highlights the next title, not it
        bool system_box{false};
        popup_style popup{}; ///< its popup's style (menu bar titles and context menus have the look's)
    };

    /// True while the menu of title `title` in `group` is open (to paint a title the application draws itself)
    [[nodiscard]] NKX_UI_EXPORT bool is_menu_open(const context& ui, std::string_view title, std::string_view group = {});

    /// True while the title's menu is open, or the keyboard highlights the title (Alt or F10 pressed: the menu bar
    /// is active, its menus closed): for applications that paint their titles
    [[nodiscard]] NKX_UI_EXPORT bool is_menu_lit(const context& ui, std::string_view title, std::string_view group = {});

    /// Opens the menu of a title declared with nkx_ui_menu_at, as a click would (it stays open; for icons that
    /// open their menu when clicked rather than pressed)
    NKX_UI_EXPORT void open_menu(context& ui, std::string_view title, std::string_view group = {});

    /// Opens context menu `name` at `at` (a screen point) as a right click in its trigger does: from the keyboard
    /// (Shift+F10 on a focused list). In the window, and the identity scopes, that build the menu (§25.10)
    NKX_UI_EXPORT void open_context_menu(context& ui, id name, nkx::point at);

    /// True in the frame a double click landed on title `title` (its menu, opened by the first click, is closed;
    /// for system menu boxes, where a double click is Close)
    [[nodiscard]] NKX_UI_EXPORT bool menu_double_clicked(const context& ui, std::string_view title,
                                                         std::string_view group = {});

    // ===========================================================================================================
    // Painters (docs/design/toolkit.md §6.1)
    // ===========================================================================================================

    /// What a menu's layout needs from its look
    struct menu_metrics {
        font_ref font{}; ///< the items' and titles' font
        float border{1};           ///< around a popup
        float item_height{20};
        float separator_height{7};
        float label_left{20};      ///< from the border to the label (the check mark's column)
        float shortcut_gap{16};    ///< from the widest label to the shortcut column
        float right_margin{16};    ///< after the widest shortcut (or label), to the border
        float title_padding{8};    ///< a bar title's text from its left and right edges
        float submenu_overlap{0};  ///< a submenu overlapping its parent popup
        float band{0};             ///< a band inside the left border, before the items (popup_style::band)
        float icon_size{0};        ///< the items' icons, square (popup_style::icon_size); 0: none
        // The menu bar's layout
        float bar_height{0};       ///< its titles' height (0: item_height)
        float bar_line{0};         ///< the bar's line under its titles (the painter's `bar` draws it); menus drop below it
        float bar_inset{0};        ///< from the bar's left to its first title
        float bar_overlap{0};      ///< a bar's menu over the bar's bottom (Windows 3.1's border covers its line)
    };

    enum class menu_item_kind : std::uint8_t { command, separator, submenu };

    struct menu_item_view {
        std::string_view label;    ///< with `&` marks
        std::string_view shortcut; ///< the text after the tab
        menu_item_kind kind{menu_item_kind::command};
        bool grayed{false};
        bool checked{false};
        bool radio{false};
        bool highlighted{false};
        nkx::rect bounds{};   ///< the full inner width, after the band
        const struct nk_image* icon{nullptr};
    };

    struct menu_popup_view {
        nkx::rect bounds{};   ///< with its border
        float label_x{0};          ///< where labels start
        float shortcut_x{0};       ///< where shortcut texts start
        std::span<const menu_item_view> items;
    };

    struct menu_title_view {
        nkx::rect bounds{};
        std::string_view text;     ///< with `&` marks
        bool open{false};
        bool hovered{false};
    };

    /**
     * @brief How menus look. The toolkit lays out, tracks and calls these; a painter only draws. Each method has the
     * default look, so a painter overrides only what it changes (docs/design/toolkit.md §21.6). Until engines carry
     * painters (§6.3), the context holds one: context::set_menu_painter.
     */
    class NKX_UI_EXPORT menu_painter {
        public:
            virtual ~menu_painter();
            /// The metrics, for the theme and the font in effect. By default: from the theme's menu values
            [[nodiscard]] virtual menu_metrics metrics(const resolved_theme& theme, const struct nk_user_font* font) const;
            /// The metrics of a popup of `style`, from the usual ones `m`. By default: the style's band and icons (what
            /// it leaves at zero stays `m`'s); items as tall as the style says, else tall enough for the icons; the
            /// labels after the icons
            [[nodiscard]] virtual menu_metrics popup_metrics(const menu_metrics& m, const popup_style& style) const;
            /// A popup: its background, its border, its items. By default flat, Nuklear-like, from the theme
            virtual void popup(const nkx::canvas& c, const menu_popup_view& view, const menu_metrics& m,
                               const resolved_theme& theme) const;
            /// A bar title: by default its text, on the highlight while its menu is open
            virtual void bar_title(const nkx::canvas& c, const menu_title_view& view, const menu_metrics& m,
                                   const resolved_theme& theme) const;
            /// A bar title's width for its text (with `&` marks): by default the text and `title_padding` on each side
            [[nodiscard]] virtual float title_width(const menu_metrics& m, std::string_view text) const;
            /// The bar under its titles (its background, its line): by default nothing (the window's background)
            virtual void bar(const nkx::canvas& c, struct nk_rect bounds, const menu_metrics& m,
                             const resolved_theme& theme) const;
    };

    /// An item, as the layout sees it
    struct popup_item_desc {
        std::string_view label;    ///< with `&` marks
        std::string_view shortcut;
        menu_item_kind kind{menu_item_kind::command};
    };

    /// A popup's geometry
    struct popup_geometry {
        nkx::rect bounds{};
        float label_x{0};
        float shortcut_x{0};
        std::vector<nkx::rect> items;
    };

    /**
     * The layout every popup gets, at top-left `at`: a border; the band; items as tall as the metrics say; labels at
     * `label_left` from the band (or the border); shortcut texts left-aligned in a column `shortcut_gap` after the
     * widest label; `right_margin` after the widest shortcut (or label). For painters and their tests.
     */
    [[nodiscard]] NKX_UI_EXPORT popup_geometry lay_out_popup(std::span<const popup_item_desc> items, const menu_metrics& m,
                                                           nkx::point at);

    /// True while any menu is open
    [[nodiscard]] NKX_UI_EXPORT bool any_menu_open(const context& ui);

    /// The default painter (menu_painter's own methods): flat, Nuklear-like, from the toolkit theme
    [[nodiscard]] NKX_UI_EXPORT const menu_painter& default_menu_painter();


    /// A text with `&` marks taken apart (§26.5)
    struct mnemonic_text {
        std::string plain;                   ///< as drawn: the marks gone, `&&` one `&`
        std::size_t mark{std::string::npos}; ///< the marked letter's first byte in `plain`, or npos
    };

    /// `text`'s marks taken apart: a look that draws its own underline (GDI's) finds the letter here
    [[nodiscard]] NKX_UI_EXPORT mnemonic_text parse_mnemonics(std::string_view text);

    /// `text` shown as it is where `&` marks a mnemonic (a file's name in a menu): each `&` doubled
    [[nodiscard]] NKX_UI_EXPORT std::string escape_mnemonics(std::string_view text);

    /// Draws text with `&` marks: the marked letter underlined, `&&` a literal `&`
    NKX_UI_EXPORT void draw_mnemonic_text(const nkx::canvas& c, const struct nk_user_font* font, std::string_view text,
                                          nkx::point at, struct nk_color color);

    /// A menu bar's height as the menu painter lays it out: its titles and the line under them (§30.1)
    [[nodiscard]] NKX_UI_EXPORT float menu_bar_height(const context& ui);

    /// The width of text with `&` marks (the marks don't count)
    [[nodiscard]] NKX_UI_EXPORT float mnemonic_text_width(const struct nk_user_font* font, std::string_view text);

    // ===========================================================================================================
    // Scopes (use the macros)
    // ===========================================================================================================

    struct menubar_options {
        /// The bar's rectangle (screen coordinates, in the window being built). Default: the frame's menu bar row
        /// (window_options::menu_bar, §30.1), else a menu bar at the window's top (Nuklear's)
        nkx::optional<nkx::rect> bounds{};
        /// Its titles' group, shared with nkx_ui_menu_at titles of the same group (system menu boxes). Default:
        /// the frame row's window_options::menu_group, else the window's name: `open_menu(ui, "&File", "Editor")` (a
        /// framed window's whole name; a core window's as Nuklear keeps it, its first 63 bytes). In an MDI child, or
        /// in a window whose frame row has a bar, the default is a group of its own, which has no name: give one to
        /// reach it (§31.4)
        std::string_view group{};
        float indent{0}; ///< room before the first title, the painter's inset included (a maximized child's box)
    };

    /// nkx_ui_menubar's scope: a menubar, its titles laid out left to right as the menu painter says
    class NKX_UI_EXPORT [[nodiscard]] menubar {
        public:
            explicit menubar(context& ui, const menubar_options& options = {});
            ~menubar();
            menubar(const menubar&) = delete;
            menubar& operator=(const menubar&) = delete;

        private:
            context& m_ui;
            bool m_placed{false};
            nkx::optional<nkx::rect> m_outer_clip{}; ///< the frame's row: the body's clip, set back at the end
    };

    /// The scope of a menu, open while its body is built: bar_menu, menu_at, submenu and context_menu name its forms
    /// (nkx_ui_menu, nkx_ui_menu_at, nkx_ui_submenu, nkx_ui_context_menu)
    class NKX_UI_EXPORT [[nodiscard]] menu {
        public:
            struct in_bar_tag {};
            struct at_tag {};
            struct submenu_tag {};
            struct context_tag {};

            menu(in_bar_tag, context& ui, std::string_view title);
            menu(at_tag, context& ui, std::string_view title, nkx::rect hot, const title_options& options = {});
            menu(submenu_tag, context& ui, std::string_view label, const submenu_options& options = {});
            menu(context_tag, context& ui, id name, nkx::rect trigger);
            ~menu();
            menu(const menu&) = delete;
            menu& operator=(const menu&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            bool m_open{false};
    };

    // The four forms by name (the tags stay the macros' and these types' business)

    /// nkx_ui_menu's scope: a menu bar title
    class [[nodiscard]] bar_menu : public menu {
        public:
            bar_menu(context& ui, std::string_view title)
                : menu(in_bar_tag{}, ui, title) {
            }
    };

    /// nkx_ui_menu_at's scope: a title the application lays out at `hot`
    class [[nodiscard]] menu_at : public menu {
        public:
            menu_at(context& ui, std::string_view title, nkx::rect hot, const title_options& options = {})
                : menu(at_tag{}, ui, title, hot, options) {
            }
    };

    /// nkx_ui_submenu's scope: an item opening another popup at its side
    class [[nodiscard]] submenu : public menu {
        public:
            submenu(context& ui, std::string_view label, const submenu_options& options = {})
                : menu(submenu_tag{}, ui, label, options) {
            }
    };

    /// nkx_ui_context_menu's scope: a right click in `trigger` opens it at the mouse
    class [[nodiscard]] context_menu : public menu {
        public:
            context_menu(context& ui, id name, nkx::rect trigger)
                : menu(context_tag{}, ui, name, trigger) {
            }
    };
}

/**
 * @brief A menu bar: its nkx_ui_menu titles go left to right, as wide as the menu painter says, at the window's top
 * or at a rectangle the application gives (menubar_options).
 *
 * Form: `nkx_ui_menubar(ui) { nkx_ui_menu(ui, "&File") { ... } nkx_ui_menu(ui, "&Edit") { ... } }`, or
 * `nkx_ui_menubar(ui, {.bounds = bar, .group = "main"}) { ... }`
 */
#define nkx_ui_menubar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::menubar, nkx_ui_menubar_, toolkit __VA_OPT__(, ) __VA_ARGS__)

/**
 * @brief A menu bar title; its body runs while its menu is open, declaring the items.
 *
 * Form: `nkx_ui_menu(ui, "&File") { if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) open(); }`
 */
#define nkx_ui_menu(toolkit, title) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::bar_menu, nkx_ui_menu_, toolkit, title)

/**
 * @brief A title anywhere: `hot` (a screen rectangle the application draws) opens the menu when pressed. For
 * system menu boxes, icons and bars the application lays out itself.
 *
 * Form: `nkx_ui_menu_at(ui, "system", box, {.group = "main", .below = {box.x, box.y + box.h}}) { items }`, or
 * `nkx_ui_menu_at(ui, "system", box) { items }` (below the rectangle, no group). A title with its group is the
 * menu's identity, application-wide as a window's name (open_menu reaches it from anywhere): two windows' boxes need
 * two titles, or a group each
 */
#define nkx_ui_menu_at(toolkit, title, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::menu_at, nkx_ui_menu_at_, toolkit, title, __VA_ARGS__)

/**
 * @brief A submenu: an item that opens another popup at its side.
 *
 * Form: `nkx_ui_submenu(ui, "&Recent") { ...items... }` (also `nkx_ui_submenu(ui, "&Recent", {.disabled = true})`)
 */
#define nkx_ui_submenu(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::submenu, nkx_ui_submenu_, toolkit, __VA_ARGS__)

/**
 * @brief A context menu: a right click in `trigger` (a screen rectangle) opens it at the mouse. Its name is its
 * window's, within the identity scopes (docs/design/toolkit.md §24.1).
 *
 * Form: `nkx_ui_context_menu(ui, "row", row_bounds) { ...items... }`
 */
#define nkx_ui_context_menu(toolkit, name, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::context_menu, nkx_ui_context_menu_, toolkit, name, __VA_ARGS__)
