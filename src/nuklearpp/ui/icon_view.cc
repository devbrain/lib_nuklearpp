/**
 * @file icon_view.cc
 * @brief Icon views
 */

#include <nuklearpp/ui/icon_view.hh>

#include <nuklearpp/input.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

#include "internals.hh"
#include "identity.hh"
#include "common.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nkx::ui {
    namespace {
        [[nodiscard]] struct nk_rect shifted(struct nk_rect r, float dx, float dy) noexcept {
            return nk_rect(r.x + dx, r.y + dy, r.w, r.h);
        }

        /// The logical window being built is the active one: its Nuklear window is the top modal, else the toolkit's
        /// active framed window, else (a window the toolkit doesn't frame) Nuklear's focused one; in it, the logical
        /// window with the keyboard (a child: its area's active one; the window's own controls otherwise)
        [[nodiscard]] bool active_window(const context& ui, const struct nk_window* win) noexcept {
            const nk_hash top = internal::layer(ui).top_modal_window();
            const window_tracker& tr = internal::windows(ui);
            const bool native = top != 0                        ? win->name == top
                                : tr.find(win->name) != nullptr ? win->name == tr.active()
                                                                : win == ui.native()->active;
            // (the logical window with the keyboard there: the active child, else the window's own controls)
            return native && tr.logical_of(win->name) == logical_window(ui);
        }
    }

    // ------------------------------------------------------------------------------------------------- layout

    void icon_view_state::lay_out(const context& ui, std::span<const icon_item> items, nkx::rect client,
                                  const icon_view_options& options) {
        lay_out(ui.current_widget_painter(), ui.current_theme(), ui->style.font, items, client, options,
                current_scrollbar_metrics(ui));
    }

    void icon_view_state::lay_out(const widget_painter& painter, const resolved_theme& theme,
                                  font_ref font, std::span<const icon_item> items,
                                  nkx::rect client, const icon_view_options& options,
                                  const scrollbar_metrics& bars) {
        m_options = options;
        m_bars = bars;
        m_client = client;
        const icon_view_metrics look = painter.icon_metrics(theme, font);
        m_font = look.font != nullptr ? look.font : font;
        // Whole pixels, as text measures on a pixel screen (a TrueType font's widths are fractional)
        const float fh = m_font != nullptr ? std::round(m_font->height) : 13.0f;
        const float icon = options.icon_size;
        const struct nk_vec2 cell = options.cell;
        const bool grid = options.arrangement != icon_arrangement::positioned;
        const float offset_x = std::isnan(options.icon_offset.x) ? (grid ? std::floor((cell.x - icon) / 2) : 0)
                                                                 : options.icon_offset.x;
        const float offset_y = std::isnan(options.icon_offset.y) ? (grid ? 2.0f : 0.0f) : options.icon_offset.y;
        const float title_center = std::isnan(options.title_center) ? std::floor(icon / 2) : options.title_center;
        const float title_width = options.title_width > 0 ? options.title_width : cell.x - 4;

        // The items' titles (they don't depend on the place)
        m_items.resize(items.size());
        for (std::size_t i = 0; i < items.size(); ++i) {
            placed& p = m_items[i];
            p.lines = painter.icon_title_lines(items[i].title, title_width, options.wrap, m_font);
            p.image = items[i].icon;
            p.selected_image = items[i].selected_icon;
            p.overlay = items[i].overlay;
        }

        // Places: an item's icon from its position (or its cell), its title centered under it
        const auto place = [&](float view_w, float view_h) {
            m_columns = std::max(1, static_cast<int>(view_w / cell.x));
            m_rows = std::max(1, static_cast<int>(view_h / cell.y));
            for (std::size_t i = 0; i < m_items.size(); ++i) {
                placed& p = m_items[i];
                const int n = static_cast<int>(i);
                struct nk_vec2 at = items[i].position;
                if (options.arrangement == icon_arrangement::rows) {
                    at = nk_vec2(static_cast<float>(n % m_columns) * cell.x, static_cast<float>(n / m_columns) * cell.y);
                } else if (options.arrangement == icon_arrangement::columns) {
                    at = nk_vec2(static_cast<float>(n / m_rows) * cell.x, static_cast<float>(n % m_rows) * cell.y);
                }
                p.icon = nk_rect(at.x + offset_x, at.y + offset_y, icon, icon);
                float widest = 0;
                for (const std::string& line : p.lines) {
                    widest = std::max(widest, std::round(text_width(m_font, line)));
                }
                p.center_x = p.icon.x + title_center;
                const float w = widest + 2 * look.title_pad_x;
                p.title = nk_rect(p.center_x - std::floor(w / 2), p.icon.y + icon + options.title_gap, w,
                                  static_cast<float>(p.lines.size()) * fh + look.title_pad_y);
            }
        };

        // The content's extent: a grid's cells, or the items and the origin
        const auto extent = [&](float view_w, float view_h) {
            place(view_w, view_h);
            struct nk_rect e = nk_rect(0, 0, 0, 0);
            if (options.arrangement == icon_arrangement::rows) {
                const int rows = (static_cast<int>(m_items.size()) + m_columns - 1) / m_columns;
                e = nk_rect(0, 0, view_w, static_cast<float>(rows) * cell.y);
            } else if (options.arrangement == icon_arrangement::columns) {
                const int columns = (static_cast<int>(m_items.size()) + m_rows - 1) / m_rows;
                e = nk_rect(0, 0, static_cast<float>(columns) * cell.x, view_h);
            } else {
                float left = 0, top = 0, right = 0, bottom = 0;
                for (const placed& p : m_items) {
                    left = std::min({left, p.icon.x, p.title.x});
                    top = std::min(top, p.icon.y);
                    right = std::max({right, p.icon.x + p.icon.w, p.title.x + p.title.w});
                    bottom = std::max(bottom, p.title.y + p.title.h);
                }
                e = nk_rect(left, top, right - left, bottom - top);
            }
            return e;
        };

        // The scroll bars the content needs: a bar narrows the view by its thickness less its overlap, which can
        // make the other one necessary
        const float bar = bars.thickness - options.bar_overlap;
        bool need_v = false, need_h = false;
        struct nk_rect e{};
        for (int pass = 0; pass < 3; ++pass) {
            const float w = client.w - (need_v ? bar : 0);
            const float h = client.h - (need_h ? bar : 0);
            e = extent(w, h);
            if (!options.scrollbars) {
                break;
            }
            need_h = e.x < 0 || e.x + e.w > w;
            need_v = e.y < 0 || e.y + e.h > h;
        }
        m_view = nk_rect(client.x, client.y, client.w - (need_v ? bar : 0), client.h - (need_h ? bar : 0));
        e = extent(m_view.w, m_view.h);
        const float o = options.bar_overlap;
        m_vbar_rect = need_v ? nk_rect(m_view.x + m_view.w, client.y - o, bars.thickness, m_view.h + 2 * o)
                             : nk_rect(0, 0, 0, 0);
        m_hbar_rect = need_h ? nk_rect(client.x - o, m_view.y + m_view.h, m_view.w + 2 * o, bars.thickness)
                             : nk_rect(0, 0, 0, 0);
        m_corner = need_v && need_h ? nk_rect(m_view.x + m_view.w + o, m_view.y + m_view.h + o,
                                              bars.thickness - 2 * o, bars.thickness - 2 * o)
                                    : nk_rect(0, 0, 0, 0);
        const auto line = [&](float c) {
            return static_cast<int>(options.scroll_line > 0 ? options.scroll_line : c / 4);
        };
        m_vbar.set_range(need_v ? static_cast<int>(e.y) : 0,
                         need_v ? std::max(static_cast<int>(e.y), static_cast<int>(e.y + e.h - m_view.h)) : 0,
                         static_cast<int>(m_view.h), line(cell.y));
        m_hbar.set_range(need_h ? static_cast<int>(e.x) : 0,
                         need_h ? std::max(static_cast<int>(e.x), static_cast<int>(e.x + e.w - m_view.w)) : 0,
                         static_cast<int>(m_view.w), line(cell.x));
        // Indices into items gone: nothing selected, no press held
        if (selected >= static_cast<int>(m_items.size())) {
            selected = -1;
        }
        if (m_pressed >= static_cast<int>(m_items.size())) {
            m_pressed = -1;
            m_drag = nk_vec2(0, 0);
            m_moved = false;
        }
        m_dropped = -1; // the caller has moved it by now
    }

    nkx::point icon_view_state::scroll() const noexcept {
        return nk_vec2(static_cast<float>(m_hbar.position()), static_cast<float>(m_vbar.position()));
    }

    nkx::rect icon_view_state::icon_rect(int i) const {
        if (i < 0 || i >= static_cast<int>(m_items.size())) {
            return nk_rect(0, 0, 0, 0);
        }
        const struct nk_vec2 s = scroll();
        return shifted(m_items[static_cast<std::size_t>(i)].icon, m_view.x - s.x, m_view.y - s.y);
    }

    nkx::rect icon_view_state::title_rect(int i) const {
        if (i < 0 || i >= static_cast<int>(m_items.size())) {
            return nk_rect(0, 0, 0, 0);
        }
        const struct nk_vec2 s = scroll();
        return shifted(m_items[static_cast<std::size_t>(i)].title, m_view.x - s.x, m_view.y - s.y);
    }

    int icon_view_state::item_at(nkx::point p) const {
        if (!inside(m_view, p)) {
            return -1;
        }
        for (int i = static_cast<int>(m_items.size()) - 1; i >= 0; --i) {
            if (inside(icon_rect(i), p) || inside(title_rect(i), p)) {
                return i;
            }
        }
        return -1;
    }

    bool icon_view_state::on_scrollbar(nkx::point p) const {
        return (m_vbar_rect.w > 0 && inside(m_vbar_rect, p)) || (m_hbar_rect.w > 0 && inside(m_hbar_rect, p));
    }

    bool icon_view_state::captured() const noexcept {
        return m_pressed >= 0 || m_vbar.captured() || m_hbar.captured();
    }

    void icon_view_state::cancel() noexcept {
        m_vbar.cancel();
        m_hbar.cancel();
        m_on_bar = false;
        if (m_pressed >= 0) {
            m_pressed = -1;
            m_moved = false;
            m_drag = nk_vec2(0, 0);
        }
    }

    // --------------------------------------------------------------------------------------------- the mouse

    void icon_view_state::update(nkx::point mouse, bool press, bool double_click, bool down, nkx::point wheel) {
        static_cast<icon_view_events&>(*this) = read(mouse, press, double_click, down, wheel);
    }

    icon_view_events icon_view_state::read(nkx::point mouse, bool press, bool double_click, bool down,
                                           nkx::point wheel) {
        icon_view_events ev;
        const scrollbar_options& bar_options = m_options.bars;
        // The scroll bars: a press on one, or one held
        if (m_on_bar || (press && on_scrollbar(mouse))) {
            bool changed = false;
            if (m_vbar_rect.w > 0) {
                changed = m_vbar.update(m_vbar_rect, m_bars, mouse, press, down, bar_options) || changed;
            }
            if (m_hbar_rect.w > 0) {
                changed = m_hbar.update(m_hbar_rect, m_bars, mouse, press, down, bar_options) || changed;
            }
            m_on_bar = m_vbar.captured() || m_hbar.captured();
            ev.scrolled = changed;
            return ev;
        }
        // A held item: dragged when movable; released, a click or a move. A new press while one is held (its release
        // missed) lets it go first
        if (m_pressed >= 0 && (press || double_click)) {
            down = false;
        }
        if (m_pressed >= 0) {
            if (m_options.movable) {
                m_drag = nk_vec2(std::floor(mouse.x - m_press.x), std::floor(mouse.y - m_press.y));
                m_moved = m_moved || m_drag.x != 0 || m_drag.y != 0;
            } else {
                m_moved = m_moved || mouse.x != m_press.x || mouse.y != m_press.y;
            }
            if (!down) {
                if (m_options.movable && m_moved) {
                    ev.moved = std::pair{m_pressed, m_drag};
                    m_dropped = m_pressed; // drawn where it was let go until laid out there
                } else if (!m_moved) {
                    ev.clicked = m_pressed;
                }
                m_pressed = -1;
                if (m_dropped < 0) {
                    m_drag = nk_vec2(0, 0);
                }
            }
            if (!press && !double_click) {
                return ev;
            }
        }
        // The wheel: three lines a notch, down the vertical bar (else along the horizontal one)
        if ((wheel.x != 0 || wheel.y != 0) && inside(m_view, mouse)) {
            const int before_v = m_vbar.position(), before_h = m_hbar.position();
            if (wheel.y != 0) {
                (m_vbar.enabled() ? m_vbar : m_hbar).scroll_lines(-static_cast<int>(wheel.y * 3));
            }
            if (wheel.x != 0) {
                m_hbar.scroll_lines(static_cast<int>(wheel.x * 3));
            }
            ev.scrolled = m_vbar.position() != before_v || m_hbar.position() != before_h;
        }
        if (!press && !double_click) {
            return ev;
        }
        if (!inside(m_view, mouse)) {
            return ev;
        }
        const int i = item_at(mouse);
        if (i < 0) {
            if (m_options.bare_clears) {
                selected = -1; // a press on no item
            }
            ev.bare = true;
            return ev;
        }
        selected = i;
        if (double_click) {
            ev.activated = i;
            return ev;
        }
        ev.pressed = i;
        m_pressed = i;
        m_press = mouse;
        m_drag = nk_vec2(0, 0);
        m_dropped = -1;
        m_moved = false;
        return ev;
    }

    // ------------------------------------------------------------------------------------------ the keyboard

    void icon_view_state::scroll_into_view(int i) {
        const struct nk_rect icon = icon_rect(i), title = title_rect(i);
        const float top = std::min(icon.y, title.y), bottom = std::max(icon.y + icon.h, title.y + title.h);
        const float left = std::min(icon.x, title.x), right = std::max(icon.x + icon.w, title.x + title.w);
        if (top < m_view.y) {
            m_vbar.set_position(m_vbar.position() - static_cast<int>(std::ceil(m_view.y - top)));
        } else if (bottom > m_view.y + m_view.h) {
            m_vbar.set_position(m_vbar.position() + static_cast<int>(std::ceil(bottom - (m_view.y + m_view.h))));
        }
        if (left < m_view.x) {
            m_hbar.set_position(m_hbar.position() - static_cast<int>(std::ceil(m_view.x - left)));
        } else if (right > m_view.x + m_view.w) {
            m_hbar.set_position(m_hbar.position() + static_cast<int>(std::ceil(right - (m_view.x + m_view.w))));
        }
    }

    bool icon_view_state::step_to(int index) {
        if (m_items.empty()) {
            return false;
        }
        const int i = std::clamp(index, 0, static_cast<int>(m_items.size()) - 1);
        const bool changed = i != selected;
        selected = i;
        scroll_into_view(i);
        return changed;
    }

    bool icon_view_state::step(int dx, int dy) {
        if (m_items.empty()) {
            return false;
        }
        if (selected < 0) {
            return step_to(0);
        }
        const int n = static_cast<int>(m_items.size());
        // A grid: the next cell that way, stopping at the edges (no wrapping to the next row or column)
        switch (m_options.arrangement) {
            case icon_arrangement::rows: {
                const int column = selected % m_columns + dx;
                const int to = selected + dx + dy * m_columns;
                return column >= 0 && column < m_columns && to >= 0 && to < n && step_to(to);
            }
            case icon_arrangement::columns: {
                const int row = selected % m_rows + dy;
                const int to = selected + dy + dx * m_rows;
                return row >= 0 && row < m_rows && to >= 0 && to < n && step_to(to);
            }
            case icon_arrangement::positioned: break;
        }
        // Positioned: the nearest icon that way
        const auto center = [&](int i) {
            const struct nk_rect r = m_items[static_cast<std::size_t>(i)].icon;
            return nk_vec2(r.x + r.w / 2, r.y + r.h / 2);
        };
        const struct nk_vec2 from = center(selected);
        int best = -1;
        float best_d = std::numeric_limits<float>::max();
        for (int i = 0; i < n; ++i) {
            const struct nk_vec2 c = center(i);
            const float along = (c.x - from.x) * static_cast<float>(dx) + (c.y - from.y) * static_cast<float>(dy);
            if (i == selected || along <= 0) {
                continue;
            }
            const float across = std::abs((c.x - from.x) * static_cast<float>(dy) + (c.y - from.y) * static_cast<float>(dx));
            const float d = along + 2 * across;
            if (d < best_d) {
                best_d = d;
                best = i;
            }
        }
        return best >= 0 && step_to(best);
    }

    // ---------------------------------------------------------------------------------------------- painting

    void icon_view_state::paint(const context& ui, const nkx::canvas& c, const icon_view_paint_options& options) const {
        paint(ui.current_widget_painter(), ui.current_scrollbar_painter(), ui.current_theme(), c, options);
    }

    void icon_view_state::paint(const widget_painter& painter, const scrollbar_painter& bars, const resolved_theme& theme,
                                const nkx::canvas& c, const icon_view_paint_options& options) const {
        const bool active = options.active, focused = options.focused;
        {
            const auto clip = c.clip(m_view);
            for (int i = 0; i < static_cast<int>(m_items.size()); ++i) {
                const placed& p = m_items[static_cast<std::size_t>(i)];
                const bool sel = i == selected;
                const bool dragged = i == m_pressed && m_options.movable && m_moved;
                const bool offset = dragged || i == m_dropped;
                const float dx = offset ? m_drag.x : 0, dy = offset ? m_drag.y : 0;
                const struct nk_vec2 s = scroll();
                const float ox = m_view.x - s.x + dx, oy = m_view.y - s.y + dy;
                painter.icon_item(c,
                                  {.icon = shifted(p.icon, ox, oy),
                                   .image = sel && active && p.selected_image ? &p.selected_image->native()
                                            : p.image                         ? &p.image->native()
                                                                              : nullptr,
                                   .overlay = p.overlay ? &p.overlay->native() : nullptr,
                                   .title = shifted(p.title, ox, oy),
                                   .lines = p.lines,
                                   .center_x = p.center_x + ox,
                                   .selected = sel,
                                   .active = active,
                                   .focused = sel && focused,
                                   .dragged = dragged,
                                   .text = m_options.text,
                                   .font = m_font},
                                  theme);
            }
        }
        if (m_vbar_rect.w > 0) {
            bars.paint(c, m_vbar.view(m_vbar_rect, m_bars), theme);
        }
        if (m_hbar_rect.w > 0) {
            bars.paint(c, m_hbar.view(m_hbar_rect, m_bars), theme);
        }
        if (m_corner.w > 0) {
            bars.corner(c, m_corner, theme);
        }
    }

    /// The mouse for update(ui, ...): `takes` the presses and the wheel
    icon_view_events read_view_mouse(context& ui, icon_view_state& state, bool takes, bool bar_held,
                                     const icon_view_input& input) {
            const auto in = nkx::input(ui);
            const struct nk_vec2 p = in.mouse_position();
            // A right press selects as a left one, held while the right button is; the scroll bars are the left's
            const bool right = input.right_press && in.mouse_pressed(mouse_button::right) && !state.on_scrollbar(p);
            const bool press = in.mouse_pressed(mouse_button::left) || right;
            // (a scroll bar's press is the left button's: the right one held doesn't keep it)
            const bool down =
                in.mouse_down(mouse_button::left) || (input.right_press && !bar_held && in.mouse_down(mouse_button::right));
            // The wheel; with Shift, its turns go along the horizontal bar (right toward the end)
            nkx::point wheel = takes ? in.wheel() : nkx::point{};
            if (in.key_down(nkx::input_key::shift) && wheel.y != 0) {
                wheel = {wheel.x - wheel.y, 0};
            }
            return state.read(p, takes && press, takes && in.mouse_pressed(mouse_button::double_click), down, wheel);
    }

    void icon_view_state::update(context& ui, const icon_view_input& input) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "icon_view_state::update(ui) must be used inside a window");
        static_cast<icon_view_events&>(*this) = {};
        if (ctx->current == nullptr) {
            return;
        }
        // The mouse is the view's where its window shows and no window above covers it (an inactive window's view
        // takes the wheel, and a press, which activates the window too). (Nuklear makes every window under the top
        // one read-only: not a test here.) Disabled, it lets a held press go: a drag begun before reports no move
        // when released after
        const bool off = effectively_disabled(ctx);
        if (off || under_modal(ui, building_window(ctx))) {
            cancel(); // (a modal hides the mouse from it: as Windows cancels a capture then)
        }
        const bool takes = !off && hits(ctx, ctx->current->layout->clip, ctx->input.mouse.pos); // (the hit test)
        static_cast<icon_view_events&>(*this) = read_view_mouse(ui, *this, takes, m_on_bar, input);
    }

    void icon_view_state::update(context& ui, std::string_view window, const icon_view_input& input) {
        const struct nk_vec2 p = ui.native()->input.mouse.pos;
        const bool blocked = blocked_by_modal(ui, window);
        if (blocked) {
            cancel(); // (as Windows cancels a capture when a modal comes up)
        }
        static_cast<icon_view_events&>(*this) = read_view_mouse(ui, *this, !blocked && !covered(ui, window, p), m_on_bar,
                                                                input);
    }

    // ------------------------------------------------------------------------------------------------ widget

    void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                   nkx::rect bounds_arg, const icon_view_options& options) {
        const struct nk_rect bounds = bounds_arg;
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::icon_view must be used inside a window");
        static_cast<icon_view_events&>(state) = {};
        if (ctx->current == nullptr) {
            return;
        }
        state.lay_out(ui, items, bounds, options);
        std::optional<int> entered;
        // The keyboard, when focused: the arrows, Home, End, Enter
        const std::uint64_t id = focus_key(ui, name);
        const bool focused = register_focusable(ui, id, bounds,
                                       {.mnemonic = 0, .action = mnemonic_action::focus, .takes_text = false,
                                        .tab_stop = true, .push_button = false})
                                 .focused;
        if (focused) {
            if (take_own_key(ui, key::right)) state.step(1, 0);
            if (take_own_key(ui, key::left)) state.step(-1, 0);
            if (take_own_key(ui, key::down)) state.step(0, 1);
            if (take_own_key(ui, key::up)) state.step(0, -1);
            if (take_own_key(ui, key::home)) state.step_to(0);
            if (take_own_key(ui, key::end)) state.step_to(static_cast<int>(items.size()) - 1);
            if (take_enter(ui) && state.selected >= 0) {
                entered = state.selected;
            }
        }
        // The mouse, when the window takes it: the state's events (Enter's activation first)
        state.update(ui);
        if (entered) {
            state.activated = entered;
        }
        const struct nk_window* root = building_window(ctx);
        state.paint(ui, nkx::canvas(ui.ref()), {.active = active_window(ui, root), .focused = focused});
    }

    void icon_view(context& ui, id name, std::span<const icon_item> items, nkx::rect bounds,
                   const icon_view_options& options) {
        icon_view(ui, name, icon_view_state_of(ui, name), items, bounds, options);
    }

    void icon_view(context& ui, id name, icon_view_state& state, std::span<const icon_item> items,
                   const icon_view_options& options) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::icon_view must be used inside a window");
        DEBUG_ENFORCE(options.height >= 0 && "nkx::ui::icon_view: the height must not be negative");
        if (ctx->current == nullptr || options.height < 0) {
            static_cast<icon_view_events&>(state) = {};
            return;
        }
        nk_layout_row_dynamic(ctx, options.height > 0 ? options.height : remaining_height(ui), 1);
        struct nk_rect cell{};
        (void)nk_widget(&cell, ctx); // (the view's cell, taken)
        icon_view(ui, name, state, items, cell, options);
    }

    void icon_view(context& ui, id name, std::span<const icon_item> items, const icon_view_options& options) {
        icon_view(ui, name, icon_view_state_of(ui, name), items, options);
    }

    icon_view_state& icon_view_state_of(context& ui, id name) {
        return identity::kept_state<icon_view_state>(ui, "##nkx.icon_view", name);
    }
}
