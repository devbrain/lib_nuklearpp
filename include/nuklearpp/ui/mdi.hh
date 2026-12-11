#pragma once

/**
 * @file mdi.hh
 * @brief Child windows in an MDI area: framed panels inside a window, stacked, activated and laid out by the
 * toolkit, as Windows' Multiple Document Interface (Program Manager's group windows) has them.
 *
 * An area (nkx_ui_mdi) is a scope in a window's body: by default the rest of the window. Its children
 * (nkx_ui_child) are built in it, back to front, in the order its state (mdi_state) keeps. A child is framed as a
 * top-level window is (window_options, window_state, the window painter) but inside the area: its bounds are
 * relative to the area, the area clips it, and the area hides the mouse from a child where a sibling above covers
 * it.
 *
 * The order doesn't change while the area is built. Whatever changes it (a press activating a child, a new child,
 * a close, the mdi_state commands) is recorded and applied when the area's scope ends, and shows from the next
 * frame. A child first built is put on top and made active then; a child the application stops building leaves
 * the order. Maximizing fills the area with the child, and its system box and caption buttons go into the window's
 * menu bar when the area knows it (mdi_options::menu_bar). The MDI keys work in the active window: Ctrl+F6 and
 * Shift+Ctrl+F6 cycle the children, Ctrl+F4 closes the active one, Alt+- opens its system menu.
 *
 * @code
 * nkx::ui::mdi_state groups; // the application's: its layout can be saved
 *
 * nkx_ui_window(ui, "Program Manager", pm, {.menu_bar = true, .sizable = true}) {
 *     nkx_ui_menubar(ui) { ... }
 *     nkx_ui_mdi(ui, "groups", groups, {.background = workspace}) {
 *         for (const nkx::id child : groups.order()) {
 *             nkx_ui_child(ui, child, {.title = title_of(child), .sizable = true}) { ...its content... }
 *         }
 *     }
 * }
 * @endcode
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/window.hh>

#include <nuklearpp_ui_export.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <array>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nkx::ui {
    /// An MDI area's options (nkx_ui_mdi), given each time it is built.
    struct mdi_options {
        /// The area's height (pixels), in the next row; 0: the rest of the window's height, as the containers take it.
        float height{0};
        /**
         * The area's rectangle (screen coordinates, inside the window being built), for a window that lays out its
         * own frame. Not together with a nonzero `height` (a debug check fails). Default: a row of `height` from
         * where the layout is.
         */
        nkx::optional<nkx::rect> bounds{};
        nkx::optional<nkx::color> background{}; ///< The workspace's color; default: none (the window's shows).
        /**
         * The window's menu bar (screen coordinates): a maximized child's system box and caption buttons go there.
         * Default: the window's own menu bar row (window_options::menu_bar); without one, a maximized child keeps
         * them in its own frame.
         */
        nkx::optional<nkx::rect> menu_bar{};
        /// The menu bar's group, which a maximized child's system menu joins. Default: the frame row's
        /// (window_options::menu_group).
        std::string_view menu_group{};
        /// Ctrl+Tab and Shift+Ctrl+Tab do Ctrl+F6's and Shift+Ctrl+F6's work. Off by default: a tab bar in the window
        /// takes Ctrl+Tab otherwise.
        bool ctrl_tab{false};
    };

    /// How mdi_state::tile() lays the shown children out (each in whole pixels, the active child first).
    enum class tile_mode : std::uint8_t {
        grid,       ///< A grid of ceil(sqrt(n)) columns (Windows 3.1's Tile).
        rows,       ///< One above the other, each a full-width row.
        columns,    ///< Side by side, each a full-height column.
    };

    namespace detail {
        struct mdi_link;
        /// An mdi_state's link to the toolkit that built it (the toolkit finds the state through it at the next
        /// frame's start). A copy has none until it is built; a move leaves the link behind, and the moved-to state
        /// links again when built.
        class NKX_UI_EXPORT mdi_link_holder {
            public:
                mdi_link_holder() = default;
                ~mdi_link_holder();
                mdi_link_holder(const mdi_link_holder&) noexcept {}
                mdi_link_holder& operator=(const mdi_link_holder& other) noexcept;
                mdi_link_holder(mdi_link_holder&& other) noexcept;
                mdi_link_holder& operator=(mdi_link_holder&& other) noexcept;

                std::shared_ptr<mdi_link> link;

            private:
                void drop() noexcept;
        };
    }

    /**
     * @brief An MDI area's state: its children's window states (bounds relative to the area), their order and the
     * active child.
     *
     * The application owns it, so it can save and restore its layout (or the toolkit keeps it by name:
     * mdi_state_of()). Children are identified by an nkx::id (a key or a name).
     *
     * **Commands** (open(), close(), activate(), next(), minimize(), sync(), ...) act at once when called outside
     * the area's scope (between frames, or elsewhere in the frame). Inside the scope they are recorded and applied in
     * order when the scope ends, so order() stays as it is while the children are built. The layout commands
     * (cascade(), tile(), arrange_icons()) need the area's size and are always applied when the area next ends. Each
     * command is settled before the next: the active child is a shown one, and when the active child changes while
     * the one before was maximized, maximization moves to the new one (as Windows' MDI does).
     *
     * A copied state is not linked to the toolkit until it is built in an area; a state must not be built in two
     * areas in one frame (a debug check fails).
     */
    class NKX_UI_EXPORT mdi_state {
        public:
            /**
             * @brief The children, back to front: build them in this order, directly from this span.
             *
             * It doesn't change while the area is built (what changes it is applied when the area ends), so iterating
             * it while building the children is safe.
             */
            [[nodiscard]] std::span<const id> order() const noexcept { return m_order; }
            /// Returns the active child (empty: none).
            [[nodiscard]] id active() const noexcept { return m_active; }
            /// Returns the maximized child (empty: none).
            [[nodiscard]] id maximized() const noexcept;
            /// The area on the screen, as last laid out. A child's window_state::bounds and window_state::icon_at are
            /// relative to its top left; system_box() is in screen coordinates.
            [[nodiscard]] nkx::rect bounds() const noexcept { return {m_origin.x, m_origin.y, m_size.w, m_size.h}; }
            /**
             * @brief A child's window state.
             * @param child A child the state knows: opened, built, or inserted.
             * @return Its state; the reference stays valid until the child is forgotten.
             * @pre The child is known; otherwise a debug check fails (a wrong id would make a ghost child), and in
             * release builds an entry is made for it.
             */
            [[nodiscard]] window_state& window(id child);
            /**
             * @brief A child's window state, if it has one.
             * @param child The child.
             * @return Its state, or null when the state doesn't know `child`.
             */
            [[nodiscard]] const window_state* find(id child) const noexcept;
            /**
             * @brief A child's title as last built.
             * @param child The child.
             * @return The title, or empty if the child has none or isn't known. Valid until the child is next built.
             */
            [[nodiscard]] std::string_view title(id child) const noexcept;
            /**
             * @brief Where a child's system box (an icon's: the icon) was last laid out, in screen coordinates:
             * where an application's own system menu for it (window_options::system_menu) is declared.
             * @param child The child.
             * @return The box, or an empty rectangle when it has none.
             */
            [[nodiscard]] nkx::rect system_box(id child) const noexcept;

            /**
             * @brief Opens a child: on top, active and shown.
             *
             * A closed child comes back where it was. A hidden child, or one minimized out of sight (on_minimize::hide
             * or `report`), is restored (maximized if it was: window_state::restore_maximized). An unknown child gets a
             * new state, at the next cascade position once the area has been laid out. A child first built without
             * open() is opened so too, but keeps its show state.
             *
             * @param child The child.
             */
            void open(id child);
            /**
             * @brief Adds a child of a saved layout, with its state as it is (minimized, maximized, hidden).
             *
             * It goes on top and becomes the active child if it is shown, without moving maximization from the child
             * active before and without an `activated` event; a shown maximized child already active stays active and
             * on top, the inserted one going under it. Call it between frames, in the layout's order, bottom first.
             * The area's next end settles what was inserted (the active child a shown one) without events.
             *
             * @param child The child.
             * @param state Its window state (bounds relative to the area).
             * @param minimize Its window_options::minimize, which says whether a minimized child is shown (an icon or a
             * caption is; one minimized to `hide` or `report` isn't).
             * @pre Not inside the area's scope: there a debug check fails, and in release builds it does nothing.
             */
            void insert(id child, const window_state& state, on_minimize minimize = window_options{}.minimize);
            /**
             * @brief Closes a child: it leaves the order and isn't built (nkx_ui_child builds nothing for it, and it
             * doesn't come back by being built) until open(). Its window state stays, so opened again it is where it
             * was.
             * @param child The child.
             */
            void close(id child);
            /// Removes a child: it leaves the order and its window state is dropped; built again, it is a new child.
            void forget(id child);
            /// Makes a child in the order the active one, on top. Ignored for a child not in the order.
            void activate(id child);
            /// Sends the active child to the back; the shown child under it becomes active (Ctrl+F6). Needs two shown
            /// children.
            void next();
            /// Brings the bottom shown child up, active (Shift+Ctrl+F6).
            void previous();
            /// Cascades the shown children that aren't minimized, back to front, from the area's top left: each a
            /// child caption's height further down and right, three quarters of the area's size, shown normal.
            void cascade();
            /**
             * @brief Tiles the shown children that aren't minimized, filling the area, each shown normal.
             * @param mode How they are laid out.
             */
            void tile(tile_mode mode = tile_mode::grid);
            /// Moves every child icon (on_minimize::icon) to its slot, from the area's bottom left.
            void arrange_icons();
            /**
             * @brief Minimizes a child as its window_options::minimize says.
             *
             * A child minimized to an icon or a caption stays shown, and stays active if it was; one minimized to
             * `hide` or `report` isn't shown, and the topmost shown child becomes active.
             *
             * @param child A child in the order.
             */
            void minimize(id child);
            /// Maximizes a child in the order; it becomes the active one, on top.
            void maximize(id child);
            /**
             * @brief Restores a child in the order (from an icon, a caption, maximized or hidden), active and on top.
             *
             * An icon or a hidden child that was maximized is maximized again (window_state::restore_maximized), as
             * restore(window_state&) does.
             *
             * @param child The child.
             */
            void restore(id child);
            /**
             * @brief Makes the children match the application's list (its documents).
             *
             * Children in `children` the state doesn't know are opened, in this order; children the state knows that
             * `children` lacks are forgotten. Between frames it applies at once. In the area's scope the list is
             * copied and applied when the scope ends, after the commands given before it and against the state they
             * leave (with two syncs in a frame, the second one's list is what stays).
             *
             * @param children The children the application keeps.
             */
            void sync(std::span<const id> children);

        private:
            friend class mdi_area;
            friend class child_window;
            friend menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
            friend void mdi_window_list(context& ui, mdi_state& state);
            friend void sync_mdi_activations(context& ui);
            friend class child_scope;
            friend void begin_keyboard_child(context& ui, const mdi_state& state, id child, bool size);

            enum class command : std::uint8_t {
                open, close, activate, forget, next, previous, cascade, tile_grid, tile_rows, tile_columns,
                arrange, minimize, maximize, restore,
                first_built, ///< A child built before it was opened: open() without showing it (a restored layout).
                sync,        ///< sync(): its list is in the pending command's own copy.
            };
            void request(command c, id child = {});
            /// sync()'s work, against the state as it is now: each change applied at once.
            void reconcile(std::span<const id> children);
            /// One command: applied, then the state settled (each command sees the state the one before left).
            void execute(command c, id child);
            /// False when the command didn't apply (a child not in the order, nothing to go to).
            bool apply(command c, id child);
            /// After the commands: the active child is a shown one, and maximization moves to it from the one before.
            void settle(id before, bool before_maximized);
            [[nodiscard]] bool in_order(id child) const noexcept;
            [[nodiscard]] bool shown(id child) const noexcept;
            /// Another child's icon is at `at`.
            [[nodiscard]] bool icon_taken(id child, nkx::point at) const;
            /// The first icon slot no other icon takes.
            [[nodiscard]] nkx::point free_slot(id child) const;
            [[nodiscard]] nkx::point slot(int n) const;

            struct entry {
                id key;
                window_state window;
                std::string title;
                nkx::rect system_box{};
                bool closed{false}; ///< close()d: not built (and not back) until open().
                /// Its window_options::minimize when last built: minimized to `hide` or `report`, it isn't shown.
                on_minimize minimize{on_minimize::collapse};
                /// Its `show` when the area last ended (none: not yet); show_changed is the difference.
                std::optional<show_state> shown_as{};
            };
            /// Where a child was laid out (relative to the area) and its key in the window tracker.
            struct placed {
                id key;
                nk_hash frame{0};
                struct nk_rect bounds{};
                std::array<struct nk_rect, 4> bar{}; ///< A maximized child's controls in the menu bar (relative too).
            };
            [[nodiscard]] const placed* last(id child) const noexcept;
            [[nodiscard]] entry* find_entry(id child) noexcept;
            /// `child`'s window state, made if it has none (open, a build, insert).
            window_state& make(id child);

            std::list<entry> m_children; ///< A list, so a child's window state stays where it is (forget() too).
            std::vector<id> m_order;
            id m_active{};
            id m_reported{};                  ///< The active child its window state last said so of.
            bool m_inserted{false};           ///< insert() since the area last ended: it settles without events.

            // The area as last laid out (for the layout commands)
            /// Where a child without a state goes: the next cascade position.
            [[nodiscard]] nkx::rect next_cascade() const;
            nkx::size m_size{0, 0};
            float m_step{0};                  ///< A child frame's top inset: cascade's step.
            icon_slot_metrics m_icons{};
            float m_bar_indent{0};            ///< A maximized child's controls before the menu bar's titles.
            std::uint64_t m_area_key{0};      ///< The area's identity (its children's keys come from it).
            nk_hash m_parent{0};              ///< The Nuklear window it was built in.
            id m_synced{};                    ///< The active child the keyboard was given.
            std::uint64_t m_activation{0};    ///< When the application last activated a child (all states' order).
            std::uint64_t m_synced_activation{0}; ///< The last one given to the keyboard.
            detail::mdi_link_holder m_link;
            struct nk_vec2 m_origin{};        ///< The area's top left on the screen.
            struct nk_rect m_clip{};          ///< The area's visible part.
            float m_bar_indent_now{0};

            // The area's frame
            bool m_building{false};
            /// A command recorded in the area's scope (a sync's list: its copy).
            struct pending_command {
                command c;
                id child{};
                std::vector<id> children{};
            };
            std::vector<pending_command> m_pending;
            std::vector<id> m_built;           ///< The children built this frame.
            std::vector<placed> m_last, m_now; ///< Last frame's children laid out, and this frame's.
            bool m_captured{false};            ///< A left press in the area is held: the mouse is its child's.
            id m_capture{};                    ///< The child it began in (empty: the area's background).
            bool m_capture_held{false};        ///< The left button was down last frame.
            id m_pressed{};                    ///< The child a press this frame is in (it becomes active).
    };

    /**
     * @brief A scope for declarations made for a child outside its body, such as an application's own system menu
     * for it (window_options::system_menu), which must be the child's to be reached on it and opened by Alt+-.
     *
     * Use it in the area's window, after the area (the child must have been laid out at least once; a debug check
     * fails otherwise). Identities made in it are the child body's: `tab_state_of(ui, "tabs")`,
     * `set_focus(ui, "search")` and kept states name what they name in the body, and a widget focused in it
     * activates the child.
     *
     * @code
     * {
     *     const nkx::ui::child_scope scope(ui, groups, child);
     *     nkx_ui_menu_at(ui, "Group", groups.system_box(child)) { ...the items... }
     * }
     * @endcode
     */
    class NKX_UI_EXPORT [[nodiscard]] child_scope {
        public:
            /**
             * @brief Enters the child's scope.
             * @param ui The toolkit context.
             * @param state The area's state; it must outlive the scope.
             * @param child The child.
             */
            child_scope(context& ui, mdi_state& state, id child);
            /// Leaves the child's scope.
            ~child_scope();
            child_scope(const child_scope&) = delete;
            child_scope& operator=(const child_scope&) = delete;

        private:
            context& m_ui;
            nk_hash m_outer{0};
            mdi_state* m_outer_state{nullptr};
            std::uint64_t m_outer_scoped_child{0};
            bool m_scoped{false};
    };

    /**
     * @brief Starts moving a child by the keyboard, as its system menu's Move does, for an application with its own
     * system menu (as begin_keyboard_move(context&, std::string_view) for a window).
     *
     * Does nothing where the menu grays Move: not movable, maximized, or not laid out yet.
     *
     * @param ui The toolkit context.
     * @param state The child's area state.
     * @param child The child.
     */
    NKX_UI_EXPORT void begin_keyboard_move(context& ui, const mdi_state& state, id child);
    /**
     * @brief As begin_keyboard_move(context&, const mdi_state&, id), for Size: the first arrow key picks the border.
     *
     * Does nothing unless the child is sizable and shown normal.
     *
     * @param ui The toolkit context.
     * @param state The child's area state.
     * @param child The child.
     */
    NKX_UI_EXPORT void begin_keyboard_size(context& ui, const mdi_state& state, id child);

    /**
     * @brief A seed for a raw Nuklear tree (or a core nkx_tree) in an MDI child, so each child keeps its own state.
     *
     * Nuklear keeps trees' and groups' state in the Nuklear window, which the area's children share, keyed by their
     * source line (a tree) or their name (a group): the same helper drawn in two children would open in both.
     * raw_seed() and raw_name() make them the child's being built (in a child_scope too); outside a child they give
     * the seed or the name as is. Trees built in a loop on one line take a seed each, `raw_seed(ui, i)`.
     *
     * @code
     * nkx_tree(ctx, {.id = nkx::ui::raw_seed(ui)}, nkx::tree_kind::tab, "Items") { ... }
     * nk_tree_push_id(ctx, NK_TREE_TAB, "Items", NK_MINIMIZED, nkx::ui::raw_seed(ui));
     * @endcode
     *
     * @param ui The toolkit context.
     * @param seed The caller's seed (a loop index), 0 by default.
     * @return A non-negative seed, mixed with the child's identity inside a child; `seed` itself outside one.
     */
    [[nodiscard]] NKX_UI_EXPORT int raw_seed(const context& ui, int seed = 0);
    /**
     * @brief A name for a raw Nuklear group (or a named core nkx_group) in an MDI child, so each child keeps its own
     * state (see raw_seed()).
     *
     * @code
     * nkx_group(ctx, nkx::ui::raw_name(ui, "list"), "List") { ... }
     * nk_group_begin_titled(ctx, nkx::ui::raw_name(ui, "list").c_str(), "List", flags);
     * @endcode
     *
     * @param ui The toolkit context.
     * @param name The group's name.
     * @return The name, made the child's inside a child; `name` itself outside one.
     */
    [[nodiscard]] NKX_UI_EXPORT std::string raw_name(const context& ui, std::string_view name);

    /**
     * @brief The application's menu bar options with the indent a maximized child's system box takes in the bar.
     * @param state The area's state.
     * @param options The menu bar's options.
     * @return `options`, its indent increased while a child is maximized.
     */
    [[nodiscard]] NKX_UI_EXPORT menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
    /**
     * @brief The parent window's title with the maximized child's, as MDI frames show it.
     * @param state The area's state.
     * @param title The window's own title.
     * @return "Title - [Child]" ("Program Manager - [Accessories]") while a child is maximized, else `title`.
     */
    [[nodiscard]] NKX_UI_EXPORT std::string mdi_title(const mdi_state& state, std::string_view title);

    /**
     * @brief Adds the area's children to a menu being built (a Window menu), as MDI lists them.
     *
     * Adds a separator and the children in the order they were made, numbered ("&1 Main"), at most nine, the active
     * one checked. Choosing one activates it (a minimized or hidden one is restored). Adds nothing when the area has
     * no children. The titles are the children's as last built (one not built yet has none); their `&` characters
     * are shown as written, not taken as mnemonics.
     *
     * @param ui The toolkit context.
     * @param state The area's state.
     */
    NKX_UI_EXPORT void mdi_window_list(context& ui, mdi_state& state);

    /**
     * @brief The state of an area that keeps its own (nkx_ui_mdi without a state).
     * @param ui The toolkit context.
     * @param name The area's name, in the window being built.
     * @return The state, kept as long as the window (named within the identity scopes open).
     */
    [[nodiscard]] NKX_UI_EXPORT mdi_state& mdi_state_of(context& ui, id name);

    /**
     * @brief nkx_ui_mdi's scope: the area is begun when made and ended when destroyed (where what changed its order
     * is applied); it tests true while the children are to be built.
     *
     * Use it in a window's body (a framed window's or a core one's), not in another area or a child (debug checks
     * fail otherwise).
     */
    class NKX_UI_EXPORT [[nodiscard]] mdi_area {
        public:
            /**
             * @brief An area with the caller's state.
             * @param ui The toolkit context.
             * @param name The area's name (a key or a name), within the window being built.
             * @param state The area's state; it must outlive the scope.
             * @param options The area's options.
             */
            mdi_area(context& ui, id name, mdi_state& state, const mdi_options& options = {});
            /**
             * @brief An area whose state the toolkit keeps under its name, in the window being built (mdi_state_of()).
             * @param ui The toolkit context.
             * @param name The area's name.
             * @param options The area's options.
             */
            mdi_area(context& ui, id name, const mdi_options& options = {});
            /// Ends the area and applies what changed its order.
            ~mdi_area();
            mdi_area(const mdi_area&) = delete;
            mdi_area& operator=(const mdi_area&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the children are to be built.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            friend class child_window;
            friend void activate_building_child(context& ui, nk_hash child);
            void begin(id name, mdi_state& state, const mdi_options& options);
            /// A child's key in the window tracker and the keyboard.
            [[nodiscard]] nk_hash key_of(id child) const noexcept;

            context& m_ui;
            mdi_state* m_state{nullptr};
            bool m_begun{false};
            bool m_shown{false};
            std::uint64_t m_key{0};       ///< The area's identity: the window's and its name's.
            struct nk_rect m_bounds{};    ///< On the screen.
            struct nk_vec2 m_row{};       ///< The free-placing row's origin (the children are pushed relative to it).
            struct nk_rect m_clip{};      ///< The area within the window's visible part.
            struct nk_rect m_outer_clip{}; ///< The panel's clip before the area.
            float m_outer_max_x{0};        ///< The panel's content width before the area (children don't widen it).
            mdi_area* m_outer{nullptr};
            id m_child{};                  ///< The child being built.
            mdi_options m_options{};
            id m_before{};                 ///< The active child when it began.
            bool m_before_maximized{false};
            std::ptrdiff_t m_last_index{-1}; ///< The order's position of the child built last (they follow it).
    };

    /**
     * @brief nkx_ui_child's scope: the child is begun when made and ended when destroyed; it tests true while its
     * client area is to be built (shown, not collapsed, not an icon).
     *
     * Use it in an nkx_ui_mdi area, not in another child, once per child per frame, in the order of
     * mdi_state::order() (children not yet in the order may come anywhere); debug checks fail otherwise. A closed
     * child (mdi_state::close()) builds nothing. window_options::maximize_area, `on_top` and `menu_bar` have no
     * meaning in an area (a debug check fails), and `initial_focus` is ignored.
     */
    class NKX_UI_EXPORT [[nodiscard]] child_window {
        public:
            /**
             * @brief A child identified by a key or a name.
             * @param ui The toolkit context.
             * @param child The child's identity in its area; not empty.
             * @param options Its options; a frame_kind::window kind becomes frame_kind::child.
             */
            child_window(context& ui, id child, const window_options& options = {});
            /**
             * @brief A child named by a string: its identity is the name's, and it is titled by the name unless
             * `options.title` says otherwise, as a top-level window is.
             * @tparam S A string type (convertible to std::string_view).
             * @param ui The toolkit context.
             * @param name The child's name.
             * @param options Its options.
             */
            template<typename S>
                requires std::convertible_to<const S&, std::string_view> && (!std::same_as<S, id>) &&
                         (!std::same_as<S, std::nullptr_t>)
            child_window(context& ui, const S& name, const window_options& options = {})
                : child_window(ui, id(std::string_view(name)), titled(options, std::string_view(name))) {
            }
            /// Ends the child.
            ~child_window();
            child_window(const child_window&) = delete;
            child_window& operator=(const child_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the child's client area is to be built.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            [[nodiscard]] static window_options titled(window_options options, std::string_view name) {
                if (options.title.empty()) {
                    options.title = name;
                }
                return options;
            }

            /// The mouse as it was before the area hid it from this child (where a sibling above covers it).
            struct saved_mouse {
                struct nk_vec2 pos{}, prev{}, delta{}, scroll{};
                struct nk_vec2 clicked[NK_BUTTON_MAX]{};
            };

            context& m_ui;
            bool m_entered{false};    ///< The child is the logical window (restored when it ends).
            bool m_grouped{false};    ///< Its client group was begun (nk_group_end is due).
            bool m_shown{false};
            bool m_hidden{false};     ///< The mouse is hidden from it.
            bool m_padded{false};     ///< The group padding was set for it.
            bool m_numbered{false};   ///< Its Nuklear fields are numbered from its own base.
            bool m_scoped{false};     ///< Its identity scope is pushed: two children's kept states are two.
            nk_hash m_outer_child{0};
            unsigned m_outer_edit_seq{0};     ///< The window's Nuklear field and property numbers before it.
            unsigned m_outer_property_seq{0};
            struct nk_vec2 m_outer_padding{};
            saved_mouse m_saved{};
    };
}

