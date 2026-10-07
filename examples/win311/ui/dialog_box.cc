/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates, as Windows 3.1 shows them
 */

#include "ui/dialog_box.hh"

#include "look/paint.hh"
#include "wm/scrollbar.hh"

#include <algorithm>

namespace win311::ui {
    using res::sys_color;
    using wincommon::ui::control_outcome;
    using wincommon::ui::control_state;

    namespace {
        constexpr std::uint32_t lbs_multicolumn = 0x0200;
        constexpr std::uint32_t lbs_nointegralheight = 0x0100;
        constexpr int icon_column = 42; ///< an icon list's column (not measured)

        /// Program Manager's shortcut key field: a text field's look; focused, Ctrl+Alt+key (or Ctrl+Shift+key)
        /// sets it, Backspace clears it ("None")
        void hotkey(nkx::ui::context& ui, const look::theme& t, const std::string& name, std::uint16_t id,
                    std::string& text) {
            nk_context* ctx = ui.native();
            struct nk_rect b{};
            (void)nk_widget(&b, ctx);
            const nkx::ui::focus_result f =
                nkx::ui::focusable(ui, nkx::ui::focus_id(ui, name + ".hotkey." + std::to_string(id)), b,
                                   {.mnemonic = 0, .action = nkx::ui::mnemonic_action::focus, .takes_text = true,
                                    .tab_stop = true, .push_button = false});
            if (f.focused) {
                using nkx::ui::key;
                if (nkx::ui::take_key(ui, key::backspace)) {
                    text = "None";
                }
                for (const nkx::ui::modifiers mods : {nkx::ui::modifiers{.shift = false, .ctrl = true, .alt = true},
                                                      nkx::ui::modifiers{.shift = true, .ctrl = true, .alt = false}}) {
                    for (char ch = '0'; ch <= 'Z'; ++ch) {
                        if ((ch > '9' && ch < 'A') || !nkx::ui::take_key(ui, key::character, mods, static_cast<char32_t>(ch))) {
                            continue;
                        }
                        text = std::string(mods.alt ? "Ctrl + Alt + " : "Ctrl + Shift + ") + ch;
                    }
                }
            }
            const nkx::canvas c(ui.ref());
            const irect r{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
            look::fill(c, r, t.color(res::sys_color::window));
            look::outline(c, r, t.color(res::sys_color::window_frame));
            const nkx::sdlpp::font& font = t.dialog_font();
            const auto clip = c.clip(r.inset(1).nk());
            look::text(c, font, text, r.x + 2, r.y + (r.h - static_cast<int>(font.height())) / 2 - 1,
                       t.color(res::sys_color::window_text));
        }

        /// A list box: rows (an icon, an indent), the vertical scroll bar; true on a double click or Enter.
        /// `integral`: shrunk to whole rows (no LBS_NOINTEGRALHEIGHT), as Windows does
        bool list_box(nkx::ui::context& ui, const look::theme& t, const std::string& name, std::uint16_t id,
                      control_state& state, bool integral) {
            nk_context* ctx = ui.native();
            struct nk_rect b{};
            (void)nk_widget(&b, ctx);
            irect r{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
            const nkx::ui::focus_result f =
                nkx::ui::focusable(ui, nkx::ui::focus_id(ui, name + ".list." + std::to_string(id)), b,
                                   {.mnemonic = 0, .action = nkx::ui::mnemonic_action::focus, .takes_text = false,
                                    .tab_stop = true, .push_button = false});
            const nkx::sdlpp::font& font = t.dialog_font();
            const bool icons = std::ranges::any_of(state.rows, [](const list_row& row) { return row.icon != nullptr; });
            // Measured on COMMDLG's lists: rows the font's height (16 with folder bitmaps) from inside the border; the
            // scroll bar, always there (LBS_DISABLENOSCROLL), over the right border
            const int rh = icons ? 16 : static_cast<int>(font.height());
            if (integral) {
                r.h = std::max(1, (r.h - 2) / rh) * rh + 2; // whole rows (VGA: COMMDLG's files list, 111 -> 106)
            }
            const irect bar{r.right() - wm::scrollbar_look::thickness, r.y, wm::scrollbar_look::thickness, r.h};
            const irect area{r.x + 1, r.y + 1, bar.x - r.x - 1, r.h - 2};
            const int count = static_cast<int>(state.rows.size());
            const int visible = std::max(1, area.h / rh);
            state.vbar.set_range(0, std::max(0, count - visible), visible, 1);
            const auto in = nkx::input(ui);
            const bool off = ui.native()->current->widgets_disabled != 0; // WS_DISABLED: no clicks
            const struct nk_vec2 p = in.mouse_position();
            (void)state.vbar.update(bar.nk(), wm::scroll_metrics, p,
                                   !off && in.pressed(nkx::mouse_button::left),
                                   in.down(nkx::mouse_button::left), wm::scroll_options);
            if (!off && area.contains(p) && in.wheel().y != 0) {
                state.vbar.scroll_lines(-static_cast<int>(in.wheel().y) * 3);
            }
            const auto show = [&](int i) {
                if (i < state.vbar.position()) {
                    state.vbar.set_position(i);
                } else if (i >= state.vbar.position() + visible) {
                    state.vbar.set_position(i - visible + 1);
                }
            };
            bool chosen = false;
            if (!off && area.contains(p) && count > 0) {
                const int i = state.vbar.position() + (static_cast<int>(p.y) - area.y) / rh;
                if (i < count && in.pressed(nkx::mouse_button::left)) {
                    state.selected = i;
                }
                if (i < count && in.pressed(nkx::mouse_button::double_click)) {
                    state.selected = i;
                    chosen = true;
                }
            }
            if (f.focused && count > 0) {
                using nkx::ui::key;
                int s = state.selected;
                if (nkx::ui::take_key(ui, key::up)) s -= 1;
                if (nkx::ui::take_key(ui, key::down)) s += 1;
                if (nkx::ui::take_key(ui, key::page_up)) s -= visible;
                if (nkx::ui::take_key(ui, key::page_down)) s += visible;
                if (nkx::ui::take_key(ui, key::home)) s = 0;
                if (nkx::ui::take_key(ui, key::end)) s = count - 1;
                if (s != state.selected) {
                    state.selected = std::max(0, std::min(count - 1, s));
                    show(state.selected);
                }
                if (nkx::ui::take_key(ui, key::enter)) {
                    chosen = true;
                }
            }

            const nkx::canvas c(ui.ref());
            look::fill(c, r, t.color(res::sys_color::window));
            look::outline(c, r, t.color(res::sys_color::window_frame));
            {
                const auto clip = c.clip(area.nk());
                const int fh = static_cast<int>(font.height());
                for (int i = state.vbar.position(); i < count && i <= state.vbar.position() + visible; ++i) {
                    const list_row& row = state.rows[static_cast<std::size_t>(i)];
                    const irect line{area.x, area.y + (i - state.vbar.position()) * rh, area.w, rh};
                    int x = line.x + 4 + row.indent; // VGA: COMMDLG's directories, 4 pixels in
                    if (row.icon != nullptr) {
                        c.image(nk_rect(static_cast<float>(x), static_cast<float>(line.y), 16, 16), row.icon->image());
                        x += 16 + 4;
                    }
                    // A list with icons (COMMDLG's directories) shows its selection only while it has the focus
                    const bool lit = i == state.selected && (!icons || f.focused);
                    const int tw = look::text_width(font, row.text);
                    // Selected: the whole row, or (with icons) the text, in the highlight colors (not measured)
                    if (lit) {
                        look::fill(c, icons ? irect{x - 1, line.y, tw + 3, rh} : line, t.color(res::sys_color::highlight));
                    }
                    look::text(c, font, row.text, icons ? x : line.x + 4, line.y + (rh - fh) / 2,
                               t.color(lit ? res::sys_color::highlight_text : res::sys_color::window_text));
                    if (lit && f.focused) {
                        look::focus_rect(c, icons ? irect{x - 1, line.y, tw + 3, rh} : line,
                                         look::inverse(t.color(res::sys_color::highlight)));
                    }
                }
            }
            wm::paint_scrollbar(c, t, state.vbar, bar);
            return chosen;
        }

        /// A multicolumn owner-drawn list box of icons, one row, a horizontal scroll bar; true on a double click
        bool icon_list(nkx::ui::context& ui, const look::theme& t, const std::string& name, std::uint16_t id,
                       control_state& state) {
            nk_context* ctx = ui.native();
            struct nk_rect b{};
            (void)nk_widget(&b, ctx);
            const irect r{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
            const nkx::ui::focus_result f =
                nkx::ui::focusable(ui, nkx::ui::focus_id(ui, name + ".icons." + std::to_string(id)), b,
                                   {.mnemonic = 0, .action = nkx::ui::mnemonic_action::focus, .takes_text = false,
                                    .tab_stop = true, .push_button = false});
            const int count = static_cast<int>(state.icons.size());
            // Inside the border: the icons' row, the scroll bar under it
            const irect area{r.x + 1, r.y + 1, r.w - 2, r.h - 2 - wm::scrollbar_look::thickness + 1};
            const irect bar{r.x, r.bottom() - wm::scrollbar_look::thickness, r.w, wm::scrollbar_look::thickness};
            const int visible = std::max(1, area.w / icon_column);
            state.hbar.set_range(0, std::max(0, count - visible), visible, 1);
            const auto in = nkx::input(ui);
            const bool off = ui.native()->current->widgets_disabled != 0; // WS_DISABLED: no clicks
            const struct nk_vec2 p = in.mouse_position();
            (void)state.hbar.update(bar.nk(), wm::scroll_metrics, p,
                                   !off && in.pressed(nkx::mouse_button::left),
                                   in.down(nkx::mouse_button::left), wm::scroll_options);
            const auto show = [&](int i) {
                if (i < state.hbar.position()) {
                    state.hbar.set_position(i);
                } else if (i >= state.hbar.position() + visible) {
                    state.hbar.set_position(i - visible + 1);
                }
            };
            bool chosen = false;
            if (!off && area.contains(p) && count > 0) {
                const int i = state.hbar.position() + (static_cast<int>(p.x) - area.x) / icon_column;
                if (i < count && in.pressed(nkx::mouse_button::left)) {
                    state.selected = i;
                }
                if (i < count && in.pressed(nkx::mouse_button::double_click)) {
                    state.selected = i;
                    chosen = true;
                }
            }
            if (f.focused && count > 0) {
                using nkx::ui::key;
                int s = state.selected;
                if (nkx::ui::take_key(ui, key::left) || nkx::ui::take_key(ui, key::up)) s -= 1;
                if (nkx::ui::take_key(ui, key::right) || nkx::ui::take_key(ui, key::down)) s += 1;
                if (nkx::ui::take_key(ui, key::home)) s = 0;
                if (nkx::ui::take_key(ui, key::end)) s = count - 1;
                if (s != state.selected) {
                    state.selected = std::max(0, std::min(count - 1, s));
                    show(state.selected);
                }
            }

            // A black border, white inside; the selected icon's column in the highlight color, a focus rectangle
            // round it when the list has the focus (not measured)
            const nkx::canvas c(ui.ref());
            look::fill(c, r, t.color(res::sys_color::window));
            look::outline(c, r, t.color(res::sys_color::window_frame));
            {
                const auto clip = c.clip(area.nk());
                for (int i = state.hbar.position(); i < count && i < state.hbar.position() + visible + 1; ++i) {
                    const irect cell{area.x + (i - state.hbar.position()) * icon_column, area.y, icon_column, area.h};
                    if (i == state.selected) {
                        look::fill(c, cell, t.color(res::sys_color::highlight));
                        if (f.focused) {
                            look::focus_rect(c, cell, look::inverse(t.color(res::sys_color::highlight)));
                        }
                    }
                    if (const nkx::sdlpp::texture* icon = state.icons[static_cast<std::size_t>(i)]) {
                        c.image(nk_rect(static_cast<float>(cell.x + (cell.w - 32) / 2),
                                        static_cast<float>(cell.y + (cell.h - 32) / 2), 32, 32),
                                icon->image());
                    }
                }
            }
            wm::paint_scrollbar(c, t, state.hbar, bar);
            return chosen;
        }
    }

    // ------------------------------------------------------------------------------------------------- the look

    const nkx::sdlpp::font& dialog_look::font(const res::dialog_template& tmpl) const {
        // A template without a font is in the system font (message boxes); else Helv 8 (bold)
        return tmpl.font_name.empty() ? m_theme->system_font() : m_theme->dialog_font();
    }

    struct nk_vec2 dialog_look::frame_size() const {
        const wm::dialog_layout l = wm::layout_dialog(wm::dialog_client_at(0, 0, 0, 0));
        return nk_vec2(static_cast<float>(l.outer.w), static_cast<float>(l.outer.h));
    }

    irect dialog_look::screen() const {
        return {0, 0, look::screen_width, look::screen_height};
    }

    struct nk_color dialog_look::static_color(int shade) const {
        return m_theme->color(shade == 0 ? sys_color::window_frame : shade == 1 ? sys_color::background : sys_color::window);
    }

    void dialog_look::etched(const nkx::canvas&, irect) const {
        // Windows 3.1 has no etched statics
    }

    void dialog_look::group_box(const nkx::canvas& c, irect r, std::string_view text, const nkx::sdlpp::font& font,
                                int base_x) const {
        // Its frame, its title over the frame's top (not measured)
        const int half = static_cast<int>(font.height()) / 2;
        look::outline(c, {r.x, r.y + half, r.w, r.h - half}, m_theme->color(sys_color::window_frame));
        if (!text.empty()) {
            const int tx = r.x + base_x;
            look::fill(c, {tx, r.y, look::text_width(font, text), static_cast<int>(font.height())},
                       m_theme->color(sys_color::window));
            look::text(c, font, text, tx, r.y, m_theme->color(sys_color::window_text));
        }
    }

    void dialog_look::placeholder(const nkx::canvas& c, irect r) const {
        look::fill(c, r, m_theme->color(sys_color::window));
        look::outline(c, r, m_theme->color(sys_color::window_frame));
    }

    control_outcome dialog_look::control(nkx::ui::context& ui, std::string_view name, const res::dialog_control& ctl,
                                         control_state& state, irect r) const {
        const bool list = ctl.kind == res::control_kind::list_box;
        const bool hotkey_field = ctl.kind == res::control_kind::custom && ctl.class_name == "pmhotkey";
        if (!list && !hotkey_field) {
            return {};
        }
        nk_layout_space_push(ui.native(), r.nk());
        const std::string dialog(name);
        control_outcome out{.handled = true};
        if (hotkey_field) {
            hotkey(ui, *m_theme, dialog, ctl.id, state.text);
        } else if ((ctl.style & lbs_multicolumn) != 0) {
            if (icon_list(ui, *m_theme, dialog, ctl.id, state)) {
                out.result = id_ok; // a double click chooses
            }
        } else if (list_box(ui, *m_theme, dialog, ctl.id, state, (ctl.style & lbs_nointegralheight) == 0)) {
            out.result = ctl.id; // a double click, or Enter: the list box's
        }
        return out;
    }

    // ------------------------------------------------------------------------------------------------ the dialog

    dialog_box::dialog_box(res::dialog_template tmpl, std::string name, bool in_pixels)
        : wincommon::ui::dialog_box(std::move(tmpl), std::move(name), {.in_pixels = in_pixels, .initial_selection = 0}) {
    }

    void dialog_box::open(const look::theme& t, std::optional<wm::ipoint> owner_client) {
        std::optional<irect> owner;
        if (owner_client) {
            owner = irect{owner_client->x, owner_client->y, 0, 0};
        }
        wincommon::ui::dialog_box::open(dialog_look(t), owner);
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const look::theme& t) {
        return wincommon::ui::dialog_box::run(ui, dialog_look(t));
    }
}
