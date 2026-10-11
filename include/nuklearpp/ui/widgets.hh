#pragma once

/**
 * @file widgets.hh
 * @brief The toolkit's containers and lists: splitters, status bars, toolbars, tab bars and list views
 * (docs/design/toolkit.md §7)
 *
 * Each widget's state is kept by the toolkit under a name (for as long as its window lives), or is the caller's:
 * pass your own state object after the name (`*_state_of` reaches a kept one).
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/icon_view.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <initializer_list>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nkx::ui {

    // ===========================================================================================================
    // Splitter
    // ===========================================================================================================

    enum class split : std::uint8_t {
        horizontal, ///< side by side, the gap dragged left and right
        vertical,   ///< one above the other
    };

    struct splitter_options {
        split direction{split::horizontal};
        float height{0};      ///< 0: the rest of the window
        float initial{0.5f};  ///< the first pane's share, until dragged
        float min_pane{40};   ///< neither pane gets smaller
        float gap{6};         ///< the draggable gap's thickness
        bool scrollbars{true}; ///< the panes'
    };

    struct splitter_state {
        float ratio{-1};      ///< the first pane's share; < 0: options.initial
        bool dragging{false};
    };

    /// nkx_ui_splitter's scope
    class NKX_UI_EXPORT [[nodiscard]] splitter {
        public:
            splitter(context& ui, id name, const splitter_options& options = {});
            splitter(context& ui, id name, splitter_state& state, const splitter_options& options = {});
            ~splitter();
            splitter(const splitter&) = delete;
            splitter& operator=(const splitter&) = delete;

            /// nkx_ui_pane's work: begins pane 0, then (with the gap) pane 1; false if it is hidden
            bool begin_pane();
            void end_pane();

        private:
            void start();

            context& m_ui;
            splitter_state* m_state;
            id m_name;
            std::string m_pane_names[2]; ///< the panes' Nuklear groups
            splitter_options m_options;
            int m_pane{0};
            float m_first{0};   ///< the first pane's size
            float m_second{0};
            float m_height{0};
            bool m_group_open{false};
            bool m_begun{false}; ///< inside a window (outside one, its panes don't open: §31.15)
            splitter* m_outer{nullptr};
    };

    /// nkx_ui_pane's scope
    class NKX_UI_EXPORT [[nodiscard]] pane {
        public:
            explicit pane(context& ui);
            ~pane();
            pane(const pane&) = delete;
            pane& operator=(const pane&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

        private:
            splitter* m_splitter{nullptr};
            bool m_open{false};
    };

    // ===========================================================================================================
    // Status bar
    // ===========================================================================================================

    struct status_bar_options {
        float height{0}; ///< 0: from the font
    };

    /// The height a status bar of `options` takes at the window's bottom, its row's spacing included:
    /// `remaining_height(ui) - status_bar_height(ui)` is what the rows above it have (§26.5)
    [[nodiscard]] NKX_UI_EXPORT float status_bar_height(const context& ui, const status_bar_options& options = {});

    /// nkx_ui_status_bar's scope: at the bottom of the window; its sections are drawn when it ends
    class NKX_UI_EXPORT [[nodiscard]] status_bar {
        public:
            explicit status_bar(context& ui, const status_bar_options& options = {});
            ~status_bar();
            status_bar(const status_bar&) = delete;
            status_bar& operator=(const status_bar&) = delete;

            void add(std::string_view text, float width);

        private:
            struct section {
                std::string text;
                float width;
            };
            context& m_ui;
            float m_height{0};
            std::vector<section> m_sections;
            bool m_begun{false}; ///< inside a window (outside one, its sections do nothing: §31.15)
            status_bar* m_outer{nullptr};
    };

    /// A section of the status bar: `width` 0 shares the space the fixed ones leave
    NKX_UI_EXPORT void status_section(context& ui, std::string_view text, float width = 0);

    // ===========================================================================================================
    // Toolbar
    // ===========================================================================================================

    struct toolbar_options {
        float height{28};
    };

    /// nkx_ui_toolbar's scope: its buttons go left to right
    class NKX_UI_EXPORT [[nodiscard]] toolbar {
        public:
            explicit toolbar(context& ui, const toolbar_options& options = {});
            ~toolbar();
            toolbar(const toolbar&) = delete;
            toolbar& operator=(const toolbar&) = delete;

            /// The next slot's rectangle in the bar (layout-space coordinates), `width` wide
            [[nodiscard]] nkx::rect next(float width);
            [[nodiscard]] float height() const noexcept { return m_height; }

        private:
            context& m_ui;
            float m_height;
            float m_x{0};
            bool m_begun{false}; ///< inside a window (outside one, its buttons do nothing: §31.15)
            toolbar* m_outer{nullptr};
    };

    struct tool_button_options {
        bool disabled{false}; ///< (before `checked`, as a menu item's: §25.3)
        bool checked{false};
        std::string_view tooltip{};
        float width{0};       ///< 0: square for an image, the text's width for text
    };

    /// A toolbar button with text: true when clicked (never when disabled)
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result tool_button(context& ui, std::string_view text,
                                                               const tool_button_options& options = {});
    /// A toolbar button with an image
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result tool_button(context& ui, const struct nk_image& image,
                                                 const tool_button_options& options = {});
    /// A divider between groups of toolbar buttons
    NKX_UI_EXPORT void tool_separator(context& ui);

    // ===========================================================================================================
    // Press areas
    // ===========================================================================================================

    class press_state;
    /**
     * A region the application draws that acts as a push button (a calculator's key; docs/design/toolkit.md §22.3):
     * a left press where it shows and nothing covers it holds it, and let go over it, it is clicked. It reports as
     * nkx::button does: `active` while held with the mouse over it (draw it down), `clicked` on the release over it.
     * A modal over its window, or a disabled scope, lets a held press go. Inside the window being built.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result press_area(context& ui, press_state& state, nkx::rect bounds);

    /// A press on a press_area, held while the button is down: plain data the caller keeps. Build the area every
    /// frame while it is held, or cancel() it (a held press seen again after frames unbuilt is let go there)
    class press_state {
        public:
            /// Lets a held press go without its release (it then clicks nothing)
            void cancel() noexcept { m_held = false; }
            /// A press that began on the area is held
            [[nodiscard]] bool captured() const noexcept { return m_held; }

        private:
            friend nkx::button_result press_area(context& ui, press_state& state, nkx::rect bounds);
            bool m_held{false};
    };


    // ===========================================================================================================
    // Lists the application draws (§26.3)
    // ===========================================================================================================

    struct step_options {
        /// Items side by side (a one-row list, an icon list): Left and Right step too, as Up and Down do (§30.7)
        bool horizontal{false};
    };

    /// Up, Down, Page Up, Page Down, Home and End move `selected` within `count` rows (`page` a page's rows; none
    /// selected, as from just before the first: Down the first, Page Down the page's last, End the last). True if it
    /// moved. Call it while the list has the focus
    NKX_UI_EXPORT bool step_selection(context& ui, int& selected, int count, int page, const step_options& options = {});

    /// A press in a region the application draws, by the toolkit's rules (the hit test, a modal, a disabled scope)
    struct press_event {
        bool pressed{false};        ///< the left button went down in the region this frame
        bool double_clicked{false}; ///< and it was the second click of a double click
        nkx::point at{};            ///< where (the row it falls on is the application's arithmetic)

        [[nodiscard]] constexpr explicit operator bool() const noexcept { return pressed || double_clicked; }
    };

    /// A press in `area`, in the window being built (see press_event)
    [[nodiscard]] NKX_UI_EXPORT press_event press_in(context& ui, nkx::rect area);

    // ===========================================================================================================
    // Tabs
    // ===========================================================================================================

    /// A tab bar: draws the tabs and returns the current one (kept under `name`: tab_state_of reads or sets it, or
    /// pass the current tab to the form below). A press on a tab selects it.
    [[nodiscard]] NKX_UI_EXPORT int tab_bar(context& ui, id name, string_list labels);
    /// The same with the caller's current tab, identified by `name` (its keyboard focus: two bars with the same
    /// labels stay apart, and renaming a tab keeps the focus): changed when the user chose another tab
    NKX_UI_EXPORT nkx::widget_result tab_bar(context& ui, id name, int& current, string_list labels);
    /// The caller's current tab, identified by its labels: two bars with the same labels share the focus, and
    /// changing a label changes the identity (the named form above doesn't)
    NKX_UI_EXPORT nkx::widget_result tab_bar(context& ui, string_list labels, int& current);

    struct tab_page_options {
        float height{0}; ///< 0: the rest of the window
        bool scrollbars{true};
    };

    /// nkx_ui_tab_page's scope: the framed page under a tab bar (a group named `name`)
    class NKX_UI_EXPORT [[nodiscard]] tab_page {
        public:
            tab_page(context& ui, id name, const tab_page_options& options = {});
            ~tab_page();
            tab_page(const tab_page&) = delete;
            tab_page& operator=(const tab_page&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            bool m_open{false};
    };

    // ===========================================================================================================
    // List view
    // ===========================================================================================================

    struct list_column {
        std::string_view title;
        float width{0}; ///< 0: shares what the others leave
    };

    struct list_options {
        float height{0};       ///< 0: the rest of the window
        float row_height{0};   ///< 0: from the font
        std::vector<list_column> columns{}; ///< empty: one column and no header
        bool multi{false};     ///< Ctrl+click toggles a row, Shift+click selects a range (false: one row; the
                               ///< modifiers are ignored, and a selection of several rows is cut to one: §17.4)
    };

    /// A list view's state: selection, column widths, sorting, the row activated this frame
    struct NKX_UI_EXPORT list_state {
        std::vector<int> selection;   ///< selected rows, sorted
        int anchor{-1};               ///< where a Shift+click range starts
        std::vector<float> widths;    ///< column widths (as dragged); empty: from the options
        int sort_column{-1};          ///< the header last clicked; -1: none
        bool sort_ascending{true};
        /// A header click changed the sort: set as the list's header is built, until the list next starts (read
        /// before the list to sort its rows, or after it: §30.7)
        bool sort_changed{false};
        std::optional<int> activated{}; ///< the row double-clicked (or Entered) this frame
        int focus_row{-1};            ///< the row the keyboard is on

        [[nodiscard]] bool selected(int row) const noexcept;
        void select_only(int row);

      private:
        friend class list;
        int dragging_divider{-1};     ///< (the list's: a header divider held, §29.7)
    };

    /// nkx_ui_list's scope: a header, then the rows the application builds (only the visible ones)
    class NKX_UI_EXPORT [[nodiscard]] list {
        public:
            list(context& ui, id name, int row_count, const list_options& options = {});
            list(context& ui, id name, list_state& state, int row_count, const list_options& options = {});
            ~list();
            list(const list&) = delete;
            list& operator=(const list&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

            [[nodiscard]] int first_visible() const noexcept { return m_view.begin; }
            [[nodiscard]] int end_visible() const noexcept { return m_view.end; }

        private:
            friend struct internal_access; // its rows reach its parts (§29.7)

            [[nodiscard]] list_state& state() noexcept { return *m_state; }
            [[nodiscard]] std::span<const float> widths() const noexcept { return m_widths; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            /// The list has the keyboard's focus
            [[nodiscard]] bool focused() const noexcept { return m_focused; }
            /// Several rows may be selected (list_options::multi)
            [[nodiscard]] bool multi() const noexcept { return m_multi; }

            void start(id name, int row_count, const list_options& options);
            /// The keys of a focused list: moving the focus row, selecting, activating
            void keys(int row_count, float view_height, bool multi);
            void header(const list_options& options, float width);

            context& m_ui;
            list_state* m_state;
            struct nk_list_view m_view{};
            std::vector<float> m_widths;
            float m_row_height{0};
            bool m_open{false};
            bool m_focused{false};
            bool m_scroll_to_focus{false};
            bool m_multi{false};
            std::uint64_t m_id{0};
            list* m_outer{nullptr};
    };

    /// The rows to build in the list being built: `for (int i : nkx::ui::visible_rows(ui))`
    [[nodiscard]] NKX_UI_EXPORT std::ranges::iota_view<int, int> visible_rows(const context& ui);

    struct list_row_result {
        bool clicked{false};
        bool activated{false};  ///< double-clicked
        bool selected{false};
        bool hovered{false};
        nkx::rect bounds{};

        /// Tests as its click, as the other results test as their event (§25.6)
        [[nodiscard]] constexpr explicit operator bool() const noexcept { return clicked; }
    };

    struct list_row_options {
        nkx::optional<struct nk_image> icon{}; ///< drawn at the first column's start, as tall as the row
    };

    /// A row of the list being built: one text per column
    NKX_UI_EXPORT list_row_result list_row(context& ui, int row, string_list cells,
                                           const list_row_options& options = {});

    /// The state of list `name` in the current window (to read its selection outside its scope; inside the window,
    /// within the same identity scope)
    [[nodiscard]] NKX_UI_EXPORT list_state& list_state_of(context& ui, id name);
    /// The state of splitter `name` in the current window (its share, to save or to set)
    [[nodiscard]] NKX_UI_EXPORT splitter_state& splitter_state_of(context& ui, id name);
    /// The current tab of the named tab bar `name` in the current window (to read or set it)
    [[nodiscard]] NKX_UI_EXPORT int& tab_state_of(context& ui, id name);

    // ===========================================================================================================
    // Painter
    // ===========================================================================================================

    struct tab_view {
        std::string_view label;
        nkx::rect bounds{};
        bool current{false};
        bool hovered{false};
    };

    struct header_view {
        std::string_view title;
        nkx::rect bounds{};
        bool sorted{false};
        bool ascending{true};
    };

    /// What a widget painter is told to draw a list's row
    struct list_row_view {
        nkx::rect bounds{};
        std::span<const nkx::rect> cells;        ///< one per column
        std::span<const std::string_view> texts; ///< one per cell (empty past the row's own)
        const struct nk_image* icon{nullptr};    ///< at the first cell's start (null: none)
        bool selected{false};
        bool focused{false};                     ///< the list has the keyboard and this is its focus row
        bool hovered{false};
        const struct nk_user_font* font{nullptr};
    };

    struct status_view {
        std::string_view text;
        nkx::rect bounds{};
    };

    /// What a widget painter is told to draw a splitter's gap
    struct splitter_gap_view {
        nkx::rect bounds{};
        split direction{split::horizontal};
        bool active{false}; ///< held or under the mouse
    };

    /// What a widget painter is told to draw a tab bar
    struct tab_bar_view {
        nkx::rect bounds{};              ///< the whole row; the page's frame starts at its bottom
        std::span<const tab_view> tabs;
        const struct nk_user_font* font{nullptr};
    };

    /// What a widget painter is told to draw a list's header
    struct list_header_view {
        nkx::rect bounds{};
        std::span<const header_view> cells;
        const struct nk_user_font* font{nullptr};
    };

    /// What a widget painter is told to draw a status bar
    struct status_bar_view {
        nkx::rect bounds{};
        std::span<const status_view> sections;
        const struct nk_user_font* font{nullptr};
    };

    /// What a widget painter is told to draw a property grid's name cell
    struct property_name_view {
        nkx::rect bounds{};
        std::string_view name;
        int depth{0};                    ///< 1 inside a section
        const struct nk_user_font* font{nullptr};
    };

    /// What a widget painter is told to draw a property grid's section header
    struct property_section_view {
        nkx::rect bounds{};
        std::string_view title;
        bool open{false};
        const struct nk_user_font* font{nullptr};
    };

    /**
     * @brief How the containers and lists look. Every method has the flat default; an engine overrides what it
     * changes. Until engines carry painters (docs/design/toolkit.md §6.3) the context holds one.
     */
    class NKX_UI_EXPORT widget_painter {
        public:
            virtual ~widget_painter();
            /// The tabs (the view's bounds: the whole row; the page's frame starts at its bottom)
            virtual void tab_bar(const nkx::canvas& c, const tab_bar_view& bar, const resolved_theme& theme) const;
            virtual void splitter_gap(const nkx::canvas& c, const splitter_gap_view& gap,
                                      const resolved_theme& theme) const;
            virtual void tool_separator(const nkx::canvas& c, struct nk_rect bounds, const resolved_theme& theme) const;
            virtual void list_header(const nkx::canvas& c, const list_header_view& header,
                                     const resolved_theme& theme) const;
            /// A row's background, its icon and its cells' text
            virtual void list_row(const nkx::canvas& c, const list_row_view& row, const resolved_theme& theme) const;
            virtual void status_bar(const nkx::canvas& c, const status_bar_view& bar, const resolved_theme& theme) const;
            /// A tree view's row: its indent, expander, icon and label, the selection (docs/design/toolkit.md §7.3)
            virtual void tree_row(const nkx::canvas& c, const tree_row_view& row, const resolved_theme& theme) const;
            /// A property grid's name cell, and a section's header row
            virtual void property_name(const nkx::canvas& c, const property_name_view& cell,
                                       const resolved_theme& theme) const;
            virtual void property_section(const nkx::canvas& c, const property_section_view& row,
                                          const resolved_theme& theme) const;
            /// The focused widget's ring (the keyboard's focus, docs/design/toolkit.md §8)
            virtual void focus_ring(const nkx::canvas& c, struct nk_rect bounds, const resolved_theme& theme) const;
            /// An icon view's look: its titles' font and padding
            [[nodiscard]] virtual icon_view_metrics icon_metrics(const resolved_theme& theme,
                                                              const struct nk_user_font* font) const;
            /// A title's lines at most `width` wide (when `wrap`), broken at spaces
            [[nodiscard]] virtual std::vector<std::string> icon_title_lines(std::string_view title, float width,
                                                                            bool wrap,
                                                                            const struct nk_user_font* font) const;
            /// An icon view's item: its icon, its overlay, its title (selected: highlighted when the view is active)
            virtual void icon_item(const nkx::canvas& c, const icon_item_view& item, const resolved_theme& theme) const;
    };

    [[nodiscard]] NKX_UI_EXPORT const widget_painter& default_widget_painter();
}

