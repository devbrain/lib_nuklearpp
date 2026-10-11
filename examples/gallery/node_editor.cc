/**
 * @file node_editor.cc
 * @brief "Node Editor": nodes, connectors, links, a grid, panning and a context menu
 */

#include "node_editor.hh"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gallery {
    namespace {
        /// Where the connectors of a node sit: evenly spread over its height, on its left (inputs) or right
        /// (outputs) edge
        [[nodiscard]] nkx::point connector_at(nkx::rect bounds, int count, int slot, bool output) {
            const float step = bounds.h / static_cast<float>(count + 1);
            return nkx::point(output ? bounds.x + bounds.w : bounds.x, bounds.y + step * static_cast<float>(slot + 1));
        }

        /// A link's curve: leaves the output to the right, enters the input from the left
        void draw_link(const nkx::canvas& c, nkx::point from, nkx::point to) {
            c.curve(from, nkx::point(from.x + 50, from.y), nkx::point(to.x - 50, to.y), to, nkx::color(100, 100, 100));
        }
    }

    node_editor_window::node_editor_window() {
        add("Source", nkx::rect(40, 10, 180, 220), nkx::color(255, 0, 0), 0, 1);
        add("Source", nkx::rect(40, 260, 180, 220), nkx::color(0, 255, 0), 0, 1);
        add("Combine", nkx::rect(400, 100, 180, 220), nkx::color(0, 0, 255), 2, 2);
    }

    void node_editor_window::add(const char* name, nkx::rect bounds, struct nk_color color, int inputs,
                                 int outputs) {
        const int id = m_next_id++;
        m_nodes.push_back({id, "node" + std::to_string(id), name, bounds, color, inputs, outputs});
    }

    const node_editor_window::node* node_editor_window::find(int id) const {
        const auto it = std::ranges::find(m_nodes, id, &node::id);
        return it == m_nodes.end() ? nullptr : &*it;
    }

    void node_editor_window::draw(nkx::ui::context& ui, bool& open) {
        const nkx::context_ref ctx = ui;
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::minimizable | nkx::window_flags::closable |
                               nkx::window_flags::title | nkx::window_flags::no_scrollbar;
        auto win = nkx::window(ctx, open, "Node Editor", nkx::rect(950, 10, 640, 550), flags);
        if (!win) {
            return;
        }
        const auto in = nkx::input(ctx);
        const float header = nkx::group_header_height(ctx); // a group's title bar
        constexpr float connector_radius = 4.0f;
        const struct nk_color connector_color = nkx::color(100, 100, 100);

        nkx::space space(ctx, win.content_region().h);
        const nkx::rect area = space.bounds();
        const nkx::canvas c(ctx, area); // space coordinates
        const auto view = [&](nkx::rect r) { // editor coordinates to space coordinates
            return r.moved(-m_panning.x, -m_panning.y);
        };

        if (m_show_grid) {
            constexpr float grid = 32.0f;
            const struct nk_color grid_color = nkx::color(50, 50, 50);
            const auto first = [](float pan) { const float o = std::fmod(-pan, grid); return o < 0 ? o + grid : o; };
            for (float x = first(m_panning.x); x < area.w; x += grid) {
                c.line(nkx::point(x, 0), nkx::point(x, area.h), grid_color);
            }
            for (float y = first(m_panning.y); y < area.h; y += grid) {
                c.line(nkx::point(0, y), nkx::point(area.w, y), grid_color);
            }
        }

        for (node& n : m_nodes) {
            const nkx::rect r = view(n.bounds);
            nkx_at(ctx, r) {
                nkx_group(ctx, n.key, n.name, nkx::group_flags::border | nkx::group_flags::title |
                                             nkx::group_flags::no_scrollbar) {
                    nkx_grid(ctx, 25, 1) {
                        (void)nkx::color_button(ctx, n.color);
                        nkx::property(ctx, "#R:", n.color.r, 0, 255, 1);
                        nkx::property(ctx, "#G:", n.color.g, 0, 255, 1);
                        nkx::property(ctx, "#B:", n.color.b, 0, 255, 1);
                        nkx::property(ctx, "#A:", n.color.a, 0, 255, 1);
                    }
                }
            }

            // The title bar drags the node; it keeps hold however far the node moves
            nkx_at(ctx, nkx::rect(r.x, r.y, r.w, header)) {
                const bool dragged = m_dragging == n.id;
                const auto handle = nkx::custom_widget(ctx, {.drag_moves = dragged});
                if (dragged && handle.active) {
                    n.bounds.x += handle.drag.x;
                    n.bounds.y += handle.drag.y;
                }
            }

            // Outputs: a press starts a link
            for (int slot = 0; slot < n.outputs; ++slot) {
                const nkx::point p = connector_at(r, n.outputs, slot, true);
                nkx_at(ctx, nkx::rect::around(p, {2 * connector_radius, 2 * connector_radius})) {
                    const auto out = nkx::custom_widget(ctx);
                    c.fill_circle(p, connector_radius, connector_color);
                    if (out.active && !m_linking) {
                        m_linking = connector{n.id, slot};
                    }
                }
                if (m_linking && m_linking->node == n.id && m_linking->slot == slot) {
                    draw_link(c, p, space.to_local(in.mouse_position()));
                }
            }

            // Inputs: a release over one ends the link there
            for (int slot = 0; slot < n.inputs; ++slot) {
                const nkx::point p = connector_at(r, n.inputs, slot, false);
                nkx_at(ctx, nkx::rect::around(p, {2 * connector_radius, 2 * connector_radius})) {
                    const auto input = nkx::custom_widget(ctx);
                    c.fill_circle(p, connector_radius, connector_color);
                    if (m_linking && m_linking->node != n.id && input.hovered &&
                        in.mouse_released(nkx::mouse_button::left)) {
                        m_links.push_back({m_linking->node, m_linking->slot, n.id, slot});
                        m_linking.reset();
                    }
                }
            }
        }
        if (m_linking && !in.mouse_down(nkx::mouse_button::left)) {
            m_linking.reset(); // released elsewhere: no link
        }

        for (const link& l : m_links) {
            const node* from = find(l.from_node);
            const node* to = find(l.to_node);
            if (from && to) {
                draw_link(c, connector_at(view(from->bounds), from->outputs, l.from_slot, true),
                          connector_at(view(to->bounds), to->inputs, l.to_slot, false));
            }
        }

        // A press brings the topmost node under the mouse to the front, and starts dragging it on its title bar
        if (in.mouse_pressed(nkx::mouse_button::left) && in.hovering(area)) {
            const nkx::point mouse = space.to_local(in.mouse_position());
            const auto hit = std::ranges::find_if(m_nodes.rbegin(), m_nodes.rend(), [&](const node& n) {
                return NK_INBOX(mouse.x, mouse.y, n.bounds.x - m_panning.x, n.bounds.y - m_panning.y,
                                n.bounds.w, n.bounds.h);
            });
            m_dragging = -1;
            if (hit != m_nodes.rend()) {
                if (mouse.y < hit->bounds.y - m_panning.y + header) {
                    m_dragging = hit->id;
                }
                std::rotate(std::prev(hit.base()), hit.base(), m_nodes.end());
            }
        } else if (!in.mouse_down(nkx::mouse_button::left)) {
            m_dragging = -1;
        }

        // Middle-drag pans the view
        if (in.hovering(area) && in.mouse_down(nkx::mouse_button::middle)) {
            m_panning.x -= in.mouse_delta().x;
            m_panning.y -= in.mouse_delta().y;
        }

        nkx_ui_context_menu(ui, "node editor", area) {
            if (nkx::ui::menu_item(ui, "&New Node")) {
                add("New", nkx::rect(400 + m_panning.x, 260 + m_panning.y, 180, 220), nkx::color(255, 255, 255), 1, 2);
            }
            nkx::ui::menu_separator(ui);
            if (nkx::ui::menu_item(ui, "Show &Grid", {.checked = m_show_grid})) {
                m_show_grid = !m_show_grid;
            }
        }
    }
}
