#pragma once

/**
 * @file tree.hh
 * @brief A tree view over the caller's model: nested node scopes, expanding and collapsing, a selection,
 * activation and keyboard navigation.
 *
 * The application builds the nodes it has, every frame, nested as its model is: a node's body (its children) runs
 * while it is expanded, so only what shows is built. The toolkit keeps which nodes are expanded and which is
 * selected (in a tree_state kept by the tree's name in the window, or the caller's own), lays the rows out in a
 * scrolling panel, and draws them through the widget painter (widget_painter::tree_row).
 *
 * A node's identity is its parent's identity mixed with its label (tree_node_id), or an identity the caller gives
 * (tree_node_options::identity) for labels that repeat or change; tree_state::selected and tree_state::activated
 * hold these identities.
 *
 * The mouse: a press on a row selects it, and a press on its expander expands or collapses it, leaving the
 * selection as it is (as Windows' tree views do); a double click on the row selects, activates, and expands or
 * collapses. The keys, when the tree has the keyboard's focus: Up, Down, Home and
 * End move the selection; Right (or +) expands the selected node, or goes to its first child when it is expanded;
 * Left (or -) collapses it, or goes to its parent when it is collapsed; Enter activates it. The keys act on the
 * rows as built in the previous frame, and a selection they move is scrolled into view.
 *
 * @code
 * nkx_ui_tree(ui, "assets") {
 *     nkx_ui_tree_node(ui, "Textures", {.initially_expanded = true}) {
 *         for (const auto& t : textures) {
 *             nkx_ui_tree_node(ui, t.name, {.leaf = true}) {}
 *         }
 *     }
 * }
 * const auto& state = nkx::ui::tree_state_of(ui, "assets");
 * if (state.activated == nkx::ui::tree_node_id(nkx::ui::tree_node_id({}, "Textures"), "stone.png")) { open_stone(); }
 * @endcode
 */

#include <nuklearpp/image_ref.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/widgets.hh>

#include <nuklearpp_ui_export.h>

