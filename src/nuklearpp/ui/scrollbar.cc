/**
 * @file scrollbar.cc
 * @brief Scroll bars
 */

#include <nuklearpp/ui/scrollbar.hh>

#include <nuklearpp/input.hh>

#include "common.hh"
#include "keyboard_state.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>

namespace nkx::ui {
    namespace {
        constexpr int first_repeat = 12; ///< frames before a held part repeats
        constexpr int next_repeat = 3;

    }

    // ------------------------------------------------------------------------------------------------- the state

    void scrollbar_state::set_range(int minimum, int maximum, int page, int line) noexcept {
        m_minimum = minimum;
        m_maximum = std::max(minimum, maximum);
        m_page = std::max(1, page);
        m_line = std::max(1, line);
        set_position(m_position);
    }

    void scrollbar_state::set_position(int p) noexcept { m_position = std::clamp(p, m_minimum, m_maximum); }

    float scrollbar_state::length(struct nk_rect r) const noexcept {
        return m_axis == scroll_axis::vertical ? r.h : r.w;
    }

    float scrollbar_state::along(struct nk_rect r, struct nk_vec2 p) const noexcept {
        return std::floor(m_axis == scroll_axis::vertical ? p.y - r.y : p.x - r.x);
    }

    float scrollbar_state::arrow_length(struct nk_rect r, const scrollbar_metrics& m) const noexcept {
        return std::min(m.thickness, std::floor(length(r) / 2));
    }

    float scrollbar_state::thumb_start(struct nk_rect r, const scrollbar_metrics& m) const noexcept {
        return arrow_length(r, m) - m.overlap;
    }

    float scrollbar_state::thumb_size(struct nk_rect r, const scrollbar_metrics& m) const noexcept {
        if (!enabled()) {
            return 0;
        }
        // The track between the arrows, the thumb overlapping their ends
        const float track = length(r) - 2 * arrow_length(r, m) + 2 * m.overlap;
        float size = m.thumb_length;
        if (size <= 0) {
            const long whole = static_cast<long>(m_maximum - m_minimum) + m_page;
            const auto proportional = static_cast<float>(static_cast<long>(track) * m_page / std::max(1L, whole));
            size = std::clamp(proportional, m.min_thumb, std::max(m.min_thumb, track));
        }
        return size <= track ? size : 0;
    }

    float scrollbar_state::thumb_room(struct nk_rect r, const scrollbar_metrics& m) const noexcept {
        const float track = length(r) - 2 * arrow_length(r, m) + 2 * m.overlap;
        return std::max(0.0f, track - thumb_size(r, m));
    }

    float scrollbar_state::thumb_offset(struct nk_rect r, const scrollbar_metrics& m) const noexcept {
        const auto room = static_cast<long>(thumb_room(r, m));
        if (m_maximum == m_minimum || room <= 0) {
            return thumb_start(r, m);
        }
        return thumb_start(r, m) +
               static_cast<float>(static_cast<long>(m_position - m_minimum) * room / (m_maximum - m_minimum));
    }

    int scrollbar_state::position_for(struct nk_rect r, const scrollbar_metrics& m, float offset) const noexcept {
        const auto room = static_cast<long>(thumb_room(r, m));
        if (room <= 0) {
            return m_minimum;
        }
        const auto at = static_cast<long>(std::clamp(offset - thumb_start(r, m), 0.0f, static_cast<float>(room)));
        return m_minimum + static_cast<int>((at * (m_maximum - m_minimum) + room / 2) / room);
    }

    scroll_part scrollbar_state::part_at(struct nk_rect r, const scrollbar_metrics& m, float a) const noexcept {
        const float arrow = arrow_length(r, m);
        const float len = length(r);
        if (a < 0 || a >= len) {
            return scroll_part::none;
        }
        if (a < arrow) {
            return scroll_part::back;
        }
        if (a >= len - arrow) {
            return scroll_part::forward;
        }
        const float size = thumb_size(r, m);
        if (size <= 0) {
            return scroll_part::none;
        }
        const float thumb = thumb_offset(r, m);
        return a < thumb ? scroll_part::page_back : a >= thumb + size ? scroll_part::page_forward : scroll_part::thumb;
    }

