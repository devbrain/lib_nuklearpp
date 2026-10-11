/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates
 */

#include "wincommon/ui/dialog_box.hh"

#include <algorithm>
#include <cmath>

namespace wincommon::ui {
    using res::control_kind;
    using res::dialog_control;

    namespace {
        // Window, dialog and control styles
        constexpr std::uint32_t ws_visible = 0x10000000;
        constexpr std::uint32_t ws_disabled = 0x08000000;
        constexpr std::uint32_t ws_tabstop = 0x00010000;
        constexpr std::uint32_t ds_center = 0x0800;
        constexpr std::uint32_t ss_noprefix = 0x80;

        /// MulDiv: v * num / den, rounded to the nearest
        [[nodiscard]] int mul_div(int v, int num, int den) {
            return static_cast<int>(std::lround(static_cast<double>(v) * num / den));
        }
    }

    dialog_look::~dialog_look() = default;

    control_outcome dialog_look::control(nkx::ui::context&, std::string_view, const res::dialog_control&,
                                         control_state&, irect) const {
        return {};
    }

    dialog_box::dialog_box(res::dialog_template tmpl, std::string name, const dialog_options& options)
        : m_template(std::move(tmpl)),
          m_name(std::move(name)),
          m_caption(m_template.caption),
          m_options(options) {
        m_controls.resize(m_template.controls.size());
        for (std::size_t i = 0; i < m_controls.size(); ++i) {
            m_controls[i].text = m_template.controls[i].text;
            m_controls[i].selected = options.initial_selection;
        }
    }

    control_state* dialog_box::find(std::uint16_t id) {
        for (std::size_t i = 0; i < m_template.controls.size(); ++i) {
            if (m_template.controls[i].id == id) {
                return &m_controls[i];
            }
        }
        return nullptr;
    }

