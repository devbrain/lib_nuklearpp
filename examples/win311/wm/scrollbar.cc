/**
 * @file scrollbar.cc
 * @brief Windows 3.1's scroll bar look
 */

#include "wm/scrollbar.hh"

namespace win311::wm {
    namespace {
        /// A blank raised button the size of `r`: the scroll arrows' look without the arrow
        void raised_box(const nkx::canvas& c, const look::theme& t, irect r) {
            using res::sys_color;
            look::fill(c, r.inset(1), t.color(sys_color::btn_face));
            look::outline(c, r, t.color(sys_color::window_frame));
            look::fill(c, {r.x + 1, r.y + 1, r.w - 3, 1}, t.color(sys_color::btn_highlight));
            look::fill(c, {r.x + 1, r.y + 2, 1, r.h - 4}, t.color(sys_color::btn_highlight));
            look::fill(c, {r.right() - 3, r.y + 2, 2, r.h - 3}, t.color(sys_color::btn_shadow));
            // The shadow's upper row leaves the highlight's last pixel, as the arrow bitmaps do
            look::fill(c, {r.x + 2, r.bottom() - 3, r.w - 3, 1}, t.color(sys_color::btn_shadow));
            look::fill(c, {r.x + 1, r.bottom() - 2, r.w - 2, 1}, t.color(sys_color::btn_shadow));
            look::fill(c, {r.right() - 2, r.y + 1, 1, 1}, t.color(sys_color::btn_shadow));
        }

        [[nodiscard]] irect pixels(struct nk_rect r) {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }
    }

    nkx::ui::scrollbar_metrics scrollbar_look::metrics(const nkx::ui::resolved_theme&) const {
        return scroll_metrics;
    }

    void scrollbar_look::paint(const nkx::canvas& c, const nkx::ui::scrollbar_view& v,
                               const nkx::ui::resolved_theme&) const {
        using look::obm;
        const look::theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        const bool vertical = v.axis == nkx::ui::scroll_axis::vertical;
        const bool on = v.enabled;
        const bool back_down = v.pressed == nkx::ui::scroll_part::back;
        const bool forward_down = v.pressed == nkx::ui::scroll_part::forward;
        // The track: the scroll bar color inside a black outline
        look::fill(c, r.inset(1), t.color(res::sys_color::scrollbar));
        look::outline(c, r, t.color(res::sys_color::window_frame));
        if (vertical) {
            look::bitmap(c, t, !on ? obm::up_disabled : back_down ? obm::up_pressed : obm::up, r.x, r.y);
            look::bitmap(c, t, !on ? obm::down_disabled : forward_down ? obm::down_pressed : obm::down, r.x,
                         r.bottom() - thickness);
        } else {
            look::bitmap(c, t, !on ? obm::left_disabled : back_down ? obm::left_pressed : obm::left, r.x, r.y);
            look::bitmap(c, t, !on ? obm::right_disabled : forward_down ? obm::right_pressed : obm::right,
                         r.right() - thickness, r.y);
        }
        // The thumb, when the bar has room for three of its squares
        const int length = vertical ? r.h : r.w;
        if (!on || length < 3 * thickness || v.thumb.w <= 0 || v.thumb.h <= 0) {
            return;
        }
        raised_box(c, t, pixels(v.thumb));
    }

    void scrollbar_look::corner(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::resolved_theme&) const {
        look::fill(c, pixels(bounds), m_theme->color(res::sys_color::btn_face));
    }

    void paint_scrollbar(const nkx::canvas& c, const look::theme& t, const nkx::ui::scrollbar_state& state, irect r) {
        scrollbar_look(t).paint(c, state.view(r.nk(), scroll_metrics), {});
    }
}