#include <concepts>
#include <cstdint>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace nkx::ui {
    /**
     * @brief A tree's state: the nodes expanded, the selection and this frame's activation. The toolkit keeps one
     * by the tree's name in the window (tree_state_of), or the caller passes its own to the tree.
     */
    struct NKX_UI_EXPORT tree_state {
        /// The expanded nodes, by their identities' values. Use is_expanded() and expand() rather than the set.
        std::unordered_set<std::uint64_t> expanded;
        /// The selected node; empty when none is. A node's identity may be the key 0, so test for none with
        /// `selected.empty()`, not by comparing with 0.
        id selected{};
        /// The node activated (double-clicked, or Enter on the selected node while the tree has the keyboard's
        /// focus); empty when none was. Reset when the tree's scope opens each frame; an Enter is set then, a
        /// double click when its node is built. Read it after the tree's scope ends; it lasts until the tree is built
        /// again.
        id activated{};

        /// Returns true if `node` is expanded.
        [[nodiscard]] bool is_expanded(id node) const { return expanded.contains(node.value); }
        /**
         * @brief Expands or collapses `node`.
         * @param node The node's identity (tree_node_id, or the identity it was given).
         * @param open True to expand, false to collapse.
         */
        void expand(id node, bool open = true);
        /// Rejects a string: a label isn't a node's identity; tree_node_id(parent, label) is, and a name used as an
        /// identity is written `id{"name"}`.
        template<typename S>
            requires std::convertible_to<const S&, std::string_view>
        bool is_expanded(const S&) const = delete;
        /// Rejects a string, as is_expanded does.
        template<typename S>
            requires std::convertible_to<const S&, std::string_view>
        void expand(const S&, bool = true) = delete;

      private:
        friend class tree_view;
        friend class tree_node;
        friend struct internal_access;

        // The rows as built last frame, for the keyboard (reached by the toolkit's internals only)
        struct row {
            std::uint64_t id{0};
            std::uint64_t parent{0};
            bool top{true};    ///< no parent (a node keyed 0 is one: `parent` doesn't say)
            bool expandable{false};
        };
        std::vector<row> rows;
        std::vector<row> building;
        std::unordered_set<std::uint64_t> seen; ///< nodes built once (their initial expansion is applied)
        bool scroll_to_selected{false};
    };

    /// How a tree view is laid out.
    struct tree_options {
        float height{0};      ///< The tree's height in pixels; 0 takes the rest of the window.
        /// A row's height in pixels; 0 derives it from the font (its height, at least 16, plus 2).
        float row_height{0};
    };

    /// How a tree node is built.
    struct tree_node_options {
        nkx::optional<image_ref> icon{}; ///< The image drawn before the label; none by default.
        bool leaf{false};                ///< The node has no children: no expander, and it is never expanded.
        /// Expands the node the first time this tree state sees it built; the user's choice holds after that.
        bool initially_expanded{false};
        /// The node's identity, given by the caller (`.identity = key`; the key 0 too): tree_state::selected and
        /// tree_state::activated hold it as given, so `state.activated == key` tells which node it is. Empty (the
        /// default): tree_node_id of the parent's identity and the label.
        id identity{};
    };

    /// What a widget painter is told to draw a tree's row (widget_painter::tree_row).
    struct tree_row_view {
        nkx::rect bounds{};            ///< The whole row, in screen coordinates.
        nkx::rect expander{};     ///< The expander's box, indented by the depth; empty for a leaf.
        int depth{0};                  ///< The node's nesting level: 0 at the top.
        float indent{0};               ///< One level's indent, in pixels.
        std::string_view label;        ///< The node's label; valid during the call.
        const struct nk_image* icon{nullptr}; ///< The node's icon, or null for none; valid during the call.
        bool expandable{false};        ///< The node is not a leaf: it has an expander.
        bool expanded{false};          ///< The node is expanded (its children show).
        bool selected{false};          ///< The node is the selected one.
        bool focused{false};           ///< The tree has the keyboard's focus and this row is selected.
        bool hovered{false};           ///< The mouse is over the row (by the toolkit's hit test; never while disabled).
        font_ref font{};               ///< The font to draw the label with.
    };

    /**
     * @brief The scope of nkx_ui_tree: the bordered, scrolling panel the nodes go in.
     *
     * It lays out one row of the window (tree_options::height tall, as wide as the content) and opens a Nuklear
     * group in it. The tree is a Tab stop and takes the keyboard's focus; with it, the keys are handled when the
     * scope opens (on the previous frame's rows). The nodes built in its body find it through the context. When it
     * ends, it scrolls a selection the keys moved into view.
     */
    class NKX_UI_EXPORT [[nodiscard]] tree_view {
        public:
            /**
             * @brief Opens a tree whose state the toolkit keeps under `name` in the current window.
             * @param ui The toolkit context.
             * @param name The tree's name: its identity in the window and its kept state's key.
             * @param options The tree's layout.
             * @pre A window is being built: a debug build fails a check; a release build makes a closed scope.
             */
            tree_view(context& ui, id name, const tree_options& options = {});
            /**
             * @brief Opens a tree with the caller's state.
             * @param ui The toolkit context.
             * @param name The tree's name: its identity in the window.
             * @param state The expanded nodes and the selection; kept by the caller, it must outlive the scope.
             * @param options The tree's layout.
             * @pre A window is being built: a debug build fails a check; a release build makes a closed scope.
             */
            tree_view(context& ui, id name, tree_state& state, const tree_options& options = {});
            /// Ends the tree's panel, if it was opened, and records the rows built for the next frame's keys.
            ~tree_view();
            tree_view(const tree_view&) = delete;
            tree_view& operator=(const tree_view&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// Returns true if the tree's panel is open (it shows): its nodes are to be built.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            friend class tree_node; // the nodes reach the view's parts

            [[nodiscard]] tree_state& state() noexcept { return *m_state; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            [[nodiscard]] bool focused() const noexcept { return m_focused; }
            std::vector<std::uint64_t>& parents() noexcept { return m_parents; }
            /// Records a built row, and where the selected row is, for scrolling it into view
            void built(const tree_state::row& r, struct nk_rect bounds);

            void start(id name, const tree_options& options);
            void keys();

            context& m_ui;
            tree_state* m_state;
            std::string m_name;
            bool m_open{false};
            bool m_focused{false};
            float m_row_height{0};
            std::uint64_t m_id{0};
            std::vector<std::uint64_t> m_parents; ///< the nodes being built, outermost first
            float m_selected_top{-1};              ///< the selected row's top, from the content's top
            float m_content_top{0};
            tree_view* m_outer{nullptr};
    };

    /**
     * @brief The scope of nkx_ui_tree_node: a node's row in the enclosing tree; its body (the children) runs while
     * the node is expanded.
     *
     * It builds the row, handles the mouse on it (see the file's description) and draws it through the widget
     * painter.
     */
    class NKX_UI_EXPORT [[nodiscard]] tree_node {
        public:
            /**
             * @brief Builds a node's row.
             * @param ui The toolkit context.
             * @param label The text shown; also the node's identity within its parent, unless `options.identity`
             * is given.
             * @param options The icon, whether it is a leaf, its initial expansion and its identity.
             * @pre Inside nkx_ui_tree: a debug build fails a check; a release build makes a closed scope.
             */
            tree_node(context& ui, std::string_view label, const tree_node_options& options = {});
            /// Ends the node: the nodes after it are its siblings.
            ~tree_node();
            tree_node(const tree_node&) = delete;
            tree_node& operator=(const tree_node&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// Returns true if the node is expanded: its children are to be built.
            explicit operator bool() const & noexcept { return m_open; }
            /// Returns the node's identity: `options.identity` if given, else tree_node_id(parent, label); the empty
            /// id for a node built outside a tree (a release build's misuse).
            [[nodiscard]] id node_id() const noexcept { return m_tree != nullptr ? id{m_id} : id{}; }

        private:
            void build(std::uint64_t id, std::string_view label, const tree_node_options& options);

            context& m_ui;
            tree_view* m_tree{nullptr};
            std::uint64_t m_id{0};
            bool m_open{false};
    };

    /**
     * @brief Returns the identity a node labeled `label` gets under `parent`, to compare with tree_state::selected
     * and tree_state::activated.
     * @param parent The parent node's identity; empty for a node at the top (a parent keyed 0 is a node, not the
     * top).
     * @param label The node's label.
     */
    [[nodiscard]] NKX_UI_EXPORT id tree_node_id(id parent, std::string_view label) noexcept;
    /// Rejects a string as the parent: the parent is an identity. A top node labeled "Project" is
    /// tree_node_id({}, "Project"); a name used as an identity is written `id{"Project"}`.
    template<typename S>
        requires std::convertible_to<const S&, std::string_view>
    id tree_node_id(const S&, std::string_view) = delete;

    /**
     * @brief Returns the state the toolkit keeps for the tree `name` (expanded nodes, selection, activation), to
     * read or change it outside the tree's scope.
     *
     * Call it inside the tree's window, within the same identity scope as the tree. A debug build fails a check
     * outside any window.
     */
    [[nodiscard]] NKX_UI_EXPORT tree_state& tree_state_of(context& ui, id name);
}

/**
 * @brief Opens a tree view; its body builds the nodes.
 *
 * Forms: `nkx_ui_tree(ui, name)`, `nkx_ui_tree(ui, name, options)`, `nkx_ui_tree(ui, name, state)` and
 * `nkx_ui_tree(ui, name, state, options)`, as the nkx::ui::tree_view constructors take them. The body runs only
 * while the tree shows; an `else` after the block doesn't compile.
 * @code
 * nkx::ui::tree_state my_state;   // kept by the caller
 * nkx_ui_tree(ui, "assets", my_state, {.height = 200}) {
 *     nkx_ui_tree_node(ui, "Textures") {
 *         nkx_ui_tree_node(ui, "stone.png", {.leaf = true}) {}
 *     }
 * }
 * @endcode
 */
#define nkx_ui_tree(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tree_view, nkx_ui_tree_, toolkit, __VA_ARGS__)

/**
 * @brief A node of the enclosing nkx_ui_tree; its body (the children) runs while it is expanded.
 *
 * Forms: `nkx_ui_tree_node(ui, label)` and `nkx_ui_tree_node(ui, label, options)`. A leaf still needs a body,
 * usually empty: `nkx_ui_tree_node(ui, "file.txt", {.leaf = true}) {}`.
 * @code
 * for (const auto& item : folder.items) {
 *     nkx_ui_tree_node(ui, item.name, {.leaf = !item.is_folder, .identity = item.key}) {
 *         build_children(item);
 *     }
 * }
 * @endcode
 */
#define nkx_ui_tree_node(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tree_node, nkx_ui_tree_node_, toolkit, __VA_ARGS__)
