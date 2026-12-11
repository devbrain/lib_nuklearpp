/**
 * @file tree.cc
 * @brief The tree view
 */

#include <nuklearpp/ui/tree.hh>

#include <nuklearpp/input.hh>
#include <nuklearpp/ui/keyboard.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>
#include <string>

namespace nkx::ui {

    void tree_state::expand(id node, bool open) {
        if (open) {
            expanded.insert(node.value);
        } else {
            expanded.erase(node.value);
        }
    }

    id tree_node_id(id parent, std::string_view label) noexcept {
        // (the top isn't parent 0: a node keyed 0 has children of its own)
        constexpr std::uint64_t top = identity::hash("##nkx.tree.top");
        return id{identity::mix(parent.empty() ? top : parent.value, identity::hash(label))};
    }

    tree_state& tree_state_of(context& ui, id name) {
        return identity::kept_state<tree_state>(ui, "##nkx.tree", name);
    }

    // ------------------------------------------------------------------------------------------------ the view

    tree_view::tree_view(context& ui, id name, const tree_options& options)
        : m_ui(ui),
          m_state(&identity::kept_state<tree_state>(ui, "##nkx.tree", name)) {
        start(name, options);
    }

    tree_view::tree_view(context& ui, id name, tree_state& state, const tree_options& options)
        : m_ui(ui),
          m_state(&state) {
        start(name, options);
    }

    void tree_view::start(id name, const tree_options& options) {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_tree must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        m_name = identity::nuklear_name(m_ui, "##nkx.tree", name); // Nuklear's group (its scroll), scoped
        m_state->activated = {};
        const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 13.0f;
        m_row_height = options.row_height > 0 ? options.row_height : std::max(fh, 16.0f) + 2;
        m_id = focus_key(m_ui, name);
        m_focused = !effectively_disabled(ctx) && internal::keyboard_of(m_ui).focused(logical_window(m_ui), m_id);
        if (m_focused) {
            keys(); // on last frame's rows: this frame shows the result
        }
        const float h = options.height > 0 ? options.height : remaining_height(m_ui);
        nk_layout_row_dynamic(ctx, h, 1);
        m_open = nk_group_begin(ctx, m_name.c_str(), NK_WINDOW_BORDER) != 0;
        if (!m_open) {
            return;
        }
        const struct nk_rect area = ctx->current->layout->bounds;
        m_focused = register_focusable(m_ui, m_id, area, {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = false,
                                                 .tab_stop = true, .push_button = false})
                        .focused;
        nk_uint sx = 0, sy = 0;
        nk_group_get_scroll(ctx, m_name.c_str(), &sx, &sy);
        m_content_top = ctx->current->layout->at_y - static_cast<float>(sy); // rows are drawn scrolled up by it
        m_state->building.clear();
        m_outer = internal::building(m_ui).tree;
        internal::building(m_ui).tree = this;
    }

    void tree_view::built(const tree_state::row& r, struct nk_rect bounds) {
        m_state->building.push_back(r);
        if (m_state->selected == id{r.id}) {
            m_selected_top = bounds.y - m_content_top;
        }
    }