    void scrollbar_state::step(scroll_part part) noexcept {
        switch (part) {
            case scroll_part::back: set_position(m_position - m_line); break;
            case scroll_part::forward: set_position(m_position + m_line); break;
            case scroll_part::page_back: set_position(m_position - m_page); break;
            case scroll_part::page_forward: set_position(m_position + m_page); break;
            default: break;
        }
    }

    bool scrollbar_state::update(nkx::rect r, const scrollbar_metrics& m, nkx::point mouse, bool pressed,
                                 bool down, const scrollbar_options& options) {
        const int before = m_position;
        const float a = along(r, mouse);
        if (pressed && inside(r, mouse) && enabled()) {
            m_hold = part_at(r, m, a);
            if (m_hold == scroll_part::none) {
                return false;
            }
            m_inside = true;
            m_repeat = first_repeat;
            m_live = options.live_thumb;
            m_drag_offset = a - thumb_offset(r, m);
            m_thumb_at = thumb_offset(r, m);
            step(m_hold);
            return m_position != before;
        }
        if (m_hold == scroll_part::none) {
            return false;
        }
        if (!down) {
            if (m_hold == scroll_part::thumb && !m_live) {
                set_position(position_for(r, m, m_thumb_at)); // where the dragged thumb was let go
            }
            m_hold = scroll_part::none;
            return m_position != before;
        }
        if (m_hold == scroll_part::thumb) {
            const float start = thumb_start(r, m);
            m_thumb_at = std::clamp(a - m_drag_offset, start, start + thumb_room(r, m));
            if (m_live) {
                set_position(position_for(r, m, m_thumb_at));
            }
            return m_position != before;
        }
        // A held arrow or track part repeats while the mouse stays over it
        m_inside = inside(r, mouse) && part_at(r, m, a) == m_hold;
        if (m_inside && --m_repeat <= 0) {
            m_repeat = next_repeat;
            step(m_hold);
        }
        return m_position != before;
    }

    scrollbar_view scrollbar_state::view(nkx::rect r, const scrollbar_metrics& m) const {
        scrollbar_view v;
        v.bounds = r;
        v.axis = m_axis;
        v.enabled = enabled();
        const bool vertical = m_axis == scroll_axis::vertical;
        const float arrow = arrow_length(r, m);
        v.back = vertical ? nk_rect(r.x, r.y, r.w, arrow) : nk_rect(r.x, r.y, arrow, r.h);
        v.forward = vertical ? nk_rect(r.x, r.y + r.h - arrow, r.w, arrow)
                             : nk_rect(r.x + r.w - arrow, r.y, arrow, r.h);
        const float size = thumb_size(r, m);
        if (size > 0) {
            const float at = m_hold == scroll_part::thumb && !m_live ? m_thumb_at : thumb_offset(r, m);
            v.thumb = vertical ? nk_rect(r.x, r.y + at, r.w, size) : nk_rect(r.x + at, r.y, size, r.h);
        }
        v.dragging = m_hold == scroll_part::thumb;
        v.pressed = m_hold != scroll_part::thumb && m_inside ? m_hold : scroll_part::none;
        return v;
    }

    // ---------------------------------------------------------------------------------------------- the painter

    scrollbar_painter::~scrollbar_painter() = default;

    scrollbar_metrics scrollbar_painter::metrics(const resolved_theme&) const {
        return {};
    }

    void scrollbar_painter::paint(const nkx::canvas& c, const scrollbar_view& v, const resolved_theme& t) const {
        // The default: a flat track, the arrows and the thumb as header-colored boxes, the arrows' triangles
        c.fill_rect(v.bounds, t.scrollbar_track);
        const auto box = [&](struct nk_rect r, bool down) {
            c.fill_rect(r, down ? t.selection : t.scrollbar_thumb);
            c.stroke_rect(r, t.frame);
        };
        box(v.back, v.pressed == scroll_part::back);
        box(v.forward, v.pressed == scroll_part::forward);
        const struct nk_color ink = v.enabled ? t.scrollbar_arrow : t.disabled_text;
        const auto arrow = [&](struct nk_rect r, bool back) {
            const float s = std::floor(std::min(r.w, r.h) / 4);
            const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
            if (v.axis == scroll_axis::vertical) {
                const float d = back ? -s / 2 : s / 2;
                c.fill_triangle(nk_vec2(cx - s, cy - d), nk_vec2(cx + s, cy - d), nk_vec2(cx, cy + d), ink);
            } else {
                const float d = back ? -s / 2 : s / 2;
                c.fill_triangle(nk_vec2(cx - d, cy - s), nk_vec2(cx - d, cy + s), nk_vec2(cx + d, cy), ink);
            }
        };
        arrow(v.back, true);
        arrow(v.forward, false);
        if (v.thumb.w > 0 && v.thumb.h > 0) {
            box(v.thumb, v.dragging);
        }
    }