/**
 * @brief An MDI area: the rest of the window (or `options.height`, or `options.bounds`), in which child windows are
 * built, back to front.
 *
 * Use it in a window's body. The arguments after the context are those of nkx::ui::mdi_area's constructors:
 * `(name, state, options)` with the caller's nkx::ui::mdi_state, or `(name, options)` with the state kept by name.
 *
 * @code
 * nkx_ui_mdi(ui, "groups", m_mdi) {
 *     for (const nkx::id child : m_mdi.order()) {
 *         nkx_ui_child(ui, child, {.title = name_of(child), .sizable = true}) { ...its content... }
 *     }
 * }
 * nkx_ui_mdi(ui, "documents", {.ctrl_tab = true}) { ... }
 * @endcode
 */
#define nkx_ui_mdi(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::mdi_area, nkx_ui_mdi_, toolkit, __VA_ARGS__)

/**
 * @brief A child window in the area being built; its body builds the child's client area.
 *
 * The child is framed by the window painter (frame_kind::child when its options say `window`); its state is the
 * area's (`state.window(child)`, bounds relative to the area). The arguments after the context are the child's
 * identity (an nkx::id, or a string that also titles it) and its nkx::ui::window_options.
 *
 * @code
 * nkx_ui_child(ui, doc.key, {.title = doc.title, .sizable = true}) { ... }
 * nkx_ui_child(ui, "Clipboard", {.minimize = nkx::ui::on_minimize::icon}) { ... }
 * @endcode
 */
#define nkx_ui_child(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::child_window, nkx_ui_child_, toolkit, __VA_ARGS__)
