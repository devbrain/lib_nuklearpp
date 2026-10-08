#pragma once

/**
 * @file tree.hh
 * @brief A tree view over the caller's model (docs/design/toolkit.md §7.3): nested node scopes, expanding and
 * collapsing, a selection, activation, the keyboard
 *
 * The application builds the nodes it has, every frame, nested as its model is: a node's body (its children) runs
 * while it is expanded. The toolkit keeps which nodes are expanded and which is selected (or the caller's
 * tree_state does), lays the rows out in a scrolling panel, and draws them through the widget painter.
 */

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
    /// A tree's state: kept by name in the window, or the caller's
    struct NKX_UI_EXPORT tree_state {
        std::unordered_set<std::uint64_t> expanded;
        id selected{};   ///< the selected node (empty: none); a key may be 0 (§28.13)
        id activated{};  ///< the node double-clicked (or Entered) this frame (empty: none)

        [[nodiscard]] bool is_expanded(id node) const { return expanded.contains(node.value); }
        void expand(id node, bool open = true);
        /// (a label isn't a node's identity: tree_node_id(parent, label) is; a name as one is `id{"name"}`)
        template<typename S>
            requires std::convertible_to<const S&, std::string_view>
        bool is_expanded(const S&) const = delete;
        template<typename S>
            requires std::convertible_to<const S&, std::string_view>
        void expand(const S&, bool = true) = delete;

        // The rows as built last frame, for the keyboard (internal)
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

    struct tree_options {
        float height{0};      ///< 0: the rest of the window
        float row_height{0};  ///< 0: from the font
    };

    struct tree_node_options {
        const struct nk_image* icon{nullptr};
        bool leaf{false};              ///< no children: no expander, never expanded
        bool initially_expanded{false};
    };

    /// What a widget painter is told to draw a tree's row
    struct tree_row_view {
        nkx::rect bounds{};
        nkx::rect expander{};     ///< empty for a leaf
        int depth{0};
        float indent{0};               ///< one level's indent
        std::string_view label;
        const struct nk_image* icon{nullptr};
        bool expandable{false};
        bool expanded{false};
        bool selected{false};
        bool focused{false};           ///< the tree has the keyboard and this row is selected
        bool hovered{false};
        const struct nk_user_font* font{nullptr};
    };

    /// nkx_ui_tree's scope: the panel the nodes go in
    class NKX_UI_EXPORT [[nodiscard]] tree_view {
        public:
            tree_view(context& ui, std::string_view name, const tree_options& options = {});
            tree_view(context& ui, std::string_view name, tree_state& state, const tree_options& options = {});
            ~tree_view();
            tree_view(const tree_view&) = delete;
            tree_view& operator=(const tree_view&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

            // For the nodes (internal)
            [[nodiscard]] tree_state& state() noexcept { return *m_state; }
            [[nodiscard]] context& toolkit() noexcept { return m_ui; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            [[nodiscard]] bool focused() const noexcept { return m_focused; }
            std::vector<std::uint64_t>& parents() noexcept { return m_parents; }
            /// Records a built row; true if the selection is to be scrolled into view at it
            void built(const tree_state::row& r, struct nk_rect bounds);

        private:
            void start(std::string_view name, const tree_options& options);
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

    /// nkx_ui_tree_node's scope: a row; its body (the children) runs while it is expanded
    class NKX_UI_EXPORT [[nodiscard]] tree_node {
        public:
            /// A node whose ID is its parent's and its label's
            tree_node(context& ui, std::string_view label, const tree_node_options& options = {});
            /// A node whose ID is `ident` itself (0 too): tree_state::selected and activated are it (§24.4, §28.13). An
            /// nkx::ui::id written as one, so a label never turns into an identity by a conversion
            template<typename I>
                requires std::same_as<std::remove_cvref_t<I>, id>
            tree_node(context& ui, const I& ident, std::string_view label, const tree_node_options& options = {})
                : m_ui(ui) {
                start(ident, label, options);
            }
            ~tree_node();
            tree_node(const tree_node&) = delete;
            tree_node& operator=(const tree_node&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }
            [[nodiscard]] id node_id() const noexcept { return id{m_id}; }

        private:
            void start(id ident, std::string_view label, const tree_node_options& options);
            void build(std::uint64_t id, std::string_view label, const tree_node_options& options);

            context& m_ui;
            tree_view* m_tree{nullptr};
            std::uint64_t m_id{0};
            bool m_open{false};
    };

    /// The ID a node gets from its parent's (empty: a node at the top; a parent keyed 0 is one, not the top) and its
    /// label (to compare with tree_state::selected)
    [[nodiscard]] NKX_UI_EXPORT id tree_node_id(id parent, std::string_view label) noexcept;
    /// (the parent is an identity: a label is tree_node_id({}, "Project"), a name as one `id{"Project"}`)
    template<typename S>
        requires std::convertible_to<const S&, std::string_view>
    id tree_node_id(const S&, std::string_view) = delete;

    /// A named tree's state (outside its scope; inside the window, within the same identity scope)
    [[nodiscard]] NKX_UI_EXPORT tree_state& tree_state_of(context& ui, std::string_view name);
}

/**
 * @brief A tree view; its body builds the nodes. Form: `nkx_ui_tree(ui, "assets") { nkx_ui_tree_node(ui, "Textures")
 * { nkx_ui_tree_node(ui, "stone.png", {.leaf = true}) {} } }`, or with the caller's tree_state:
 * `nkx_ui_tree(ui, "assets", my_state, {.height = 200})`
 */
#define nkx_ui_tree(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tree_view, nkx_ui_tree_, toolkit, __VA_ARGS__)

/// @brief A node of the enclosing nkx_ui_tree; its body (the children) runs while it is expanded
#define nkx_ui_tree_node(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::tree_node, nkx_ui_tree_node_, toolkit, __VA_ARGS__)
