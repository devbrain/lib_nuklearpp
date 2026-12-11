#pragma once

/**
 * @file widgets.hh
 * @brief The toolkit's containers and lists: splitters, status bars, toolbars, press areas, tab bars, list views,
 * and the widget painter that draws them.
 *
 * Containers are scopes used through macros: nkx_ui_splitter with two nkx_ui_pane, nkx_ui_status_bar,
 * nkx_ui_toolbar, nkx_ui_tab_page and nkx_ui_list. Each is used inside a window: outside one, a debug build traps
 * and a release build makes a scope that does nothing.
 *
 * A stateful widget's state is kept by the toolkit under the widget's name, in its window and within the identity
 * scopes open (nkx_ui_id_scope), for as long as the window lives; the `*_state_of` functions reach it, from the same
 * window and scopes. Or the state is the caller's: pass your own state object after the name.
 *
 * @code
 * nkx_ui_toolbar(ui) {
 *     if (nkx::ui::tool_button(ui, "Open")) open();
 *     nkx::ui::tool_separator(ui);
 *     if (nkx::ui::tool_button(ui, "Save", {.disabled = !dirty})) save();
 * }
 * nkx_ui_splitter(ui, "main", {.height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui)}) {
 *     nkx_ui_pane(ui) { ... }
 *     nkx_ui_pane(ui) {
 *         nkx_ui_list(ui, "files", count, {.columns = {{"Name"}, {"Size", 80}}}) {
 *             for (int i : nkx::ui::visible_rows(ui)) nkx::ui::list_row(ui, i, {names[i], sizes[i]});
 *         }
 *     }
 * }
 * nkx_ui_status_bar(ui) { nkx::ui::status_section(ui, "Ready"); }
 * @endcode
 */

