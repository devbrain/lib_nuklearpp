#pragma once

/**
 * @file mdi.hh
 * @brief Child windows in an MDI area: framed panels inside a window, stacked and activated by the toolkit
 * (docs/design/toolkit.md §27)
 *
 * An area is a scope in a window's body; its children are built in it, back to front, from the order its state
 * keeps. A child is framed as a window is (window_options, window_state, the window painter), inside the area: its
 * bounds are relative to the area, and the area clips it.
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/window.hh>

#include <nuklearpp_ui_export.h>

#include <concepts>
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
    struct mdi_options {
        float height{0};                              ///< 0: the rest of the window's height (as the containers')
        /// The area's rectangle (screen coordinates, in the window being built): for a window that lays out its own
        /// frame (Program Manager's, under its menu bar); not with `height`. Default: from the next row
        nkx::optional<nkx::rect> bounds{};
        nkx::optional<struct nk_color> background{};  ///< the workspace's color (default: none, the window's shows)
        /// The window's menu bar (screen coordinates): a maximized child's system box and caption buttons go there
        /// (§27.6). Default: the window's frame row (window_options::menu_bar, §30.1); without one, a maximized child
        /// keeps them in its own frame
        nkx::optional<nkx::rect> menu_bar{};
        /// The menu bar's group: a maximized child's system menu joins it. Default: the frame row's
        /// (window_options::menu_group)
        std::string_view menu_group{};
        bool ctrl_tab{false};                         ///< Ctrl+Tab does Ctrl+F6's work (a tab bar takes it otherwise)
    };

    /// How tile() lays the children out
    enum class tile_mode : std::uint8_t {
        grid,       ///< ceil(sqrt(n)) columns (Windows 3.1's Tile)
        rows,       ///< one above the other (each a row)
        columns,    ///< side by side (each a column)
    };

    namespace detail {
        struct mdi_link;
        /// An mdi_state's link to the toolkit that built it (it finds the state at the next frame's start): a copy
        /// has none until it is built; a move leaves the link behind, the moved-to state links again when built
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
     * active one. The caller's, so an application can save its layout (or kept by name: mdi_state_of).
     *
     * The commands act at once outside the area's scope; inside it they are recorded and applied when it ends, so the
     * order stays as it was while the children are built (§27.2). Those that lay children out (cascade, tile,
     * arrange_icons) need the area's size: they are applied when the area next ends.
     */
    class NKX_UI_EXPORT mdi_state {
        public:
            /// The children, back to front: build them in this order, from it directly (it stays as it is while the
            /// area is built: what changes it applies when the area ends, §31.2)
            [[nodiscard]] std::span<const id> order() const noexcept { return m_order; }
            /// The active child (empty: none)
            [[nodiscard]] id active() const noexcept { return m_active; }
            /// The maximized child (empty: none)
            [[nodiscard]] id maximized() const noexcept;
            /// The area on the screen, as last laid out (a child's `bounds` and `icon_at` are relative to its top left;
            /// system_box() is on the screen)
            [[nodiscard]] nkx::rect bounds() const noexcept { return {m_origin.x, m_origin.y, m_size.w, m_size.h}; }
            /// `child`'s window state (the reference stays valid): a child known (opened, built, inserted), else a
            /// debug check fails (a wrong id made a ghost child: §30.5)
            [[nodiscard]] window_state& window(id child);
            /// `child`'s window state, or null if it has none
            [[nodiscard]] const window_state* find(id child) const noexcept;
            /// `child`'s title as last built (empty if it has none)
            [[nodiscard]] std::string_view title(id child) const noexcept;
            /// Where `child`'s system box (an icon's: the icon) was laid out last (screen coordinates; empty without
            /// one): where an application's own system menu goes (window_options::system_menu)
            [[nodiscard]] nkx::rect system_box(id child) const noexcept;

            /// Puts `child` on top, active, shown (a hidden one, or one minimized to `hide` or `report`, too: restored,
            /// maximized if it was, §30.4); a child first built is opened so too
            void open(id child);
            /**
             * A child of a saved layout: on top with `state` as it is (minimized, maximized, hidden), the active one if
             * shown, with no maximization moved from the child active before and no `activated` event. `minimize`: its
             * window_options::minimize, which says whether a minimized child is shown (§31.7). Between frames, in the
             * layout's order, bottom first (§30.5); in the area's scope it does nothing. The area's next end settles
             * what was inserted (the active child a shown one) without events
             */
            void insert(id child, const window_state& state, on_minimize minimize = window_options{}.minimize);
            /// `child` leaves the order and isn't built (nkx_ui_child builds nothing for it, it doesn't come back) until
            /// open(); its window state stays: opened again, it is where it was
            void close(id child);
            /// `child` leaves the order and its window state is dropped (built again, it is a new child)
            void forget(id child);
            /// Makes `child` the active one, on top
            void activate(id child);
            /// The active child goes to the back, the one under it becomes active (Ctrl+F6)
            void next();
            /// The bottom child comes up, active (Shift+Ctrl+F6)
            void previous();
            /// The shown children from the area's top left, each a caption's height further, 3/4 of its size
            void cascade();
            /// The shown children side by side, filling the area
            void tile(tile_mode mode = tile_mode::grid);
            /// Every icon to its slot, from the bottom left
            void arrange_icons();
            /// Minimizes `child` as its window_options::minimize says: an icon or a caption stays shown, and the active
            /// one; minimized to `hide` or `report`, it isn't shown (the topmost shown child becomes active)
            void minimize(id child);
            /// Maximizes `child`, which becomes the active one
            void maximize(id child);
            /// Gives `child` its restored bounds back (from an icon, maximized or hidden), active; an icon or a hidden
            /// child that was maximized is maximized again (window_state::restore_maximized, §30.4)
            void restore(id child);

        private:
            friend class mdi_area;
            friend class child_window;
            friend menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
            friend void sync_mdi_activations(context& ui);
            friend class child_scope;
            friend void begin_keyboard_child(context& ui, const mdi_state& state, id child, bool size);

            enum class command : std::uint8_t {
                open, close, activate, forget, next, previous, cascade, tile_grid, tile_rows, tile_columns,
                arrange, minimize, maximize, restore,
                first_built, ///< a child built before it was opened: open() without showing it (a layout restored)
            };
            void request(command c, id child = {});
            /// One command: applied, then the state settled (each command sees the rules the one before left)
            void execute(command c, id child);
            /// False when the command didn't apply (a child not in the order, nothing to go to)
            bool apply(command c, id child);
            /// After the commands: the active child is a shown one, maximization moves to it from the one before
            void settle(id before, bool before_maximized);
            [[nodiscard]] bool in_order(id child) const noexcept;
            [[nodiscard]] bool shown(id child) const noexcept;
            /// Another child's icon is at `at`
            [[nodiscard]] bool icon_taken(id child, nkx::point at) const;
            /// The first icon slot no other icon takes
            [[nodiscard]] nkx::point free_slot(id child) const;
            [[nodiscard]] nkx::point slot(int n) const;

            struct entry {
                id key;
                window_state window;
                std::string title;
                nkx::rect system_box{};
                bool closed{false}; ///< close()d: not built (and not back) until open()
                /// Its window_options::minimize when last built: minimized to `hide` or `report`, it isn't shown
                on_minimize minimize{on_minimize::collapse};
                /// Its `show` when the area last ended (none: not yet): show_changed is the difference (§29.5)
                std::optional<show_state> shown_as{};
            };
            /// Where a child was laid out (relative to the area) and its key in the window tracker
            struct placed {
                id key;
                nk_hash frame{0};
                struct nk_rect bounds{};
                std::array<struct nk_rect, 4> bar{}; ///< a maximized child's controls in the menu bar (relative too)
            };
            [[nodiscard]] const placed* last(id child) const noexcept;
            [[nodiscard]] entry* find_entry(id child) noexcept;
            /// `child`'s window state, made if it has none (open, a build, insert)
            window_state& make(id child);

            std::list<entry> m_children; ///< (a list: a child's window state stays where it is, `forget` too)
            std::vector<id> m_order;
            id m_active{};
            id m_reported{};                  ///< the active child its window state last said so of
            bool m_inserted{false};           ///< insert() since the area last ended: it settles without events

            // The area as last laid out (the layout commands)
            /// Where a child without a state goes: the next cascade position (§30.4)
            [[nodiscard]] nkx::rect next_cascade() const;
            nkx::size m_size{0, 0};
            float m_step{0};                  ///< a child frame's top inset: cascade's step
            icon_slot_metrics m_icons{};
            float m_bar_indent{0};            ///< a maximized child's controls before the menu bar's titles
            std::uint64_t m_area_key{0};      ///< the area's identity (its children's keys come from it)
            nk_hash m_parent{0};              ///< the Nuklear window it was built in
            id m_synced{};                    ///< the active child the keyboard was given
            std::uint64_t m_activation{0};    ///< when the application last activated a child (all states' order)
            std::uint64_t m_synced_activation{0}; ///< the last one given to the keyboard
            detail::mdi_link_holder m_link;
            struct nk_vec2 m_origin{};        ///< the area's top left on the screen
            struct nk_rect m_clip{};          ///< the area's visible part
            float m_bar_indent_now{0};

            // The area's frame
            bool m_building{false};
            std::vector<std::pair<command, id>> m_pending;
            std::vector<id> m_built;           ///< the children built this frame
            std::vector<placed> m_last, m_now; ///< last frame's children laid out, and this frame's
            bool m_captured{false};            ///< a left press in the area is held (§27.3)
            id m_capture{};                    ///< the child it began in (empty: the area's background)
            bool m_capture_held{false};        ///< the left button was down last frame
            id m_pressed{};                    ///< the child a press this frame is in (it becomes active)
    };

    /**
     * The scope of declarations made for child `child` outside its body: an application's own system menu for it
     * (window_options::system_menu), which must be the child's to be reached on it and opened by Alt+- (§27.5).
     * In the area's window, after the area (the child laid out at least once). Identities in it are the body's:
     * `tab_state_of(ui, "tabs")`, `set_focus(ui, "search")` and kept states name what they name there (§28.19).
     */
    class NKX_UI_EXPORT [[nodiscard]] child_scope {
        public:
            child_scope(context& ui, mdi_state& state, id child);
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

    /// Starts moving child `child` by the keyboard, as its system menu's Move does: for an application with its own
    /// system menu (as begin_keyboard_move(ui, name) for a window)
    NKX_UI_EXPORT void begin_keyboard_move(context& ui, const mdi_state& state, id child);
    /// The same for its Size
    NKX_UI_EXPORT void begin_keyboard_size(context& ui, const mdi_state& state, id child);

    /**
     * Nuklear's trees and groups in a child window, raw or the core wrapper's (nkx_tree, a named nkx_group): Nuklear
     * keeps their state in the Nuklear window, which the area's children share, by their source line (a tree) or
     * their name (a group), so one helper drawn in two children opens in both. These make them the child's being
     * built (in a child_scope too; outside a child, they give the seed or the name as is). Trees built in a loop on
     * one line take a seed each, `raw_seed(ui, i)`:
     * `nkx_tree(ctx, {.id = nkx::ui::raw_seed(ui)}, nkx::tree_kind::tab, "Items")`,
     * `nkx_group(ctx, nkx::ui::raw_name(ui, "list"), "List")`,
     * `nk_tree_push_id(ctx, NK_TREE_TAB, "Items", NK_MINIMIZED, nkx::ui::raw_seed(ui))`,
     * `nk_group_begin_titled(ctx, nkx::ui::raw_name(ui, "list").c_str(), "List", flags)`.
     */
    [[nodiscard]] NKX_UI_EXPORT int raw_seed(const context& ui, int seed = 0);
    [[nodiscard]] NKX_UI_EXPORT std::string raw_name(const context& ui, std::string_view name);

    /// `options` (the application's menu bar's) with the indent a maximized child's system box takes in it (§27.6)
    [[nodiscard]] NKX_UI_EXPORT menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
    /// `title` with the maximized child's ("Program Manager - [Accessories]"), or `title` alone
    [[nodiscard]] NKX_UI_EXPORT std::string mdi_title(const mdi_state& state, std::string_view title);

    /// The state of an area that keeps its own (nkx_ui_mdi without a state), in the window being built
    [[nodiscard]] NKX_UI_EXPORT mdi_state& mdi_state_of(context& ui, id name);

    /// nkx_ui_mdi's scope: open while the children are built
    class NKX_UI_EXPORT [[nodiscard]] mdi_area {
        public:
            mdi_area(context& ui, id name, mdi_state& state, const mdi_options& options = {});
            /// The state kept by the toolkit (under the name, in the window being built)
            mdi_area(context& ui, id name, const mdi_options& options = {});
            ~mdi_area();
            mdi_area(const mdi_area&) = delete;
            mdi_area& operator=(const mdi_area&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            friend class child_window;
            friend void activate_building_child(context& ui, nk_hash child);
            void begin(id name, mdi_state& state, const mdi_options& options);
            /// A child's key in the window tracker and the keyboard
            [[nodiscard]] nk_hash key_of(id child) const noexcept;

            context& m_ui;
            mdi_state* m_state{nullptr};
            bool m_begun{false};
            bool m_shown{false};
            std::uint64_t m_key{0};       ///< the area's identity: the window's and its name's
            struct nk_rect m_bounds{};    ///< on the screen
            struct nk_vec2 m_row{};       ///< the free-placing row's origin (the children are pushed relative to it)
            struct nk_rect m_clip{};      ///< the area within the window's visible part
            struct nk_rect m_outer_clip{}; ///< the panel's clip before the area
            float m_outer_max_x{0};        ///< the panel's content width before the area (children don't widen it)
            mdi_area* m_outer{nullptr};
            id m_child{};                  ///< the child being built
            mdi_options m_options{};
            id m_before{};                 ///< the active child when it began
            bool m_before_maximized{false};
            std::ptrdiff_t m_last_index{-1}; ///< the order's position of the child built last (they follow it)
    };

    /// nkx_ui_child's scope: open while the child's client area is built
    class NKX_UI_EXPORT [[nodiscard]] child_window {
        public:
            child_window(context& ui, id child, const window_options& options = {});
            /// A child named by a string: its identity is the name's, and it is titled by it unless `options.title`
            /// says otherwise, as a window is by its name (§28.21)
            template<typename S>
                requires std::convertible_to<const S&, std::string_view> && (!std::same_as<S, id>)
            child_window(context& ui, const S& name, const window_options& options = {})
                : child_window(ui, id(std::string_view(name)), titled(options, std::string_view(name))) {
            }
            ~child_window();
            child_window(const child_window&) = delete;
            child_window& operator=(const child_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            [[nodiscard]] static window_options titled(window_options options, std::string_view name) {
                if (options.title.empty()) {
                    options.title = name;
                }
                return options;
            }

            /// The mouse as it was before the area hid it from this child (§27.3)
            struct saved_mouse {
                struct nk_vec2 pos{}, prev{}, delta{}, scroll{};
                struct nk_vec2 clicked[NK_BUTTON_MAX]{};
            };

            context& m_ui;
            bool m_entered{false};    ///< the child is the logical window (restored when it ends)
            bool m_grouped{false};    ///< its client group was begun (nk_group_end is due)
            bool m_shown{false};
            bool m_hidden{false};     ///< the mouse is hidden from it
            bool m_padded{false};     ///< the group padding was set for it
            bool m_numbered{false};   ///< its Nuklear fields are numbered from its own base
            bool m_scoped{false};     ///< its identity scope is pushed: two children's kept states are two
            nk_hash m_outer_child{0};
            unsigned m_outer_edit_seq{0};     ///< the window's Nuklear field and property numbers before it
            unsigned m_outer_property_seq{0};
            struct nk_vec2 m_outer_padding{};
            saved_mouse m_saved{};
    };
}

/**
 * @brief An MDI area: the rest of the window (or `options.height`), in which child windows are built, back to front.
 *
 * Forms: `nkx_ui_mdi(ui, "groups", state, options) { ... }` (the caller's mdi_state) and `nkx_ui_mdi(ui, "groups")
 * { ... }` (kept by name)
 *
 * @code
 * nkx_ui_mdi(ui, "groups", m_mdi) {
 *     for (const nkx::id child : m_mdi.order()) {
 *         nkx_ui_child(ui, child, {.title = name_of(child), .sizable = true}) { ...its content... }
 *     }
 * }
 * @endcode
 */
#define nkx_ui_mdi(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::mdi_area, nkx_ui_mdi_, toolkit, __VA_ARGS__)

/**
 * @brief A child window in the area being built: framed by the window painter (frame_kind::child for `window`), its
 * state the area's (`state.window(child)`, bounds relative to the area). Its body builds the client area.
 */
#define nkx_ui_child(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::child_window, nkx_ui_child_, toolkit, __VA_ARGS__)