    void tree_view::keys() {
        tree_state& s = *m_state;
        const auto& rows = s.rows;
        if (rows.empty()) {
            return;
        }
        auto at = std::ranges::find_if(rows, [&](const tree_state::row& r) { return s.selected == id{r.id}; });
        const int i = at == rows.end() ? -1 : static_cast<int>(at - rows.begin());
        const int count = static_cast<int>(rows.size());
        const auto select = [&](int k) {
            k = std::max(0, std::min(count - 1, k));
            s.selected = id{rows[static_cast<std::size_t>(k)].id};
            s.scroll_to_selected = true;
        };
        if (take_own_key(m_ui, key::down)) select(i + 1);
        if (take_own_key(m_ui, key::up)) select(i < 0 ? 0 : i - 1);
        if (take_own_key(m_ui, key::home)) select(0);
        if (take_own_key(m_ui, key::end)) select(count - 1);
        if (i < 0) {
            return;
        }
        const tree_state::row& r = rows[static_cast<std::size_t>(i)];
        if (take_own_key(m_ui, key::right) || take_own_char(m_ui, '+')) {
            if (r.expandable && !s.is_expanded(id{r.id})) {
                s.expand(id{r.id});
            } else if (r.expandable && i + 1 < count && !rows[static_cast<std::size_t>(i + 1)].top &&
                       rows[static_cast<std::size_t>(i + 1)].parent == r.id) {
                select(i + 1); // to the first child
            }
        }
        if (take_own_key(m_ui, key::left) || take_own_char(m_ui, '-')) {
            if (r.expandable && s.is_expanded(id{r.id})) {
                s.expand(id{r.id}, false);
            } else if (!r.top) {
                const auto parent = std::ranges::find_if(rows, [&](const tree_state::row& p) { return p.id == r.parent; });
                if (parent != rows.end()) {
                    select(static_cast<int>(parent - rows.begin()));
                }
            }
        }
        if (take_enter(m_ui)) {
            s.activated = id{r.id};
        }
    }

    tree_view::~tree_view() {
        if (!m_open) {
            return;
        }
        nk_context* ctx = m_ui.native();
        internal::building(m_ui).tree = m_outer;
        tree_state& s = *m_state;
        s.rows.swap(s.building);
        s.building.clear();
        const struct nk_rect area = ctx->current->layout->bounds;
        nk_group_end(ctx);
        // The selection scrolled into view (the keyboard moved it)
        if (s.scroll_to_selected && m_selected_top >= 0) {
            s.scroll_to_selected = false;
            nk_uint sx = 0, sy = 0;
            nk_group_get_scroll(ctx, m_name.c_str(), &sx, &sy);
            float scroll = static_cast<float>(sy);
            const float pitch = m_row_height + ctx->style.window.spacing.y;
            if (m_selected_top < scroll) {
                scroll = m_selected_top;
            } else if (m_selected_top + pitch > scroll + area.h) {
                scroll = m_selected_top + pitch - area.h;
            }
            nk_group_set_scroll(ctx, m_name.c_str(), sx, static_cast<nk_uint>(std::max(0.0f, scroll)));
        }
    }

    // ------------------------------------------------------------------------------------------------ the nodes

    tree_node::tree_node(context& ui, std::string_view label, const tree_node_options& options)
        : m_ui(ui) {
        tree_view* tree = internal::building(ui).tree;
        DEBUG_ENFORCE(tree != nullptr && "nkx_ui_tree_node must be used inside nkx_ui_tree");
        if (tree == nullptr) {
            return;
        }
        if (!options.identity.empty()) {
            build(options.identity.value, label, options); // the caller's own: selected == key, 0 too
            return;
        }
        const id parent = tree->parents().empty() ? id{} : id{tree->parents().back()};
        build(tree_node_id(parent, label).value, label, options);
    }

