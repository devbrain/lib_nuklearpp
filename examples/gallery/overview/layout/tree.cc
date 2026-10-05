/**
 * @file tree.cc
 * @brief Layout / "Tree": selectable tree elements; selecting a parent selects its children
 */

#include "layout.hh"

namespace gallery::overview::layout {
    void tree_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Tree") {
            bool root = root_selected;
            nkx_tree_element(ctx, nkx::tree_kind::node, root, "Root") {
                if (root != root_selected) {
                    root_selected = root;
                    children_selected.fill(root);
                }
                bool node = children_selected[0];
                nkx_tree_element(ctx, nkx::tree_kind::node, node, "Node") {
                    if (node != children_selected[0]) {
                        children_selected[0] = node;
                        grandchildren_selected.fill(node);
                    }
                    nkx_grid(ctx, 18, 1, 120.0f) { // overview.c: 100 px, too narrow for the debug font
                        for (bool& selected : grandchildren_selected) {
                            nkx::selectable(ctx, selected, nkx::symbol::circle_solid,
                                            selected ? "Selected" : "Unselected");
                        }
                    }
                }
                nkx_grid(ctx, 18, 1, 120.0f) { // overview.c: 100 px, too narrow for the debug font
                    for (std::size_t i = 1; i < children_selected.size(); ++i) {
                        nkx::selectable(ctx, children_selected[i], nkx::symbol::circle_solid,
                                        children_selected[i] ? "Selected" : "Unselected");
                    }
                }
            }
        }
    }
}
