/**
 * @file property_grid.cc
 * @brief The property grid
 */

#include <nuklearpp/ui/property_grid.hh>

#include <nuklearpp/input.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/ui/keyboard.hh>

#include "internals.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>
#include <string>
#include <type_traits>

namespace nkx::ui {
    namespace {
        /// The grid being built, its name cell drawn and the value's cell next in the layout; null outside one
        property_grid* begin_row(context& ui, std::string_view name) {
            property_grid* grid = internal::building(ui).grid;
            DEBUG_ENFORCE(grid != nullptr && "nkx::ui::property_row must be used inside nkx_ui_property_grid");
            if (grid == nullptr) {
                return nullptr;
            }
            nk_context* ctx = ui.native();
            nk_layout_row(ctx, NK_DYNAMIC, internal_access::row_height(*grid), 2, internal_access::ratios(*grid));
            struct nk_rect cell{};
            if (nk_widget(&cell, ctx) != NK_WIDGET_INVALID) {
                ui.current_widget_painter().property_name(
                    nkx::canvas(ui.ref()),
                    {.bounds = cell, .name = name, .depth = internal_access::section_depth(*grid), .font = ctx->style.font},
                    ui.current_theme());
            }
            return grid;
        }

        /// The value's identity in the window: the grid's, the section's and the row's, mixed (joined names would make
        /// "A/B" and "C" one with "A" and "B/C")
        [[nodiscard]] id field_id(const property_grid& grid, std::string_view name) {
            const std::uint64_t section = identity::mix(internal_access::identity(grid).value,
                                                        internal_access::section_key(grid));
            return id(identity::mix(section, identity::hash(name)));
        }

        /// A number row: core's number field, with the focus the other rows have (Tab, a click, the ring);
        /// focused, the arrow keys step it within its range (Up and Right forward, Down and Left back)
        template<typename T>
        [[nodiscard]] nkx::widget_result number_row(context& ui, const property_grid& grid, std::string_view name,
                                                    T& value, number_range<T> range) {
            const id field = field_id(grid, name);
            const nkx::rect cell = nkx::next_widget_bounds(ui);
            const bool focused = register_focusable(ui, focus_key(ui, field), cell,
                                           {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = false,
                                            .tab_stop = true, .push_button = false})
                                     .focused;
            // Nuklear's field while its text is typed: the arrows are its cursor's then, and the focus leaving it
            // (Tab) hands its text over as Nuklear does when another field takes over: saved, then committed as the
            // field is built. A "##" name is keyed by its place among the window's fields
            nk_window* win = ui.native()->current;
            const std::string label = nkx::detail::id_text(field); // ("##" and its digits: no label shown)
            const nk_hash hash = nk_murmur_hash(label.c_str(), static_cast<int>(label.size()), win->property.seq);
            constexpr int property_edit = 1; // Nuklear's NK_PROPERTY_EDIT (an enum of its implementation)
            const bool typing =
                win->property.active != 0 && win->property.name == hash && win->property.state == property_edit;
            if (typing && !focused) {
                win->property.prev_state = property_edit;
                win->property.prev_name = hash;
                win->property.prev_length = win->property.length;
                std::copy_n(win->property.buffer, win->property.length, win->property.prev_buffer);
                win->property.active = 0;
                win->property.state = 0;
                win->edit.active = nk_false;
            }
            bool stepped = false;
            bool nan = false;
            if constexpr (std::is_floating_point_v<T>) {
                nan = std::isnan(value);
            }
            if (focused && !typing && !nan) {
                // In a wider type: a step past the range's end stops there (no overflow)
                using wide = std::conditional_t<std::is_integral_v<T>, long long, long double>;
                const auto step = [&](T by) {
                    const T next = static_cast<T>(std::clamp<wide>(static_cast<wide>(value) + static_cast<wide>(by),
                                                                   static_cast<wide>(range.min),
                                                                   static_cast<wide>(range.max)));
                    stepped = stepped || next != value;
                    value = next;
                };
                if (take_own_key(ui, key::up) || take_own_key(ui, key::right)) {
                    step(range.step);
                }
                if (take_own_key(ui, key::down) || take_own_key(ui, key::left)) {
                    step(static_cast<T>(-range.step));
                }
            }
            nkx::widget_result r = nkx::property(ui, label, value, range.min, range.max, range.step);
            if constexpr (std::is_floating_point_v<T>) {
                r.changed = r.changed && !(nan && std::isnan(value)); // (Nuklear reports a NaN changed: NaN != NaN)
            }
            r.changed = r.changed || stepped;
            if (focused) {
                ui.current_widget_painter().focus_ring(nkx::canvas(ui.ref()), cell, ui.current_theme());
            }
            return r;
        }
    }

