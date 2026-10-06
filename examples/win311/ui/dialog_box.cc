/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates
 */

#include "ui/dialog_box.hh"

#include "look/paint.hh"

#include <algorithm>
#include <cmath>

namespace win311::ui {
    namespace {
        // Window and control styles
        constexpr std::uint32_t ws_visible = 0x10000000;
        constexpr std::uint32_t ws_disabled = 0x08000000;
        constexpr std::uint32_t ws_tabstop = 0x00010000;
        constexpr std::uint32_t lbs_multicolumn = 0x0200;
        constexpr std::uint32_t lbs_nointegralheight = 0x0100;
        constexpr int icon_column = 42; ///< an icon list's column (not measured)
        constexpr std::uint32_t ss_noprefix = 0x80;

        /// MulDiv: v * num / den, rounded to the nearest
        [[nodiscard]] int mul_div(int v, int num, int den) {
            return static_cast<int>(std::lround(static_cast<double>(v) * num / den));
        }

        /// `&` shown as such (a static with SS_NOPREFIX)
        [[nodiscard]] std::string literal_ampersands(std::string_view s) {
            std::string out;
            for (const char ch : s) {
                out.push_back(ch);
                if (ch == '&') {
                    out.push_back('&');
                }
            }
            return out;
        }
    }

    dialog_box::dialog_box(res::dialog_template tmpl, std::string name, bool in_pixels)
        : m_template(std::move(tmpl)),
          m_name(std::move(name)),
          m_caption(m_template.caption),
          m_in_pixels(in_pixels) {
        for (const res::dialog_control& c : m_template.controls) {
            m_controls.push_back({.text = c.text, .checked = false, .hidden = false, .icon = nullptr, .items = {},
                                  .selected = 0, .icons = {},
                                  .bar = nkx::ui::scrollbar_state(nkx::ui::scroll_axis::horizontal), .rows = {},
                                  .vbar = nkx::ui::scrollbar_state(nkx::ui::scroll_axis::vertical)});
        }
    }

