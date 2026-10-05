#pragma once

/**
 * @file node_editor.hh
 * @brief "Node Editor" (Nuklear's demo/common/node_editor.c): nodes are groups placed in an nkx::space, dragged by
 * their title bar (an nkx::custom_widget), linked by dragging from an output connector to an input; right-click
 * for the menu, middle-drag to pan
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <optional>
#include <string>
#include <vector>

namespace gallery {
    class node_editor_window {
        public:
            node_editor_window();

            /// The window; its right-click menu is the toolkit's (unclipped, with a check mark for the grid)
            void draw(nkx::ui::context& ui, bool& open);

        private:
            struct node {
                int id;
                std::string key;  ///< the group's identity: unique, unlike the names
                std::string name; ///< shown in the title bar
                struct nk_rect bounds; ///< in editor coordinates (before panning)
                struct nk_color color;
                int inputs;
                int outputs;
            };

            struct link {
                int from_node;
                int from_slot; ///< an output of from_node
                int to_node;
                int to_slot;   ///< an input of to_node
            };

            struct connector {
                int node;
                int slot;
            };

            void add(const char* name, struct nk_rect bounds, struct nk_color color, int inputs, int outputs);
            [[nodiscard]] const node* find(int id) const;

            std::vector<node> m_nodes; ///< in drawing order: the last one is on top
            std::vector<link> m_links{{0, 0, 2, 0}, {1, 0, 2, 1}};
            int m_next_id{0};
            bool m_show_grid{true};
            struct nk_vec2 m_panning{0, 0};
            int m_dragging{-1};                 ///< the node dragged by its title bar
            std::optional<connector> m_linking; ///< the output a link is being dragged from
    };
}