#include <nuklearpp/image_ref.hh>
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

    /// How a splitter's two panes are arranged.
    enum class split : std::uint8_t {
        horizontal, ///< Side by side; the gap is dragged left and right.
        vertical,   ///< One above the other; the gap is dragged up and down.
    };

    /// A splitter's options. Lengths are in pixels.
    struct splitter_options {
        split direction{split::horizontal}; ///< Side by side, or one above the other.
        float height{0};      ///< The splitter's height; 0: the rest of the window.
        float initial{0.5f};  ///< The first pane's share of the room, until the gap is dragged.
        float min_pane{40};   ///< Neither pane gets smaller (at most half the room).
        float gap{6};         ///< The draggable gap's thickness.
        bool scrollbars{true}; ///< The panes show scroll bars when their content overflows.
    };

    /// A splitter's state: the share the user dragged.
    struct splitter_state {
        float ratio{-1};      ///< The first pane's share of the room, set by dragging the gap; < 0: options.initial.
        bool dragging{false}; ///< The gap is held by the mouse.
    };

    /// nkx_ui_splitter's scope: two panes (nkx_ui_pane) with a draggable gap between them.
    class NKX_UI_EXPORT [[nodiscard]] splitter {
        public:
            /**
             * @brief Begins a splitter whose state is kept under `name`.
             * @param ui The toolkit context.
             * @param name Its identity in the window (splitter_state_of() reaches its state).
             * @param options Direction, height, initial share, minimum pane, gap, scroll bars.
             * @pre Inside a window or group (debug builds trap; release builds make a splitter whose panes don't open).
             */
            splitter(context& ui, id name, const splitter_options& options = {});
            /**
             * @brief Begins a splitter with the caller's state.
             * @param ui The toolkit context.
             * @param name Its identity in the window (its panes' Nuklear groups are named from it).
             * @param[in,out] state The share, kept by the caller.
             * @param options As in the other form.
             */
            splitter(context& ui, id name, splitter_state& state, const splitter_options& options = {});
            /// Ends the splitter.
            ~splitter();
            splitter(const splitter&) = delete;
            splitter& operator=(const splitter&) = delete;

            /// nkx_ui_pane's work: begins pane 0, then (after the gap) pane 1. Returns false when the pane isn't
            /// shown, and for a third pane.
            bool begin_pane();
            /// nkx_ui_pane's work: ends the pane begun.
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
            bool m_begun{false}; ///< inside a window (outside one, its panes don't open)
            splitter* m_outer{nullptr};
    };

    /// nkx_ui_pane's scope: a pane of the enclosing splitter, the first, then the second.
    class NKX_UI_EXPORT [[nodiscard]] pane {
        public:
            /// Begins the splitter's next pane. Inside nkx_ui_splitter (debug builds trap; release builds don't open).
            explicit pane(context& ui);
            /// Ends the pane.
            ~pane();
            pane(const pane&) = delete;
            pane& operator=(const pane&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True when the pane is shown: its body builds its content.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            splitter* m_splitter{nullptr};
            bool m_open{false};
    };

    // ===========================================================================================================
    // Status bar
    // ===========================================================================================================

    /// A status bar's options.
    struct status_bar_options {
        float height{0}; ///< The bar's height in pixels; 0: the font's height plus 6.
    };

    /// Returns the height a status bar of `options` takes at the window's bottom, its row's spacing included:
    /// `nkx::remaining_height(ui) - status_bar_height(ui)` is what the rows above it have.
    [[nodiscard]] NKX_UI_EXPORT float status_bar_height(const context& ui, const status_bar_options& options = {});

    /**
     * @brief nkx_ui_status_bar's scope: a bar at the bottom of the window, its sections drawn when the scope ends.
     *
     * It takes the rest of the window above it as empty room and puts the bar at the bottom, so it is the window's
     * last widget.
     */
    class NKX_UI_EXPORT [[nodiscard]] status_bar {
        public:
            /// Begins the bar. Inside a window (debug builds trap; release builds make a bar that does nothing).
            explicit status_bar(context& ui, const status_bar_options& options = {});
            /// Lays out and draws the sections.
            ~status_bar();
            status_bar(const status_bar&) = delete;
            status_bar& operator=(const status_bar&) = delete;

            /// status_section()'s work: adds a section `width` pixels wide (0: a share of the rest).
            void add(std::string_view text, float width);

        private:
            struct section {
                std::string text;
                float width;
            };
            context& m_ui;
            float m_height{0};
            std::vector<section> m_sections;
            bool m_begun{false}; ///< inside a window (outside one, its sections do nothing)
            status_bar* m_outer{nullptr};
    };

    /**
     * @brief Adds a section to the enclosing status bar, left to right, 4 pixels apart.
     * @param ui The toolkit context.
     * @param text The section's text (copied).
     * @param width Its width in pixels; 0: the sections of width 0 share what the fixed ones leave.
     * @pre Inside nkx_ui_status_bar (debug builds trap; release builds do nothing).
     */
    NKX_UI_EXPORT void status_section(context& ui, std::string_view text, float width = 0);

    // ===========================================================================================================
    // Toolbar
    // ===========================================================================================================

    /// A toolbar's options.
    struct toolbar_options {
        float height{28}; ///< The bar's height in pixels.
    };

    /// nkx_ui_toolbar's scope: its buttons go left to right, 2 pixels apart.
    class NKX_UI_EXPORT [[nodiscard]] toolbar {
        public:
            /// Begins the bar. Inside a window (debug builds trap; release builds make a bar that does nothing).
            explicit toolbar(context& ui, const toolbar_options& options = {});
            /// Ends the bar.
            ~toolbar();
            toolbar(const toolbar&) = delete;
            toolbar& operator=(const toolbar&) = delete;

            /// Returns the next slot's rectangle in the bar, `width` pixels wide, in the bar's layout-space
            /// coordinates (relative to the bar), and pushes it to the layout.
            [[nodiscard]] nkx::rect next(float width);
            /// Returns the bar's height in pixels.
            [[nodiscard]] float height() const noexcept { return m_height; }

        private:
            context& m_ui;
            float m_height;
            float m_x{0};
            bool m_begun{false}; ///< inside a window (outside one, its buttons do nothing)
            toolbar* m_outer{nullptr};
    };

    /// A toolbar button's options. `disabled` comes before `checked`, as in a menu item's options.
    struct tool_button_options {
        bool disabled{false}; ///< Grayed: never clicked, and it reports no mouse.
        bool checked{false};  ///< Drawn pressed (a toggle that is on).
        std::string_view tooltip{}; ///< Shown while the mouse is over it; empty: none.
        /// Its width in pixels; 0: square (the bar's height) for an image, the text's width plus padding for text.
        float width{0};
    };

    /**
     * @brief A toolbar button with text, in the enclosing nkx_ui_toolbar.
     *
     * Not focusable: a click doesn't move the keyboard's focus.
     *
     * @param ui The toolkit context.
     * @param text The button's text.
     * @param options Disabled, checked, tooltip, width.
     * @return As a push button's: tests true when clicked (never when disabled); its bounds (screen coordinates)
     *         can anchor a drop-down menu under it.
     * @pre Inside nkx_ui_toolbar (debug builds trap; release builds return an empty result).
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result tool_button(context& ui, std::string_view text,
                                                               const tool_button_options& options = {});
    /**
     * @brief A toolbar button with an image, in the enclosing nkx_ui_toolbar.
     * @param ui The toolkit context.
     * @param image The image.
     * @param options Disabled, checked, tooltip, width.
     * @return As the text form's.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result tool_button(context& ui, image_ref image,
                                                 const tool_button_options& options = {});
    /// Adds a divider (an 8-pixel slot) between groups of toolbar buttons, in the enclosing nkx_ui_toolbar.
    NKX_UI_EXPORT void tool_separator(context& ui);

    // ===========================================================================================================
    // Press areas
    // ===========================================================================================================

    class press_state;
    /**
     * @brief A region the application draws that acts as a push button (a calculator's key).
     *
     * A left press where the region shows and nothing covers it holds it; released over it, it is clicked. It
     * reports as nkx::button does: `active` while held with the mouse over it (draw it down), `clicked` on the release
     * over it, `hovered`, `entered` and `exited` by the toolkit's hit test. A modal over its window, or a disabled
     * scope, lets a held press go without a click.
     *
     * @param ui The toolkit context.
     * @param[in,out] state The press, kept by the caller.
     * @param bounds The region, in screen coordinates.
     * @return The press's state this frame; its bounds are `bounds`.
     * @pre Inside the window being built (debug builds trap; release builds return an empty result).
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result press_area(context& ui, press_state& state, nkx::rect bounds);

    /**
     * @brief A press on a press_area(), held while the mouse button is down: plain data the caller keeps.
     *
     * Build the area every frame while the press is held, or cancel() it. A held press seen again after frames in
     * which the area wasn't built, with the button up by then, is let go there: it clicks if the mouse is over the
     * area.
     */
    class press_state {
        public:
            /// Lets a held press go without its release (it then clicks nothing).
            void cancel() noexcept { m_held = false; }
            /// True while a press that began on the area is held.
            [[nodiscard]] bool captured() const noexcept { return m_held; }

        private:
            friend nkx::button_result press_area(context& ui, press_state& state, nkx::rect bounds);
            bool m_held{false};
    };


    // ===========================================================================================================
    // Lists the application draws
    // ===========================================================================================================

    /// step_selection()'s options.
    struct step_options {
        /// Items side by side (a one-row list, an icon list): Left and Right step too, as Up and Down do.
        bool horizontal{false};
    };

    /**
     * @brief Moves a selection by the keyboard in a list the application draws.
     *
     * Up, Down, Page Up, Page Down, Home and End (and Left and Right with `options.horizontal`) move `selected`
     * within `count` rows; one key is taken per call. With none selected (`selected` < 0), the move starts from just
     * before the first row: Down selects the first, Page Down the page's last, End the last. Call it while the list
     * has the focus: it takes the keys regardless.
     *
     * @param ui The toolkit context.
     * @param[in,out] selected The selected row; < 0: none.
     * @param count How many rows the list has; 0 or less does nothing.
     * @param page How many rows a page is (at least 1 is used).
     * @param options Whether Left and Right step too.
     * @return True if the selection moved.
     */
    NKX_UI_EXPORT bool step_selection(context& ui, int& selected, int count, int page, const step_options& options = {});

    /// A press in a region the application draws, by the toolkit's rules (the hit test, a modal, a disabled scope).
    struct press_event {
        bool pressed{false};        ///< The left button went down in the region this frame.
        bool double_clicked{false}; ///< The press in the region is the second click of a double click.
        /// The mouse's position, in screen coordinates (the row it falls on is the application's arithmetic). Left at
        /// (0, 0) when a disabled scope or a modal blocks the region.
        nkx::point at{};

        /// Tests true for a press or a double click.
        [[nodiscard]] constexpr explicit operator bool() const noexcept { return pressed || double_clicked; }
    };

    /**
     * @brief A press in `area`, in the window being built (see press_event).
     *
     * Nothing is reported in a disabled scope, in a window a modal blocks, or where `area` doesn't show or something
     * covers it.
     *
     * @param ui The toolkit context.
     * @param area The region, in screen coordinates.
     * @pre Inside a window (debug builds trap; release builds report nothing).
     */
    [[nodiscard]] NKX_UI_EXPORT press_event press_in(context& ui, nkx::rect area);

    // ===========================================================================================================
    // Tabs
    // ===========================================================================================================

    /**
     * @brief A tab bar whose current tab is kept under `name`: draws the tabs and returns the current one.
     *
     * A press on a tab selects it; with the focus, Left and Right step; Ctrl+Tab and Ctrl+Shift+Tab step anywhere in
     * its window while the window has the keyboard; a tab's `&` letter selects it and focuses the bar. The bar is a
     * Tab stop.
     *
     * @param ui The toolkit context.
     * @param name Its identity in the window, as a focus target and for its kept state (tab_state_of() reads or sets
     *             it).
     * @param labels The tabs' labels, with optional `&` mnemonics.
     * @return The current tab's index; -1 when there are no labels, or outside a window.
     * @pre Inside a window (debug builds trap).
     */
    [[nodiscard]] NKX_UI_EXPORT int tab_bar(context& ui, id name, string_list labels);
    /**
     * @brief A tab bar with the caller's current tab, identified by `name` as a focus target: two bars with the same
     * labels stay apart, and renaming a tab keeps the focus.
     *
     * Behaves as the kept form.
     *
     * @param ui The toolkit context.
     * @param name Its identity in the window as a focus target.
     * @param[in,out] current The current tab's index (brought within the labels).
     * @param labels The tabs' labels, with optional `&` mnemonics.
     * @return Core's widget result for the bar's row: `changed` when the user chose another tab this frame.
     */
    NKX_UI_EXPORT nkx::widget_result tab_bar(context& ui, id name, int& current, string_list labels);
    /**
     * @brief A tab bar with the caller's current tab, identified by its labels.
     *
     * Two bars with the same labels in one window are one focus target (a debug build traps: name them, with the
     * form above), and changing a label changes the identity.
     *
     * @param ui The toolkit context.
     * @param[in,out] current The current tab's index (brought within the labels).
     * @param labels The tabs' labels, with optional `&` mnemonics.
     * @return Core's widget result for the bar's row: `changed` when the user chose another tab this frame.
     */
    NKX_UI_EXPORT nkx::widget_result tab_bar(context& ui, int& current, string_list labels);

    /// A tab page's options.
    struct tab_page_options {
        float height{0}; ///< The page's height in pixels; 0: the rest of the window.
        bool scrollbars{true}; ///< The page shows scroll bars when its content overflows.
    };

    /// nkx_ui_tab_page's scope: the framed page under a tab bar, a Nuklear group named from `name`.
    class NKX_UI_EXPORT [[nodiscard]] tab_page {
        public:
            /**
             * @brief Begins the page.
             * @param ui The toolkit context.
             * @param name Its identity in the window (its scroll position is kept under it).
             * @param options Height, scroll bars.
             * @pre Inside a window (debug builds trap).
             */
            tab_page(context& ui, id name, const tab_page_options& options = {});
            /// Ends the page.
            ~tab_page();
            tab_page(const tab_page&) = delete;
            tab_page& operator=(const tab_page&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True when the page is shown: its body builds the content.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            bool m_open{false};
    };

    // ===========================================================================================================
    // List view
    // ===========================================================================================================

    /// A list view's column.
    struct list_column {
        std::string_view title; ///< The header's text.
        float width{0}; ///< Its width in pixels; 0: a share of what the fixed columns leave (at least 20).
    };

    /// A list view's options.
    struct list_options {
        float height{0};       ///< The list's height in pixels, header included; 0: the rest of the window.
        float row_height{0};   ///< A row's height in pixels; 0: the font's height plus 4.
        std::vector<list_column> columns{}; ///< The columns; empty: one column and no header.
        /// Several rows may be selected: Ctrl+click toggles a row, Shift+click selects a range, Space toggles the
        /// focus row. False: one row; the modifiers are ignored, and a selection of several rows made elsewhere is
        /// cut to one (the focus row's, else the first) when the list starts.
        bool multi{false};
    };

    /**
     * @brief A list view's state: the selection, column widths, sorting, and the row activated this frame.
     *
     * Kept by the toolkit (list_state_of()) or by the caller. The list brings it within its rows each frame before
     * using it: the focus row and the anchor at most at the last row, selected rows past it dropped.
     */
    struct NKX_UI_EXPORT list_state {
        std::vector<int> selection;   ///< The selected rows, sorted.
        int anchor{-1};               ///< Where a Shift+click or Shift+arrow range starts; -1: none.
        /// The columns' widths in pixels, as dragged in the header (0: a share of the rest). Set from the options
        /// when its size differs from the number of columns.
        std::vector<float> widths;
        int sort_column{-1};          ///< The header last clicked; -1: none.
        bool sort_ascending{true};    ///< The sort's direction: a second click on the same header flips it.
        /// A header click changed the sort: set as the list's header is built, until the list next starts (read it
        /// before the list to sort its rows, or after it).
        bool sort_changed{false};
        /// The row activated this frame (double-clicked, or Enter on the focus row); reset when the list starts. A
        /// double click sets it as its row is built.
        std::optional<int> activated{};
        int focus_row{-1};            ///< The row the keyboard is on; -1: none.

        /// True when `row` is selected.
        [[nodiscard]] bool selected(int row) const noexcept;
        /// Selects `row` alone and makes it the anchor.
        void select_only(int row);

      private:
        friend class list;
        int dragging_divider{-1};     ///< (the list's: a header divider held)
    };

    /**
     * @brief nkx_ui_list's scope: a header, then the rows the application builds (only the visible ones).
     *
     * A click on a row selects it (see list_options::multi); a double click activates it. Focused, the list takes
     * the keys: Up and Down move the focus row and select; Shift extends from the anchor and Ctrl moves only (with
     * `multi`); Space selects (toggles, with `multi`); Home, End and the page keys jump; Enter activates; the list
     * scrolls the focus row into view. A header click sorts by its column (again: the other way); dragging a
     * header's divider resizes its column.
     */
    class NKX_UI_EXPORT [[nodiscard]] list {
        public:
            /**
             * @brief Begins a list whose state is kept under `name`.
             * @param ui The toolkit context.
             * @param name Its identity in the window: a focus target, its kept state's name and its scroll's.
             * @param row_count How many rows it has (a very long list shows only as many as Nuklear can scroll to).
             * @param options Height, row height, columns, multiple selection.
             * @pre Inside a window (debug builds trap; release builds make a list that doesn't open).
             */
            list(context& ui, id name, int row_count, const list_options& options = {});
            /**
             * @brief Begins a list with the caller's state.
             * @param ui The toolkit context.
             * @param name Its identity in the window: a focus target and its scroll's name.
             * @param[in,out] state The selection, widths and sorting, kept by the caller.
             * @param row_count How many rows it has.
             * @param options As in the other form.
             */
            list(context& ui, id name, list_state& state, int row_count, const list_options& options = {});
            /// Ends the list.
            ~list();
            list(const list&) = delete;
            list& operator=(const list&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True when the list is shown: its body builds the visible rows.
            explicit operator bool() const & noexcept { return m_open; }

            /// Returns the first row to build.
            [[nodiscard]] int first_visible() const noexcept { return m_view.begin; }
            /// Returns the row after the last row to build.
            [[nodiscard]] int end_visible() const noexcept { return m_view.end; }

        private:
            friend struct internal_access; // its rows reach its parts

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

    /// Returns the rows to build in the list being built: `for (int i : nkx::ui::visible_rows(ui))`. Inside
    /// nkx_ui_list (debug builds trap; release builds return no rows).
    [[nodiscard]] NKX_UI_EXPORT std::ranges::iota_view<int, int> visible_rows(const context& ui);

    /// What list_row() reports.
    struct list_row_result {
        bool clicked{false};    ///< The row was clicked this frame (a left press on it).
        bool activated{false};  ///< The row was activated this frame: double-clicked, or Enter on the focus row.
        bool selected{false};   ///< The row is selected (after this frame's click).
        bool hovered{false};    ///< The mouse is over the row.
        nkx::rect bounds{};     ///< The row across all its columns, in screen coordinates.

        /// Tests as its click, as the other results test as their event.
        [[nodiscard]] constexpr explicit operator bool() const noexcept { return clicked; }
    };

    /// A list row's options.
    struct list_row_options {
        nkx::optional<image_ref> icon{}; ///< Drawn at the first column's start, as tall as the row.
    };

    /**
     * @brief A row of the list being built, one text per column.
     * @param ui The toolkit context.
     * @param row The row's index (from visible_rows()).
     * @param cells The texts, one per column; missing ones are empty.
     * @param options Its icon.
     * @return The row's click, activation, selection, hover and bounds.
     * @pre Inside nkx_ui_list (debug builds trap; release builds return an empty result).
     */
    NKX_UI_EXPORT list_row_result list_row(context& ui, int row, string_list cells,
                                           const list_row_options& options = {});

    /// Returns the state of the list `name` in the current window, to read its selection outside its scope: inside
    /// the window, within the same identity scopes.
    [[nodiscard]] NKX_UI_EXPORT list_state& list_state_of(context& ui, id name);
    /// Returns the state of the splitter `name` in the current window (its share, to save or to set).
    [[nodiscard]] NKX_UI_EXPORT splitter_state& splitter_state_of(context& ui, id name);
    /// Returns the current tab of the tab bar kept under `name` in the current window, to read or set it.
    [[nodiscard]] NKX_UI_EXPORT int& tab_state_of(context& ui, id name);

    // ===========================================================================================================
    // Painter
    // ===========================================================================================================

    /// A tab, as a widget painter is told to draw it.
    struct tab_view {
        std::string_view label; ///< The label, with `&` marks.
        nkx::rect bounds{};     ///< The tab, in screen coordinates.
        bool current{false};    ///< It is the current tab.
        bool hovered{false};    ///< The mouse is over it.
    };

    /// A list header's cell, as a widget painter is told to draw it.
    struct header_view {
        std::string_view title; ///< The column's title.
        nkx::rect bounds{};     ///< The cell, in screen coordinates.
        bool sorted{false};     ///< The list is sorted by this column.
        bool ascending{true};   ///< The sort's direction, when sorted.
    };

    /// What a widget painter is told to draw a list's row.
    struct list_row_view {
        nkx::rect bounds{};                      ///< The row across its columns, in screen coordinates.
        std::span<const nkx::rect> cells;        ///< One per column.
        std::span<const std::string_view> texts; ///< One per cell (empty past the row's own).
        const struct nk_image* icon{nullptr};    ///< At the first cell's start; null: none.
        bool selected{false};                    ///< The row is selected.
        bool focused{false};                     ///< The list has the keyboard and this is its focus row.
        bool hovered{false};                     ///< The mouse is over the row.
        font_ref font{};                         ///< The font in effect.
    };

    /// A status bar's section, as a widget painter is told to draw it.
    struct status_view {
        std::string_view text; ///< The section's text.
        nkx::rect bounds{};    ///< The section, in screen coordinates.
    };

    /// What a widget painter is told to draw a splitter's gap.
    struct splitter_gap_view {
        nkx::rect bounds{};                 ///< The gap, in screen coordinates.
        split direction{split::horizontal}; ///< The splitter's direction.
        bool active{false}; ///< Held, or under the mouse.
    };

    /// What a widget painter is told to draw a tab bar.
    struct tab_bar_view {
        nkx::rect bounds{};              ///< The whole row; the page's frame starts at its bottom.
        std::span<const tab_view> tabs;  ///< The tabs, left to right.
        font_ref font{};                 ///< The font in effect.
    };

    /// What a widget painter is told to draw a list's header.
    struct list_header_view {
        nkx::rect bounds{};                 ///< The header's row, in screen coordinates.
        std::span<const header_view> cells; ///< The cells, one per column, lined up with the rows' columns.
        font_ref font{};                    ///< The font in effect.
    };

    /// What a widget painter is told to draw a status bar.
    struct status_bar_view {
        nkx::rect bounds{};                   ///< The bar, in screen coordinates.
        std::span<const status_view> sections; ///< The sections, left to right.
        font_ref font{};                      ///< The font in effect.
    };

    /// What a widget painter is told to draw a property grid's name cell.
    struct property_name_view {
        nkx::rect bounds{};              ///< The cell, in screen coordinates.
        std::string_view name;           ///< The property's name.
        int depth{0};                    ///< Sections around the row: 0 at the top level, 1 inside a section, ...
        font_ref font{};                 ///< The font in effect.
    };

    /// What a widget painter is told to draw a property grid's section header.
    struct property_section_view {
        nkx::rect bounds{};     ///< The header row, in screen coordinates.
        std::string_view title; ///< The section's title.
        bool open{false};       ///< The section is expanded.
        font_ref font{};        ///< The font in effect.
    };

    /**
     * @brief How the containers and lists look: tab bars, splitter gaps, toolbar separators, list headers and rows,
     * status bars, tree rows, property grids, the focus ring and icon views.
     *
     * Every method has the flat default look, from the toolkit theme; a painter overrides only what it changes. The
     * context holds one: `ui.set_widget_painter(&p)` (null: the default). The painter must outlive its use.
     */
    class NKX_UI_EXPORT widget_painter {
        public:
            virtual ~widget_painter();
            /// Draws the tabs (the view's bounds: the whole row; the page's frame starts at its bottom). By default
            /// flat tabs with a line open under the current one.
            virtual void tab_bar(const nkx::canvas& c, const tab_bar_view& bar, const resolved_theme& theme) const;
            /// Draws a splitter's gap. By default a short grip in the middle, the whole gap filled while active.
            virtual void splitter_gap(const nkx::canvas& c, const splitter_gap_view& gap,
                                      const resolved_theme& theme) const;
            /// Draws a toolbar separator in `bounds` (screen coordinates). By default a vertical line.
            virtual void tool_separator(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& theme) const;
            /// Draws a list's header: its cells' titles, the sort arrow, the dividers.
            virtual void list_header(const nkx::canvas& c, const list_header_view& header,
                                     const resolved_theme& theme) const;
            /// Draws a list's row: its background, its icon and its cells' text; by default the focus ring on the
            /// focus row.
            virtual void list_row(const nkx::canvas& c, const list_row_view& row, const resolved_theme& theme) const;
            /// Draws a status bar: a line along its top, the sections' text and the lines between them.
            virtual void status_bar(const nkx::canvas& c, const status_bar_view& bar, const resolved_theme& theme) const;
            /// Draws a tree view's row: its indent, expander, icon and label, and the selection.
            virtual void tree_row(const nkx::canvas& c, const tree_row_view& row, const resolved_theme& theme) const;
            /// Draws a property grid's name cell.
            virtual void property_name(const nkx::canvas& c, const property_name_view& cell,
                                       const resolved_theme& theme) const;
            /// Draws a property grid's section header row.
            virtual void property_section(const nkx::canvas& c, const property_section_view& row,
                                          const resolved_theme& theme) const;
            /// Draws the keyboard focus's ring around `bounds` (screen coordinates). By default a 1-pixel rectangle
            /// in the theme's focus ring color.
            virtual void focus_ring(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& theme) const;
            /// Returns an icon view's look: its titles' font and padding.
            [[nodiscard]] virtual icon_view_metrics icon_metrics(const resolved_theme& theme, font_ref font) const;
            /**
             * @brief Returns an icon's title broken into lines.
             *
             * By default, with `wrap`, the title is broken at spaces into lines at most `width` pixels wide (a word
             * wider than that stays whole, on its own line); without, it is one line.
             *
             * @param title The title.
             * @param width The widest a line may be, in pixels.
             * @param wrap Whether to break the title into lines.
             * @param font The font the title is drawn in.
             */
            [[nodiscard]] virtual std::vector<std::string> icon_title_lines(std::string_view title, float width,
                                                                            bool wrap, font_ref font) const;
            /// Draws an icon view's item: its icon, its overlay, its title (a selected item's highlighted while the
            /// view is active), and the focus ring.
            virtual void icon_item(const nkx::canvas& c, const icon_item_view& item, const resolved_theme& theme) const;
    };

    /// Returns the default widget painter (widget_painter's own methods).
    [[nodiscard]] NKX_UI_EXPORT const widget_painter& default_widget_painter();
}

/**
 * @brief Two panes with a draggable gap between them; the share is kept under `name` (or pass a splitter_state&
 * after the name). Its body declares the two panes with nkx_ui_pane. The body always runs.
 *
 * @code
 * nkx_ui_splitter(ui, "main", {.direction = nkx::ui::split::horizontal, .height = 300}) {
 *     nkx_ui_pane(ui) { ... }
 *     nkx_ui_pane(ui) { ... }
 * }
 * @endcode
 */
#define nkx_ui_splitter(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::splitter, nkx_ui_splitter_, toolkit, __VA_ARGS__)

/**
 * @brief One pane of the enclosing nkx_ui_splitter: the first, then the second. The body runs while the pane is
 * shown.
 *
 * @code
 * nkx_ui_pane(ui) { ... }
 * @endcode
 */
#define nkx_ui_pane(toolkit) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::pane, nkx_ui_pane_, toolkit)

/**
 * @brief The window's status bar, at its bottom: the window's last widget. Its body adds the sections with
 * nkx::ui::status_section; they are drawn when the scope ends. The body always runs.
 *
 * @code
 * nkx_ui_status_bar(ui) {
 *     nkx::ui::status_section(ui, "Ready");
 *     nkx::ui::status_section(ui, "Ln 1", 80);
 * }
 * @endcode
 */
#define nkx_ui_status_bar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::status_bar, nkx_ui_status_bar_, toolkit __VA_OPT__(,) __VA_ARGS__)

/**
 * @brief A toolbar: its nkx::ui::tool_button and nkx::ui::tool_separator calls go left to right. The body always
 * runs.
 *
 * @code
 * nkx_ui_toolbar(ui) { if (nkx::ui::tool_button(ui, "Open")) open(); }
 * nkx_ui_toolbar(ui, {.height = 32}) { ... }
 * @endcode
 */
#define nkx_ui_toolbar(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::toolbar, nkx_ui_toolbar_, toolkit __VA_OPT__(,) __VA_ARGS__)

/**
 * @brief The framed page under a tab bar; the body runs while the page is shown.
 *
 * @code
 * const int tab = nkx::ui::tab_bar(ui, "settings", {"&General", "&Advanced"});
 * nkx_ui_tab_page(ui, "settings.page") { switch (tab) { ... } }
 * @endcode
 */
#define nkx_ui_tab_page(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tab_page, nkx_ui_tab_page_, toolkit, __VA_ARGS__)

/**
 * @brief A list view of `row_count` rows, its state kept under `name` (or pass a list_state& after the name). The
 * body runs while the list is shown and builds the visible rows.
 *
 * @code
 * nkx_ui_list(ui, "files", n, {.columns = {{"Name"}, {"Size", 80}}}) {
 *     for (int i : nkx::ui::visible_rows(ui)) nkx::ui::list_row(ui, i, {name[i], size[i]});
 * }
 * @endcode
 */
#define nkx_ui_list(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::list, nkx_ui_list_, toolkit, __VA_ARGS__)