    std::string& dialog_box::text(std::uint16_t id) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                return m_controls[i].text;
            }
        }
        static std::string none;
        none.clear();
        return none;
    }

    void dialog_box::set_text(std::uint16_t id, const std::string& text) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].text = text;
            }
        }
    }

    bool& dialog_box::checked(std::uint16_t id) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                return m_controls[i].checked;
            }
        }
        static bool none = false;
        return none;
    }

    void dialog_box::set_items(std::uint16_t id, std::vector<std::string> items) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].items = std::move(items);
                return;
            }
        }
    }

    void dialog_box::set_icons(std::uint16_t id, std::vector<const nkx::sdlpp::texture*> icons) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].icons = std::move(icons);
                m_controls[i].bar.set_position(0);
                return;
            }
        }
    }

    void dialog_box::set_rows(std::uint16_t id, std::vector<list_row> rows) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].rows = std::move(rows);
                m_controls[i].vbar.set_position(0);
                return;
            }
        }
    }

    int& dialog_box::selected(std::uint16_t id) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                return m_controls[i].selected;
            }
        }
        static int none = -1;
        none = -1;
        return none;
    }

    void dialog_box::set_icon(std::uint16_t id, const nkx::sdlpp::texture* icon) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].icon = icon;
            }
        }
    }

    void dialog_box::set_hidden(std::uint16_t id, bool hidden) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                m_controls[i].hidden = hidden;
            }
        }
    }

    irect dialog_box::to_pixels(int x, int y, int w, int h) const {
        if (m_in_pixels) {
            return {x, y, w, h};
        }
        return {mul_div(x, m_base_x, 4), mul_div(y, m_base_y, 8), mul_div(w, m_base_x, 4), mul_div(h, m_base_y, 8)};
    }

    void dialog_box::open(const look::theme& t, std::optional<wm::ipoint> owner_client) {
        // The dialog font's base units (USER: the 52 letters' average width, and the height)
        const nkx::sdlpp::font& font = m_template.font_name.empty() ? t.system_font() : t.dialog_font();
        m_base_x = look::average_char_width(font);
        m_base_y = static_cast<int>(font.height());
        const irect size = to_pixels(0, 0, m_template.width, m_template.height);
        m_client_w = size.w;
        m_client_h = size.h;
        const int outer_w = m_client_w + 10;
        const int outer_h = m_client_h + 29;
        m_at = {(look::screen_width - outer_w) / 2, (look::screen_height - outer_h) / 2};
        if (owner_client && (m_template.x != 0 || m_template.y != 0) && !m_in_pixels) {
            // CreateDialog: the template's position, in dialog units from the owner's client area
            const irect at = to_pixels(m_template.x, m_template.y, 0, 0);
            m_at = {std::clamp(owner_client->x + at.x, 0, std::max(0, look::screen_width - outer_w)),
                    std::clamp(owner_client->y + at.y, 0, std::max(0, look::screen_height - outer_h))};
        }
        m_open = true;
    }

    void dialog_box::hotkey(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, std::string& text) {
        // Program Manager's shortcut key field: a text field's look; focused, Ctrl+Alt+key (or Ctrl+Shift+key)
        // sets it, Backspace clears it ("None")
        nk_context* ctx = ui.native();
        struct nk_rect b{};
        (void)nk_widget(&b, ctx);
        const nkx::ui::focus_result f =
            nkx::ui::focusable(ui, nkx::ui::focus_id(m_name + ".hotkey." + std::to_string(id)), b,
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
                    if ((ch > '9' && ch < 'A') || !nkx::ui::take_key(ui, key::character, mods, ch)) {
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

    bool dialog_box::list_box(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, control_state& state,
                              bool integral) {
        nk_context* ctx = ui.native();
        struct nk_rect b{};
        (void)nk_widget(&b, ctx);
        irect r{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
        const nkx::ui::focus_result f =
            nkx::ui::focusable(ui, nkx::ui::focus_id(m_name + ".list." + std::to_string(id)), b,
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
        const struct nk_vec2 p = in.mouse_position();
        (void)state.vbar.update(bar.nk(), wm::scroll_metrics, p, in.pressed(nkx::mouse_button::left),
                               in.down(nkx::mouse_button::left), wm::scroll_options);
        if (area.contains(p) && in.wheel().y != 0) {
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
        if (area.contains(p) && count > 0) {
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

    bool dialog_box::icon_list(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, control_state& state) {
        nk_context* ctx = ui.native();
        struct nk_rect b{};
        (void)nk_widget(&b, ctx);
        const irect r{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
        const nkx::ui::focus_result f =
            nkx::ui::focusable(ui, nkx::ui::focus_id(m_name + ".icons." + std::to_string(id)), b,
                               {.mnemonic = 0, .action = nkx::ui::mnemonic_action::focus, .takes_text = false,
                                .tab_stop = true, .push_button = false});
        const int count = static_cast<int>(state.icons.size());
        // Inside the border: the icons' row, the scroll bar under it
        const irect area{r.x + 1, r.y + 1, r.w - 2, r.h - 2 - wm::scrollbar_look::thickness + 1};
        const irect bar{r.x, r.bottom() - wm::scrollbar_look::thickness, r.w, wm::scrollbar_look::thickness};
        const int visible = std::max(1, area.w / icon_column);
        state.bar.set_range(0, std::max(0, count - visible), visible, 1);
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        (void)state.bar.update(bar.nk(), wm::scroll_metrics, p, in.pressed(nkx::mouse_button::left),
                               in.down(nkx::mouse_button::left), wm::scroll_options);
        const auto show = [&](int i) {
            if (i < state.bar.position()) {
                state.bar.set_position(i);
            } else if (i >= state.bar.position() + visible) {
                state.bar.set_position(i - visible + 1);
            }
        };
        bool chosen = false;
        if (area.contains(p) && count > 0) {
            const int i = state.bar.position() + (static_cast<int>(p.x) - area.x) / icon_column;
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
            for (int i = state.bar.position(); i < count && i < state.bar.position() + visible + 1; ++i) {
                const irect cell{area.x + (i - state.bar.position()) * icon_column, area.y, icon_column, area.h};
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
        wm::paint_scrollbar(c, t, state.bar, bar);
        return chosen;
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const look::theme& t) {
        if (!m_open) {
            return std::nullopt;
        }
        using res::sys_color;
        nk_context* ctx = ui.native();
        const wm::dialog_layout opened = wm::layout_dialog(wm::dialog_client_at(m_at.x, m_at.y, m_client_w, m_client_h));
        std::optional<std::uint16_t> result;
        bool open = true;
        // The toolkit runs the frame: wm::window_look paints it, the caption drags an outline, the system menu has
        // Move and Close, Alt+F4 closes
        const nkx::ui::modal_options options{.size = nk_vec2(static_cast<float>(opened.outer.w),
                                                             static_cast<float>(opened.outer.h)),
                                             .title = m_caption,
                                             .closable = true,
                                             .movable = true,
                                             .system_box = true,
                                             .move = nkx::ui::move_mode::outline,
                                             .position = nk_vec2(static_cast<float>(opened.outer.x),
                                                                 static_cast<float>(opened.outer.y))};
        nkx_ui_dialog(ui, open, m_name, options) {
            const nkx::canvas c(ui.ref());
            // The controls, at their template rectangles (relative to the client area)
            // A template without a font is in the system font (message boxes); else Helv 8 (bold)
            const nkx::sdlpp::font& font = m_template.font_name.empty() ? t.system_font() : t.dialog_font();
            nkx_font_scope(ui, font.native()) {
                std::uint16_t default_id = id_ok;
                for (const res::dialog_control& ctl : m_template.controls) {
                    if (ctl.kind == res::control_kind::button && (ctl.style & 0x0F) == 1) {
                        default_id = ctl.id;
                    }
                }
                // The window's content starts at the client area
                nk_layout_space_begin(ctx, NK_STATIC, static_cast<float>(m_client_h),
                                      static_cast<int>(m_template.controls.size()));
                for (std::size_t index = 0; index < m_template.controls.size(); ++index) {
                    const res::dialog_control& ctl = m_template.controls[index];
                    control_state& state = m_controls[index];
                    if ((ctl.style & ws_visible) == 0 || ctl.x < 0 || ctl.y < 0 || state.hidden) {
                        continue;
                    }
                    const irect r = to_pixels(ctl.x, ctl.y, ctl.width, ctl.height);
                    nk_layout_space_push(ctx, r.nk());
                    const bool disabled = (ctl.style & ws_disabled) != 0;
                    const bool tab_stop = (ctl.style & ws_tabstop) != 0;
                    std::string& text = state.text;
                    switch (ctl.kind) {
                        case res::control_kind::static_text: {
                            const std::uint32_t type = ctl.style & 0x1F;
                            struct nk_rect b{};
                            if (type == 3) { // SS_ICON
                                (void)nk_widget(&b, ctx);
                                if (state.icon != nullptr) {
                                    c.image(nk_rect(b.x, b.y, 32, 32), state.icon->image());
                                }
                            } else if (type >= 4 && type <= 9) { // the rectangles and frames
                                (void)nk_widget(&b, ctx);
                                const struct nk_color color = t.color(type == 4 || type == 7   ? sys_color::window_frame
                                                                      : type == 5 || type == 8 ? sys_color::background
                                                                                               : sys_color::window);
                                if (type <= 6) {
                                    look::fill(c, {static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w),
                                                   static_cast<int>(b.h)}, color);
                                } else {
                                    look::outline(c, {static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w),
                                                      static_cast<int>(b.h)}, color);
                                }
                            } else {
                                const nk_flags align = type == 1 ? NK_TEXT_CENTERED : type == 2 ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
                                const bool wrap = type != 0x0B && type != 0x0C; // SS_SIMPLE, SS_LEFTNOWORDWRAP
                                nkx::ui::label(ui, (ctl.style & ss_noprefix) != 0 ? literal_ampersands(text) : text,
                                               {.wrap = wrap, .align = align});
                            }
                            break;
                        }
                        case res::control_kind::button: {
                            const std::uint32_t type = ctl.style & 0x0F;
                            if (type == 0 || type == 1) {
                                if (nkx::ui::button(ui, text,
                                                    {.is_default = type == 1, .disabled = disabled, .tab_stop = tab_stop})) {
                                    result = ctl.id;
                                }
                            } else if (type == 2 || type == 3 || type == 5 || type == 6) {
                                (void)nkx::ui::checkbox(ui, text, state.checked,
                                                        {.is_default = false, .disabled = false, .tab_stop = tab_stop});
                            } else if (type == 4 || type == 9) {
                                (void)nkx::ui::radio(ui, text, m_radio, ctl.id,
                                                     {.is_default = false, .disabled = false, .tab_stop = tab_stop});
                            } else { // a group box: its frame, its title over the frame's top (not measured)
                                struct nk_rect b{};
                                (void)nk_widget(&b, ctx);
                                const int half = static_cast<int>(font.height()) / 2;
                                look::outline(c, {static_cast<int>(b.x), static_cast<int>(b.y) + half,
                                                  static_cast<int>(b.w), static_cast<int>(b.h) - half},
                                              t.color(sys_color::window_frame));
                                if (!text.empty()) {
                                    const int tx = static_cast<int>(b.x) + m_base_x;
                                    const int tw = look::text_width(font, text);
                                    look::fill(c, {tx, static_cast<int>(b.y), tw, static_cast<int>(font.height())},
                                               t.color(sys_color::window));
                                    look::text(c, font, text, tx, static_cast<int>(b.y),
                                               t.color(sys_color::window_text));
                                }
                            }
                            break;
                        }
                        case res::control_kind::edit:
                            (void)nkx::ui::edit(ui, m_name + ".edit." + std::to_string(ctl.id), text);
                            break;
                        case res::control_kind::combo_box: {
                            // The template's height counts the drop-down list: the rows below the box
                            const nkx::ui::control_painter& painter = ui.current_control_painter();
                            const float row = painter.drop_row_height(&font.native());
                            const int rows = static_cast<int>((static_cast<float>(r.h) -
                                                               painter.combo_height(&font.native())) / row);
                            (void)nkx::ui::combo_box(ui, m_name + ".combo." + std::to_string(ctl.id), state.items,
                                                     state.selected, {.visible_rows = std::max(1, rows),
                                                                      .tab_stop = (ctl.style & ws_tabstop) != 0});
                            break;
                        }
                        case res::control_kind::list_box:
                            if ((ctl.style & lbs_multicolumn) != 0) {
                                if (icon_list(ui, t, ctl.id, state)) {
                                    result = id_ok; // a double click chooses
                                }
                            } else if (list_box(ui, t, ctl.id, state, (ctl.style & lbs_nointegralheight) == 0)) {
                                result = ctl.id; // a double click, or Enter: the list box's
                            }
                            break;
                        case res::control_kind::custom:
                            if (ctl.class_name == "pmhotkey") {
                                hotkey(ui, t, ctl.id, text);
                                break;
                            }
                            [[fallthrough]];
                        default: { // list boxes, combo boxes, other custom controls: placeholders for now
                            struct nk_rect b{};
                            (void)nk_widget(&b, ctx);
                            const irect p{static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w),
                                          static_cast<int>(b.h)};
                            look::fill(c, p, t.color(sys_color::window));
                            look::outline(c, p, t.color(sys_color::window_frame));
                            break;
                        }
                    }
                }
                nk_layout_space_end(ctx);
                if (!result && nkx::ui::dialog_enter(ui)) {
                    result = default_id;
                }
                if (!result && nkx::ui::dialog_escape(ui)) {
                    result = id_cancel;
                }
            }
        }
        if (!open) {
            result = id_cancel;
        }
        return result;
    }
}
