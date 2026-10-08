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
        nkx::optional<float> height{};                ///< default: the rest of the window's height
        /// The area's rectangle (screen coordinates, in the window being built): for a window that lays out its own
        /// frame (Program Manager's, under its menu bar). Default: the rest of the window, from the next row
        nkx::optional<nkx::rect> bounds{};
        nkx::optional<struct nk_color> background{};  ///< the workspace's color (default: none, the window's shows)
        /// The window's menu bar (screen coordinates): a maximized child's system box and caption buttons go there
        /// (§27.6). Without one, a maximized child keeps them in its own frame
        nkx::optional<nkx::rect> menu_bar{};
        std::string_view bar_group{};                 ///< the menu bar's group: a maximized child's system menu joins it
        bool ctrl_tab{false};                         ///< Ctrl+Tab does Ctrl+F6's work (a tab bar takes it otherwise)
    };

    /// How tile() lays the children out
    enum class tile_mode : std::uint8_t {
        grid,       ///< ceil(sqrt(n)) columns (Windows 3.1's Tile)
        horizontal, ///< one above the other
        vertical,   ///< side by side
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
            /// The children, back to front: build them in this order
            [[nodiscard]] std::span<const id> order() const noexcept { return m_order; }
            /// The active child (empty: none)
            [[nodiscard]] id active() const noexcept { return m_active; }
            /// The maximized child (empty: none)
            [[nodiscard]] id maximized() const noexcept;
            /// `child`'s window state (made on first use; the reference stays valid)
            [[nodiscard]] window_state& window(id child);
            /// `child`'s window state, or null if it has none
            [[nodiscard]] const window_state* find(id child) const noexcept;
            /// `child`'s title as last built (empty if it has none)
            [[nodiscard]] std::string_view title(id child) const noexcept;
            /// Where `child`'s system box (an icon's: the icon) was laid out last (screen coordinates; empty without
            /// one): for an application with its own system menu (window_options::own_system_menu)
            [[nodiscard]] nkx::rect system_box(id child) const noexcept;

            /// Puts `child` on top, active (a child first built is opened so too)
            void open(id child);
            /// `child` leaves the order (its window state stays: opened again, it is where it was)
            void close(id child);
            /// `child` leaves the order and its window state is dropped (a document's child that won't come back)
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
            /// Minimizes `child` (an icon with on_minimize::icon); it stays the active one
            void minimize(id child);
            /// Maximizes `child`, which becomes the active one
            void maximize(id child);
            /// Gives `child` its restored bounds back (from an icon or maximized), active
            void restore(id child);

        private:
            friend class mdi_area;
            friend class child_window;
            friend menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
            friend void sync_mdi_activations(context& ui);
            friend class child_scope;
            friend void begin_keyboard_move(context& ui, const mdi_state& state, id child, bool size);

            enum class command : std::uint8_t {
                open, close, activate, forget, next, previous, cascade, tile_grid, tile_horizontal, tile_vertical,
                arrange, minimize, maximize, restore,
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
            /// The first icon slot no other icon takes
            [[nodiscard]] nkx::point free_slot(id child) const;
            [[nodiscard]] nkx::point slot(int n) const;

            struct entry {
                id key;
                window_state window;
                std::string title;
                nkx::rect system_box{};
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

            std::list<entry> m_children; ///< (a list: a child's window state stays where it is, `forget` too)
            std::vector<id> m_order;
            id m_active{};
            id m_reported{};                  ///< the active child its window state last said so of

            // The area as last laid out (the layout commands)
            nkx::size m_size{0, 0};
            float m_step{0};                  ///< a child frame's top inset: cascade's step
            icon_metrics m_icons{};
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
     * (window_options::own_system_menu), which must be the child's to be reached on it and opened by Alt+- (§27.5).
     * In the area's window, after the area (the child laid out at least once).
     */
    class NKX_UI_EXPORT [[nodiscard]] child_scope {
        public:
            child_scope(context& ui, const mdi_state& state, id child);
            ~child_scope();
            child_scope(const child_scope&) = delete;
            child_scope& operator=(const child_scope&) = delete;

        private:
            context& m_ui;
            nk_hash m_outer{0};
    };

    /// Starts moving (or sizing) child `child` by the keyboard, as its system menu's Move (Size) does: for an
    /// application with its own system menu (as begin_keyboard_move(ui, name) for a window)
    NKX_UI_EXPORT void begin_keyboard_move(context& ui, const mdi_state& state, id child, bool size = false);

    /// `options` (the application's menu bar's) with the indent a maximized child's system box takes in it (§27.6)
    [[nodiscard]] NKX_UI_EXPORT menubar_options mdi_menubar(const mdi_state& state, menubar_options options);
    /// `title` with the maximized child's ("Program Manager - [Accessories]"), or `title` alone
    [[nodiscard]] NKX_UI_EXPORT std::string mdi_title(const mdi_state& state, std::string_view title);

    /// The state of an area that keeps its own (nkx_ui_mdi without a state), in the window being built
    [[nodiscard]] NKX_UI_EXPORT mdi_state& mdi_state_of(context& ui, std::string_view name);

    /// nkx_ui_mdi's scope: open while the children are built
    class NKX_UI_EXPORT [[nodiscard]] mdi_area {
        public:
            mdi_area(context& ui, std::string_view name, mdi_state& state, const mdi_options& options = {});
            /// The state kept by the toolkit (under the name, in the window being built)
            mdi_area(context& ui, std::string_view name, const mdi_options& options = {});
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
            void begin(std::string_view name, mdi_state& state, const mdi_options& options);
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
            ~child_window();
            child_window(const child_window&) = delete;
            child_window& operator=(const child_window&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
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
            std::optional<id_scope> m_scope; ///< its identities are its own: two children's kept states are two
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
 *     for (const nkx::ui::id child : m_mdi.order()) {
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
