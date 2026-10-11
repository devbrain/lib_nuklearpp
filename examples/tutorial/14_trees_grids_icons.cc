/**
 * @file 14_trees_grids_icons.cc
 * @brief Tutorial, chapter 14: a tree view over the application's model, a property grid editing the selected
 * item, and an icon view of the same items
 *
 * See docs/tutorial/14-trees-grids-icons.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {
    // The model: a drawing made of layers, each holding shapes. The GUI only shows and edits it.
    enum shape_kind : int { circle, square, triangle };

    struct shape {
        int key;          // stable: the tree and the icon view identify the shape by it, not by its name
        std::string name;
        int kind;
        bool visible;
        int x, y;
        float scale;
    };

    struct layer {
        std::string name;
        std::vector<shape> shapes;
    };

    /// A 32 x 32 RGBA picture of a shape kind, for the icons (chapter 7 shows textures)
    std::vector<std::uint8_t> icon_pixels(int kind) {
        constexpr int n = 32;
        constexpr std::array<std::array<std::uint8_t, 3>, 3> colors{{{230, 160, 40}, {70, 130, 200}, {80, 170, 90}}};
        std::vector<std::uint8_t> rgba(n * n * 4, 0);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const float cx = static_cast<float>(x) + 0.5f - n / 2.0f;
                const float cy = static_cast<float>(y) + 0.5f - n / 2.0f;
                const bool inside = kind == circle   ? cx * cx + cy * cy < 13.0f * 13.0f
                                    : kind == square ? std::abs(cx) < 12 && std::abs(cy) < 12
                                                     : cy > -12 && cy < 12 && std::abs(cx) < (cy + 12) / 2;
                if (inside) {
                    const auto at = static_cast<std::size_t>((y * n + x) * 4);
                    const auto& c = colors[static_cast<std::size_t>(kind)];
                    rgba[at] = c[0];
                    rgba[at + 1] = c[1];
                    rgba[at + 2] = c[2];
                    rgba[at + 3] = 255;
                }
            }
        }
        return rgba;
    }
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 14: trees, property grids and icon views", .width = 800, .height = 520}) {
            m_tree.selected = 2; // the tree's state is the application's: it starts on the Sun
        }

    protected:
        void setup(nkx::sdlpp::context& ui) override {
            for (int kind = circle; kind <= triangle; ++kind) {
                const std::vector<std::uint8_t> pixels = icon_pixels(kind);
                if (auto made = nkx::sdlpp::texture::from_pixels(ui.renderer(), 32, 32, pixels)) {
                    m_icons[static_cast<std::size_t>(kind)] = std::move(*made);
                }
            }
        }

        void teardown() noexcept override {
            m_icons = {}; // textures go before the renderer
        }

        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            explorer_window(ui);
            shapes_window(ui);
        }

    private:
        void explorer_window(nkx::ui::context& ui) {
            nkx_ui_window(ui, "explorer", m_explorer, {.title = "Explorer", .sizable = true, .min_size = {300, 200}}) {
                const float height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
                nkx_ui_splitter(ui, "split", {.height = height, .initial = 0.45f, .scrollbars = false}) {
                    nkx_ui_pane(ui) {
                        outline(ui);
                    }
                    nkx_ui_pane(ui) {
                        properties(ui);
                    }
                }
                nkx_ui_status_bar(ui) {
                    nkx::ui::status_section(ui, m_status);
                }
            }
        }

        /// The tree: nested node scopes, built from the model every frame
        void outline(nkx::ui::context& ui) {
            nkx_ui_tree(ui, "outline", m_tree) {
                nkx_ui_tree_node(ui, "Drawing", {.initially_expanded = true}) {
                    for (const layer& l : m_layers) {
                        // A layer's identity is its label under "Drawing": fine while layers keep their names
                        nkx_ui_tree_node(ui, l.name, {.initially_expanded = true}) {
                            for (const shape& s : l.shapes) {
                                // A shape's identity is its key, so renaming it keeps it selected
                                nkx_ui_tree_node(ui, s.name, {.icon = icon(s.kind), .leaf = true, .identity = s.key}) {}
                            }
                        }
                    }
                }
            }
            // Read the events after the tree's scope: a double click or Enter on a shape shows or hides it
            if (shape* s = find(m_tree.activated)) {
                s->visible = !s->visible;
                m_status = s->name + (s->visible ? " shown" : " hidden");
            }
        }

        /// The property grid: rows over the selected shape's own variables, edited in place
        void properties(nkx::ui::context& ui) {
            shape* s = find(m_tree.selected);
            if (s == nullptr) {
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, "Select a shape in the tree.");
                }
                return;
            }
            nkx_ui_property_grid(ui, "properties", {.name_ratio = 0.4f}) {
                nkx_ui_property_section(ui, "Shape") {
                    if (nkx::ui::property_row(ui, "Name", s->name)) {
                        m_status = "Renamed to " + s->name;
                    }
                    nkx::ui::property_row(ui, "Kind", s->kind, {"Circle", "Square", "Triangle"});
                    nkx::ui::property_row(ui, "Visible", s->visible);
                }
                nkx_ui_property_section(ui, "Placement") {
                    nkx::ui::property_row(ui, "X", s->x, {0, 640, 1});
                    nkx::ui::property_row(ui, "Y", s->y, {0, 480, 1});
                    nkx::ui::property_row(ui, "Scale", s->scale, {0.1f, 4.0f, 0.1f});
                }
                nkx_ui_property_section(ui, "About") {
                    (void)nkx::ui::property_text(ui, "Layer", layer_of(s->key));
                    (void)nkx::ui::property_text(ui, "Key", std::to_string(s->key));
                }
            }
        }

        /// The icon view: the same shapes as icons, its selection kept in step with the tree's
        void shapes_window(nkx::ui::context& ui) {
            nkx_ui_window(ui, "shapes", m_shapes, {.title = "Shapes", .sizable = true}) {
                // The items are rebuilt every frame from the model (their titles are copied by the view)
                std::vector<nkx::ui::icon_item> items;
                std::vector<int> keys;
                for (const layer& l : m_layers) {
                    for (const shape& s : l.shapes) {
                        items.push_back({.title = s.name, .icon = icon(s.kind)});
                        keys.push_back(s.key);
                    }
                }
                // The tree's selection shows here too
                int selected = -1;
                for (std::size_t i = 0; i < keys.size(); ++i) {
                    if (m_tree.selected == nkx::id(keys[i])) {
                        selected = static_cast<int>(i);
                    }
                }
                m_view.selected = selected;
                nkx::ui::icon_view(ui, "icons", m_view, items, {.cell = {80, 70}});
                // ...and the view's goes back to the tree: a press, the arrow keys, a press on no icon
                if (m_view.selected != selected) {
                    m_tree.selected = m_view.selected >= 0 ? nkx::id(keys[static_cast<std::size_t>(m_view.selected)])
                                                           : nkx::id();
                }
                // Its events are fields of its state, until the next frame's call
                if (m_view.activated) {
                    shape* s = find(keys[static_cast<std::size_t>(*m_view.activated)]);
                    s->visible = !s->visible;
                    m_status = s->name + (s->visible ? " shown" : " hidden");
                }
            }
        }

        [[nodiscard]] nkx::optional<struct nk_image> icon(int kind) const {
            const nkx::sdlpp::texture& t = m_icons[static_cast<std::size_t>(kind)];
            return t ? nkx::optional<struct nk_image>(t.image()) : nkx::optional<struct nk_image>();
        }

        /// The shape a tree identity names, or null (none selected, or a layer)
        [[nodiscard]] shape* find(nkx::id node) {
            if (node.empty()) {
                return nullptr;
            }
            for (layer& l : m_layers) {
                for (shape& s : l.shapes) {
                    if (node == nkx::id(s.key)) {
                        return &s;
                    }
                }
            }
            return nullptr;
        }

        [[nodiscard]] std::string layer_of(int key) const {
            for (const layer& l : m_layers) {
                for (const shape& s : l.shapes) {
                    if (s.key == key) {
                        return l.name;
                    }
                }
            }
            return {};
        }

        std::vector<layer> m_layers{
            {"Background", {{1, "Sky", square, true, 0, 0, 4.0f}, {2, "Sun", circle, true, 520, 40, 1.5f}}},
            {"Foreground",
             {{3, "House", square, true, 200, 260, 2.0f},
              {4, "Roof", triangle, true, 200, 200, 2.0f},
              {5, "Tree", triangle, true, 420, 240, 1.2f},
              {6, "Pond", circle, false, 60, 380, 1.0f}}},
        };
        std::array<nkx::sdlpp::texture, 3> m_icons;
        nkx::ui::tree_state m_tree;
        nkx::ui::icon_view_state m_view;
        nkx::ui::window_state m_explorer{.bounds = {20, 20, 480, 380}};
        nkx::ui::window_state m_shapes{.bounds = {520, 20, 260, 300}};
        std::string m_status = "Ready";
};

SDLPP_MAIN(chapter_app)