    // ------------------------------------------------------------------------------------------------ the grid

    property_grid_state& property_grid_state_of(context& ui, id name) {
        return identity::kept_state<property_grid_state>(ui, "##nkx.grid", name);
    }

    property_grid::property_grid(context& ui, id name, const property_grid_options& options)
        : m_ui(ui),
          m_state(&identity::kept_state<property_grid_state>(ui, "##nkx.grid", name)) {
        start(name, options);
    }

    property_grid::property_grid(context& ui, id name, property_grid_state& state,
                                 const property_grid_options& options)
        : m_ui(ui),
          m_state(&state) {
        start(name, options);
    }

    void property_grid::start(id name, const property_grid_options& options) {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_property_grid must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        m_id = name;
        m_section_key = identity::hash(std::string_view{}); // (no section: the empty title's)
        m_ratios[0] = std::clamp(options.name_ratio, 0.1f, 0.9f);
        m_ratios[1] = 1.0f - m_ratios[0];
        const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 13.0f;
        m_row_height = options.row_height > 0 ? options.row_height : fh + 2 * ctx->style.edit.padding.y + 4;
        const float h = options.height > 0 ? options.height : remaining_height(m_ui);
        nk_layout_row_dynamic(ctx, h, 1);
        m_open = nk_group_begin(ctx, identity::nuklear_name(m_ui, "##nkx.grid", m_id).c_str(), NK_WINDOW_BORDER) != 0;
        if (m_open) {
            m_outer = internal::building(m_ui).grid;
            internal::building(m_ui).grid = this;
        }
    }

    property_grid::~property_grid() {
        if (m_open) {
            internal::building(m_ui).grid = m_outer;
            nk_group_end(m_ui.native());
        }
    }

    // --------------------------------------------------------------------------------------------- the sections

    property_section::property_section(context& ui, std::string_view title)
        : m_ui(ui),
          m_grid(internal::building(ui).grid) {
        DEBUG_ENFORCE(m_grid != nullptr && "nkx_ui_property_section must be used inside nkx_ui_property_grid");
        if (m_grid == nullptr) {
            return;
        }
        nk_context* ctx = ui.native();
        // Its key: the title's hash; a title repeated in the grid, mixed with how many came before
        const std::uint64_t hash = identity::hash(title);
        const int before = m_grid->m_titles[hash]++;
        const std::uint64_t id = before == 0 ? hash : identity::mix(hash, static_cast<std::uint64_t>(before));
        nk_layout_row_dynamic(ctx, m_grid->row_height(), 1);
        struct nk_rect row{};
        const enum nk_widget_layout_states visible = nk_widget(&row, ctx);
        // A click on the header opens or closes it
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (visible != NK_WIDGET_INVALID && !effectively_disabled(ctx) && in.mouse_pressed(nkx::mouse_button::left) &&
            hits(ctx, row, p)) { // (the toolkit's hit test)
            auto& closed = m_grid->state().closed;
            if (!closed.erase(id)) {
                closed.insert(id);
            }
        }
        m_open = !m_grid->state().closed.contains(id);
        if (visible != NK_WIDGET_INVALID) {
            ui.current_widget_painter().property_section(
                nkx::canvas(ui.ref()), {.bounds = row, .title = title, .open = m_open, .font = ctx->style.font},
                ui.current_theme());
        }
        if (m_open) {
            m_outer_key = m_grid->m_section_key;
            m_grid->m_section_key = id;
            ++m_grid->m_section_depth;
        }
    }