/**
 * @brief Two panes with a draggable gap; the split is kept under `name` (or pass a splitter_state& after the name).
 *
 * Form: `nkx_ui_splitter(ui, "main", {.direction = nkx::ui::split::horizontal, .height = 300}) {
 *     nkx_ui_pane(ui) { ... }  nkx_ui_pane(ui) { ... } }`
 */
#define nkx_ui_splitter(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::splitter, nkx_ui_splitter_, toolkit, __VA_ARGS__)

/// @brief One pane of the enclosing nkx_ui_splitter (the first, then the second). Form: `nkx_ui_pane(ui) { ... }`
#define nkx_ui_pane(toolkit) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::pane, nkx_ui_pane_, toolkit)

/**
 * @brief The window's status bar, at its bottom: last in the window.
 *
 * Form: `nkx_ui_status_bar(ui) { nkx::ui::status_section(ui, "Ready"); nkx::ui::status_section(ui, "Ln 1", 80); }`
 */
#define nkx_ui_status_bar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::status_bar, nkx_ui_status_bar_, toolkit __VA_OPT__(,) __VA_ARGS__)

/// @brief A toolbar: `nkx_ui_toolbar(ui) { if (nkx::ui::tool_button(ui, "Open")) open(); }`
#define nkx_ui_toolbar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::toolbar, nkx_ui_toolbar_, toolkit __VA_OPT__(,) __VA_ARGS__)

/// @brief The page under a tab bar: `nkx_ui_tab_page(ui, "settings.page") { switch (tab) { ... } }`
#define nkx_ui_tab_page(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tab_page, nkx_ui_tab_page_, toolkit, __VA_ARGS__)

/**
 * @brief A list view of `row_count` rows, its state kept under `name` (or pass a list_state& after the name).
 *
 * Form: `nkx_ui_list(ui, "files", n, {.columns = {{"Name"}, {"Size", 80}}}) {
 *     for (int i : nkx::ui::visible_rows(ui)) nkx::ui::list_row(ui, i, {name[i], size[i]}); }`
 */
#define nkx_ui_list(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::list, nkx_ui_list_, toolkit, __VA_ARGS__)