    void tree_node::build(std::uint64_t node, std::string_view label, const tree_node_options& options) {
        m_tree = internal::building(m_ui).tree;
        DEBUG_ENFORCE(m_tree != nullptr && "nkx_ui_tree_node must be used inside nkx_ui_tree");
        if (m_tree == nullptr) {
            return;
        }
        nk_context* ctx = m_ui.native();
        tree_state& s = m_tree->state();
        m_id = node;
        const id key{node};
        const int depth = static_cast<int>(m_tree->parents().size());
        const std::uint64_t parent = m_tree->parents().empty() ? 0 : m_tree->parents().back();
        const bool expandable = !options.leaf;
        if (s.seen.insert(node).second && options.initially_expanded && expandable) {
            s.expand(key);
        }

        nk_layout_row_dynamic(ctx, m_tree->row_height(), 1);
        struct nk_rect b{};
        const enum nk_widget_layout_states visible = nk_widget(&b, ctx);
        const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 13.0f;
        const float indent = std::max(fh, 16.0f);
        const struct nk_rect expander = expandable
                                            ? nk_rect(b.x + static_cast<float>(depth) * indent, b.y, indent, b.h)
                                            : nk_rect(0, 0, 0, 0);

        // The mouse: a press on the expander toggles, leaving the selection as it is (as Windows' tree views do);
        // elsewhere on the row a press selects, a double click toggles and activates
        const auto in = nkx::input(m_ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool hovered =
            visible != NK_WIDGET_INVALID && !effectively_disabled(ctx) && hits(ctx, b, p); // (the toolkit's hit test)
        const bool on_expander = expandable && inside(expander, p);
        if (hovered && in.mouse_pressed(nkx::mouse_button::double_click)) {
            if (expandable) {
                s.expand(key, !s.is_expanded(key));
            }
            if (!on_expander) {
                s.selected = key;
                s.activated = key;
            }
        } else if (hovered && in.mouse_pressed(nkx::mouse_button::left)) {
            if (on_expander) {
                s.expand(key, !s.is_expanded(key));
            } else {
                s.selected = key;
            }
        }

        const bool expanded = expandable && s.is_expanded(key);
        m_tree->built({.id = node, .parent = parent, .top = m_tree->parents().empty(), .expandable = expandable}, b);
        if (visible != NK_WIDGET_INVALID) {
            m_ui.current_widget_painter().tree_row(
                nkx::canvas(m_ui.ref()),
                {.bounds = b, .expander = expander, .depth = depth, .indent = indent, .label = label,
                 .icon = options.icon ? &options.icon->native() : nullptr, .expandable = expandable, .expanded = expanded, .selected = s.selected == key,
                 .focused = m_tree->focused() && s.selected == key, .hovered = hovered, .font = ctx->style.font},
                m_ui.current_theme());
        }
        m_open = expanded;
        if (m_open) {
            m_tree->parents().push_back(node);
        }
    }

    tree_node::~tree_node() {
        if (m_open && m_tree != nullptr) {
            m_tree->parents().pop_back();
        }
    }

    // ---------------------------------------------------------------------------------------------- the painter

    void widget_painter::tree_row(const nkx::canvas& c, const tree_row_view& r, const resolved_theme& t) const {
        // The default: a triangle for the expander (right closed, down open), the icon, the label; selected, the
        // label in the selection colors
        if (r.expandable) {
            const struct nk_rect e = r.expander;
            const float s = std::floor(std::min(e.w, e.h) / 3);
            const float cx = e.x + e.w / 2, cy = e.y + e.h / 2;
            if (r.expanded) {
                c.fill_triangle(nk_vec2(cx - s, cy - s / 2), nk_vec2(cx + s, cy - s / 2), nk_vec2(cx, cy + s / 2),
                                t.list_text);
            } else {
                c.fill_triangle(nk_vec2(cx - s / 2, cy - s), nk_vec2(cx - s / 2, cy + s), nk_vec2(cx + s / 2, cy),
                                t.list_text);
            }
        }
        float x = r.bounds.x + static_cast<float>(r.depth + 1) * r.indent + 2;
        if (r.icon != nullptr) {
            const float size = std::min(16.0f, r.bounds.h);
            c.image(nk_rect(x, r.bounds.y + (r.bounds.h - size) / 2, size, size), *r.icon);
            x += size + 4;
        }
        if (r.font == nullptr) {
            return;
        }
        const float w = text_width(r.font, r.label);
        const struct nk_rect text = nk_rect(x - 2, r.bounds.y, w + 4, r.bounds.h);
        if (r.selected) {
            c.fill_rect(text, t.selection);
        }
        c.text({.font = r.font}, nk_rect(x, r.bounds.y + (r.bounds.h - r.font->height) / 2, w + 1, r.font->height),
               r.selected ? t.selection_text : t.list_text, r.label);
        if (r.focused) {
            focus_ring(c, text, t);
        }
    }
}