    property_section::~property_section() {
        if (m_open && m_grid != nullptr) {
            m_grid->m_section_key = m_outer_key;
            --m_grid->m_section_depth;
        }
    }

    // ------------------------------------------------------------------------------------------------- the rows

    nkx::widget_result property_row(context& ui, std::string_view name, std::string& value) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        const nkx::edit_result r = nkx::ui::edit(ui, field_id(*grid, name), value);
        return nkx::widget_result{r.changed, r.hovered, false, r.entered, r.exited, r.bounds};
    }

    nkx::widget_result property_row(context& ui, std::string_view name, bool& value) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        // (no label: the row's name is the grid's)
        return nkx::ui::checkbox(ui, "", value, {.disabled = false, .tab_stop = true, .identity = field_id(*grid, name)});
    }

    nkx::widget_result property_row(context& ui, std::string_view name, int& value, number_range<int> range) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        return number_row(ui, *grid, name, value, range);
    }

    nkx::widget_result property_row(context& ui, std::string_view name, float& value, number_range<float> range) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        return number_row(ui, *grid, name, value, range);
    }

    nkx::widget_result property_row(context& ui, std::string_view name, double& value, number_range<double> range) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        return number_row(ui, *grid, name, value, range);
    }

    nkx::widget_result property_row(context& ui, std::string_view name, int& value, string_list choices) {
        const property_grid* grid = begin_row(ui, name);
        if (grid == nullptr) {
            return {};
        }
        return nkx::ui::combo_box(ui, field_id(*grid, name), value, choices);
    }

    nkx::widget_result property_text(context& ui, std::string_view name, std::string_view text) {
        if (begin_row(ui, name) == nullptr) {
            return {};
        }
        // (a label: hovered, entered and exited as it reports them)
        const nkx::display_result l = nkx::label(ui, text);
        return nkx::widget_result{false, l.hovered, false, l.entered, l.exited, l.bounds};
    }

    // ---------------------------------------------------------------------------------------------- the painter

    void widget_painter::property_name(const nkx::canvas& c, const property_name_view& v,
                                       const resolved_theme& t) const {
        const struct nk_rect cell = v.bounds;
        const std::string_view name = v.name;
        const int depth = v.depth;
        const struct nk_user_font* font = v.font;
        if (font == nullptr) {
            return;
        }
        const float x = cell.x + 4 + static_cast<float>(depth) * font->height;
        c.text({.font = font}, nk_rect(x, cell.y + (cell.h - font->height) / 2, cell.x + cell.w - x, font->height),
               t.list_text, name);
        c.line(nk_vec2(cell.x, cell.y + cell.h), nk_vec2(cell.x + cell.w, cell.y + cell.h), t.divider);
    }

    void widget_painter::property_section(const nkx::canvas& c, const property_section_view& v,
                                          const resolved_theme& t) const {
        const struct nk_rect row = v.bounds;
        const std::string_view title = v.title;
        const bool open = v.open;
        const struct nk_user_font* font = v.font;
        // A header-colored bar, an expander triangle, the title
        c.fill_rect(row, t.header_background);
        const float s = std::floor(row.h / 6);
        const float cx = row.x + row.h / 2, cy = row.y + row.h / 2;
        if (open) {
            c.fill_triangle(nk_vec2(cx - s, cy - s / 2), nk_vec2(cx + s, cy - s / 2), nk_vec2(cx, cy + s / 2),
                            t.header_text);
        } else {
            c.fill_triangle(nk_vec2(cx - s / 2, cy - s), nk_vec2(cx - s / 2, cy + s), nk_vec2(cx + s / 2, cy),
                            t.header_text);
        }
        if (font != nullptr) {
            c.text({.font = font}, nk_rect(row.x + row.h, row.y + (row.h - font->height) / 2, row.w - row.h,
                                           font->height),
                   t.header_text, title);
        }
    }
}