    void scrollbar_painter::corner(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& t) const {
        c.fill_rect(bounds, t.scrollbar_thumb);
    }

    const scrollbar_painter& default_scrollbar_painter() {
        static const scrollbar_painter painter;
        return painter;
    }


    // -------------------------------------------------------------------------------------------- the widget

    scrollbar_metrics current_scrollbar_metrics(const context& ui) {
        return ui.current_scrollbar_painter().metrics(ui.current_theme());
    }

    void scrollbar_state::paint(const context& ui, const nkx::canvas& c, nkx::rect bounds) const {
        const scrollbar_painter& painter = ui.current_scrollbar_painter();
        const resolved_theme theme = ui.current_theme();
        paint(painter, theme, c, bounds, painter.metrics(theme));
    }

    void scrollbar_state::paint(const scrollbar_painter& painter, const resolved_theme& theme, const nkx::canvas& c,
                                nkx::rect bounds, const scrollbar_metrics& metrics) const {
        painter.paint(c, view(bounds, metrics), theme);
    }

    bool scrollbar_state::update(context& ui, nkx::rect bounds, const scrollbar_options& options) {
        return update(ui, bounds, current_scrollbar_metrics(ui), options);
    }

    bool scrollbar_state::update(context& ui, nkx::rect bounds_arg, const scrollbar_metrics& m,
                                 const scrollbar_options& options) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "scrollbar_state::update(ui, ...) must be used inside a window");
        if (ctx->current == nullptr) {
            return false;
        }
        // The window's input: none under a popup or modal (read-only), none outside its visible part. Disabled, it
        // lets a held press go
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool off = effectively_disabled(ctx);
        if (off || under_modal(ui, building_window(ctx))) {
            cancel(); // (a modal hides the mouse from it: as Windows cancels a capture then)
        }
        const bool takes = !off && (ctx->current->layout->flags & NK_WINDOW_ROM) == 0 &&
                           hits(ctx, ctx->current->layout->clip, p); // (the toolkit's hit test)
        return update(bounds_arg, m, p, takes && in.mouse_pressed(nkx::mouse_button::left),
                      in.mouse_down(nkx::mouse_button::left), options);
    }

    bool scrollbar_state::wheel(context& ui, nkx::rect area, int lines) {
        const nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "scrollbar_state::wheel must be used inside a window");
        if (ctx->current == nullptr || effectively_disabled(ctx) || under_modal(ui, building_window(ctx))) {
            return false;
        }
        const auto in = nkx::input(ui);
        const nkx::point w = in.wheel();
        if ((w.x == 0 && w.y == 0) || !hits(ctx, area, in.mouse_position())) {
            return false;
        }
        // Up the wheel is back along a vertical bar; a horizontal one takes the wheel's x, else its y
        const float notches = m_axis == scroll_axis::vertical ? -w.y : (w.x != 0 ? w.x : -w.y);
        const int before = m_position;
        // (fractions of a line add up across frames; a turn the other way drops the rest)
        const float turned = notches * static_cast<float>(lines);
        if ((turned > 0) != (m_wheel_rest > 0) && m_wheel_rest != 0) {
            m_wheel_rest = 0;
        }
        const float total = turned + m_wheel_rest;
        const auto whole = static_cast<int>(total);
        m_wheel_rest = total - static_cast<float>(whole);
        scroll_lines(whole);
        return m_position != before;
    }

    bool scrollbar(context& ui, scrollbar_state& state, nkx::rect bounds, const scrollbar_options& options) {
        DEBUG_ENFORCE(ui.native()->current != nullptr && "nkx::ui::scrollbar must be used inside a window");
        if (ui.native()->current == nullptr) {
            return false;
        }
        const bool changed = state.update(ui, bounds, options);
        state.paint(ui, nkx::canvas(ui.ref()), bounds);
        return changed;
    }
}
