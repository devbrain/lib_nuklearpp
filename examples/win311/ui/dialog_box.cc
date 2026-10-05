/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates
 */

#include "ui/dialog_box.hh"

#include "look/paint.hh"

#include <nuklearpp/input.hh>

#include <cmath>

namespace win311::ui {
    namespace {
        // Window and control styles
        constexpr std::uint32_t ws_visible = 0x10000000;
        constexpr std::uint32_t ws_disabled = 0x08000000;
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
            m_controls.push_back({c.text, false, false, nullptr});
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

    void dialog_box::open(const look::theme& t) {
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
        m_dragging = false;
        m_open = true;
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const look::theme& t) {
        if (!m_open) {
            return std::nullopt;
        }
        using res::sys_color;
        nk_context* ctx = ui.native();
        const wm::dialog_layout l = wm::layout_dialog(wm::dialog_client_at(m_at.x, m_at.y, m_client_w, m_client_h));
        const std::string sys_title = m_name + ".system";
        std::optional<std::uint16_t> result;
        bool open = true;
        const nkx::ui::modal_options options{.size = nk_vec2(static_cast<float>(l.outer.w), static_cast<float>(l.outer.h)),
                                             .title = {},
                                             .closable = false,
                                             .movable = false,
                                             .chrome = false,
                                             .position = nk_vec2(static_cast<float>(l.outer.x),
                                                                 static_cast<float>(l.outer.y))};
        nkx_ui_dialog(ui, open, m_name, options) {
            const nkx::canvas c(ui.ref());
            wm::paint_dialog_frame(c, t, l, m_caption, true, nkx::ui::is_menu_lit(ui, sys_title));

            // The caption drags it: an outline follows, the dialog moves on release
            const auto in = nkx::input(ui);
            const struct nk_vec2 mouse = in.mouse_position();
            if (in.pressed(nkx::mouse_button::left) && l.title.contains(mouse)) {
                m_dragging = true;
                m_press = mouse;
                m_drag_start = m_at;
                m_outline = m_at;
            }
            if (m_dragging) {
                if (in.down(nkx::mouse_button::left)) {
                    m_outline = {m_drag_start.x + static_cast<int>(mouse.x - m_press.x),
                                 m_drag_start.y + static_cast<int>(mouse.y - m_press.y)};
                } else {
                    m_at = m_outline;
                    m_dragging = false;
                }
            }

            // The system menu: Move (by keyboard, later) and Close
            nkx_ui_menu_at(ui, sys_title, l.sysmenu.nk(),
                           {.group = {},
                            .below = nk_vec2(static_cast<float>(l.sysmenu.x), static_cast<float>(l.caption.bottom() + 1)),
                            .above_y = static_cast<float>(l.sysmenu.y),
                            .opens_on_press = true,
                            .system_box = true}) {
                (void)nkx::ui::menu_item(ui, "&Move", {.grayed = true, .checked = false, .radio = false});
                nkx::ui::menu_separator(ui);
                if (nkx::ui::menu_item(ui, "&Close\tAlt+F4")) {
                    result = id_cancel;
                }
            }
            if (nkx::ui::menu_double_clicked(ui, sys_title) || nkx::ui::shortcut(ui, "Alt+F4")) {
                result = id_cancel;
            }

            // The controls, at their template rectangles (window coordinates: the client area is 5, 24 in)
            // A template without a font is in the system font (message boxes); else Helv 8 (bold)
            const nkx::sdlpp::font& font = m_template.font_name.empty() ? t.system_font() : t.dialog_font();
            nkx_font_scope(ui, font.native()) {
                std::uint16_t default_id = id_ok;
                for (const res::dialog_control& ctl : m_template.controls) {
                    if (ctl.kind == res::control_kind::button && (ctl.style & 0x0F) == 1) {
                        default_id = ctl.id;
                    }
                }
                nk_layout_space_begin(ctx, NK_STATIC, static_cast<float>(l.outer.h),
                                      static_cast<int>(m_template.controls.size()));
                for (std::size_t index = 0; index < m_template.controls.size(); ++index) {
                    const res::dialog_control& ctl = m_template.controls[index];
                    control_state& state = m_controls[index];
                    if ((ctl.style & ws_visible) == 0 || ctl.x < 0 || ctl.y < 0 || state.hidden) {
                        continue;
                    }
                    const irect r = to_pixels(ctl.x, ctl.y, ctl.width, ctl.height).moved(l.client.x - l.outer.x,
                                                                                        l.client.y - l.outer.y);
                    nk_layout_space_push(ctx, r.nk());
                    const bool disabled = (ctl.style & ws_disabled) != 0;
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
                                if (nkx::ui::button(ui, text, {.is_default = type == 1, .disabled = disabled})) {
                                    result = ctl.id;
                                }
                            } else if (type == 2 || type == 3 || type == 5 || type == 6) {
                                (void)nkx::ui::checkbox(ui, text, state.checked);
                            } else if (type == 4 || type == 9) {
                                (void)nkx::ui::radio(ui, text, m_radio, ctl.id);
                            } else { // a group box: its frame and title
                                struct nk_rect b{};
                                (void)nk_widget(&b, ctx);
                                look::outline(c, {static_cast<int>(b.x), static_cast<int>(b.y) + 6, static_cast<int>(b.w),
                                                  static_cast<int>(b.h) - 6}, t.color(sys_color::window_frame));
                            }
                            break;
                        }
                        case res::control_kind::edit:
                            (void)nkx::ui::edit(ui, m_name + ".edit." + std::to_string(ctl.id), text);
                            break;
                        default: { // list boxes, combo boxes, custom controls: placeholders for now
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

            if (m_dragging && (m_outline.x != m_drag_start.x || m_outline.y != m_drag_start.y)) {
                const auto clip = c.clip(nk_rect(0, 0, look::screen_width, look::screen_height));
                look::halftone_frame(c, t, {m_outline.x, m_outline.y, l.outer.w, l.outer.h}, 4);
            }
        }
        if (!open) {
            result = id_cancel;
        }
        return result;
    }
}