    std::string& dialog_box::text(std::uint16_t id) {
        if (control_state* s = find(id)) {
            return s->text;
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
        if (control_state* s = find(id)) {
            return s->checked;
        }
        static bool none = false;
        none = false;
        return none;
    }

    void dialog_box::set_items(std::uint16_t id, std::vector<std::string> items) {
        if (control_state* s = find(id)) {
            s->items = std::move(items);
        }
    }

    int& dialog_box::selected(std::uint16_t id) {
        if (control_state* s = find(id)) {
            return s->selected;
        }
        static int none = -1;
        none = -1;
        return none;
    }

    void dialog_box::set_rows(std::uint16_t id, std::vector<list_row> rows) {
        if (control_state* s = find(id)) {
            s->rows = std::move(rows);
            s->vbar.set_position(0);
        }
    }

    void dialog_box::set_icons(std::uint16_t id, std::vector<const nkx::sdlpp::texture*> icons) {
        if (control_state* s = find(id)) {
            s->icons = std::move(icons);
            s->hbar.set_position(0);
        }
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
        if (m_options.in_pixels) {
            return {x, y, w, h};
        }
        return {mul_div(x, m_base_x, 4), mul_div(y, m_base_y, 8), mul_div(w, m_base_x, 4), mul_div(h, m_base_y, 8)};
    }

    void dialog_box::move_to(int x, int y) noexcept {
        m_bounds.x = x;
        m_bounds.y = y;
    }

    void dialog_box::open(const dialog_look& look, std::optional<irect> owner) {
        // The base units: the dialog font's average character width (USER's) and its height
        const nkx::sdlpp::font& font = look.font(m_template);
        m_base_x = look::average_char_width(font);
        m_base_y = static_cast<int>(font.height());
        const irect size = to_pixels(0, 0, m_template.width, m_template.height);
        m_client_w = size.w;
        m_client_h = size.h;
        const nkx::size frame = look.frame_size();
        const int outer_w = m_client_w + static_cast<int>(frame.w);
        const int outer_h = m_client_h + static_cast<int>(frame.h);
        const irect screen = look.screen();
        m_bounds = {screen.x + (screen.w - outer_w) / 2, screen.y + (screen.h - outer_h) / 2, outer_w, outer_h};
        const bool centered = (m_template.style & ds_center) != 0 || (m_template.x == 0 && m_template.y == 0) ||
                              m_options.in_pixels || !owner;
        if (!centered) {
            // CreateDialog: the template's position, in dialog units from the owner's client area
            const irect at = to_pixels(m_template.x, m_template.y, 0, 0);
            m_bounds.x = std::clamp(owner->x + at.x, screen.x, std::max(screen.x, screen.right() - outer_w));
            m_bounds.y = std::clamp(owner->y + at.y, screen.y, std::max(screen.y, screen.bottom() - outer_h));
        }
        m_open = true;
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const dialog_look& look) {
        if (!m_open) {
            return std::nullopt;
        }
        std::optional<std::uint16_t> result;
        bool open = true;
        // The toolkit runs the frame (the look's window painter draws it): the caption drags an outline, the close
        // button and the system menu's Close cancel
        const nkx::ui::modal_options options{.size = nkx::size(m_bounds.w, m_bounds.h),
                                             .title = m_caption,
                                             .closable = true,
                                             .movable = true,
                                             .system_box = look.system_box(),
                                             .move = nkx::ui::move_mode::outline,
                                             .position = nkx::point(m_bounds.x,
                                                                 m_bounds.y)};
        nkx_ui_dialog(ui, m_name, open, options) {
            const nkx::canvas c(ui.ref());
            const nkx::sdlpp::font& font = look.font(m_template);
            nkx_font_scope(ui, font.native()) {
                // The default button (BS_DEFPUSHBUTTON): Enter presses it, unless it is disabled
                std::optional<std::uint16_t> default_id = id_ok;
                for (const dialog_control& ctl : m_template.controls) {
                    if (ctl.kind == control_kind::button && (ctl.style & 0x0F) == 1) {
                        default_id = (ctl.style & ws_disabled) != 0 ? std::nullopt : std::optional(ctl.id);
                    }
                }
                // The controls, at their template rectangles relative to the client area (a look's own control
                // may take two slots)
                nkx::space controls(ui, static_cast<float>(m_client_h));
                for (std::size_t index = 0; index < m_template.controls.size(); ++index) {
                    const dialog_control& ctl = m_template.controls[index];
                    control_state& state = m_controls[index];
                    if ((ctl.style & ws_visible) == 0 || ctl.x < 0 || ctl.y < 0 || state.hidden) {
                        continue;
                    }
                    const irect r = to_pixels(ctl.x, ctl.y, ctl.width, ctl.height);
                    // WS_DISABLED: the control takes no mouse, keys or focus, and is drawn grayed (all kinds, the
                    // look's own too)
                    const nkx::disabled grayed(ui, (ctl.style & ws_disabled) != 0);
                    if (const control_outcome own = look.control(ui, m_name, ctl, state, r); own.handled) {
                        if (own.result) {
                            result = own.result;
                        }
                        continue;
                    }
                    nkx::place(ui, r);
                    const bool disabled = (ctl.style & ws_disabled) != 0;
                    const bool tab_stop = (ctl.style & ws_tabstop) != 0;
                    std::string& text = state.text;
                    struct nk_rect b{};
                    switch (ctl.kind) {
                        case control_kind::static_text: {
                            const std::uint32_t type = ctl.style & 0x1F;
                            if (type == 3) { // SS_ICON
                                b = nkx::cell(ui).bounds;
                                if (state.icon != nullptr) {
                                    c.image(nkx::rect(b.x, b.y, 32, 32), state.icon->image());
                                }
                            } else if (type >= 0x10 && type <= 0x12) { // SS_ETCHEDHORZ, VERT, FRAME
                                b = nkx::cell(ui).bounds;
                                irect e = nkx::rect(b).to<irect>();
                                if (type == 0x10) {
                                    e.h = 2;
                                } else if (type == 0x11) {
                                    e.w = 2;
                                }
                                look.etched(c, e);
                            } else if (type >= 4 && type <= 9) { // black, gray, white: rectangles (4-6), frames (7-9)
                                b = nkx::cell(ui).bounds;
                                const struct nk_color color = look.static_color(static_cast<int>((type - 4) % 3));
                                if (type <= 6) {
                                    look::fill(c, nkx::rect(b).to<irect>(), color);
                                } else {
                                    look::outline(c, nkx::rect(b).to<irect>(), color);
                                }
                            } else {
                                const nkx::align align = type == 1   ? nkx::align::center
                                                         : type == 2 ? nkx::align::right
                                                                     : nkx::align::left;
                                const bool wrap = type != 0x0B && type != 0x0C; // SS_SIMPLE, SS_LEFTNOWORDWRAP
                                // (a static control's id is often IDC_STATIC, -1, for all of them: its place in the
                                // template is its identity, its `&` letter's focus target)
                                nkx::ui::label(ui, (ctl.style & ss_noprefix) != 0 ? nkx::ui::escape_mnemonics(text) /* SS_NOPREFIX */ : text,
                                               {.wrap = wrap, .align = align,
                                                .identity = nkx::id("##static." + std::to_string(index))});
                            }
                            break;
                        }
                        case control_kind::button: {
                            const std::uint32_t type = ctl.style & 0x0F;
                            if (type == 0 || type == 1) {
                                if (nkx::ui::button(ui, text, {.is_default = type == 1, .disabled = disabled,
                                                               .tab_stop = tab_stop, .identity = {}})) {
                                    result = ctl.id;
                                }
                            } else if (type == 2 || type == 3 || type == 5 || type == 6) {
                                nkx::ui::checkbox(ui, text, state.checked,
                                                        {.disabled = disabled, .tab_stop = tab_stop, .identity = {}});
                            } else if (type == 4 || type == 9) {
                                nkx::ui::radio(ui, text, m_radio, ctl.id,
                                                     {.disabled = disabled, .tab_stop = tab_stop, .identity = {}});
                            } else if (type == 0x0B) { // BS_OWNERDRAW: its owner draws it; nothing here
                                b = nkx::cell(ui).bounds;
                            } else { // a group box
                                b = nkx::cell(ui).bounds;
                                look.group_box(c, nkx::rect(b).to<irect>(), text, font, m_base_x);
                            }
                            break;
                        }
                        case control_kind::edit:
                            nkx::ui::edit(ui, ctl.id, text); // (the control's id: unique in its dialog's window)
                            break;
                        case control_kind::combo_box: {
                            // The template's height counts the drop-down list: the rows below the box
                            const nkx::ui::control_painter& painter = ui.current_control_painter();
                            const float row = painter.drop_row_height(font);
                            const int rows = static_cast<int>((static_cast<float>(r.h) -
                                                               painter.combo_height(font)) / row);
                            const nkx::id combo = ctl.id;
                            if ((ctl.style & 3) == 2) { // CBS_DROPDOWN: a text field with the list (its history)
                                nkx::ui::edit_combo(ui, combo, text, state.items,
                                                          {.tab_stop = tab_stop, .visible_rows = std::max(1, rows)});
                            } else {
                                nkx::ui::combo_box(ui, combo, state.selected, state.items,
                                                         {.tab_stop = tab_stop, .visible_rows = std::max(1, rows)});
                            }
                            break;
                        }
                        default: // list boxes, custom controls the look hasn't: placeholders
                            b = nkx::cell(ui).bounds;
                            look.placeholder(c, nkx::rect(b).to<irect>());
                            break;
                    }
                }
                if (!result && default_id && nkx::ui::dialog_enter(ui)) {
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
