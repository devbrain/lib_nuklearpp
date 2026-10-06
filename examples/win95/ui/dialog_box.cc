/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates
 */

#include "ui/dialog_box.hh"

#include "look/control_look.hh"

#include <algorithm>
#include <cmath>

namespace win95::ui {
    using res::sys_color;
    using wincommon::res::control_kind;
    using wincommon::res::dialog_control;

    namespace {
        constexpr std::uint32_t ws_visible = 0x10000000;
        constexpr std::uint32_t ws_disabled = 0x08000000;
        constexpr std::uint32_t ws_tabstop = 0x00010000;
        constexpr std::uint32_t ds_center = 0x0800;
        constexpr std::uint32_t ss_noprefix = 0x80;
        constexpr int frame = 3;  // a dialog's frame (look::window_look)

        [[nodiscard]] int mul_div(int v, int num, int den) {
            return static_cast<int>(std::lround(static_cast<double>(v) * num / den));
        }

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

        /// An etched line or frame (SS_ETCHEDHORZ, SS_ETCHEDFRAME, a group box's): shadow, highlight a pixel in
        void etched(const nkx::canvas& c, const look::theme& t, irect r) {
            const struct nk_color shadow = t.color(sys_color::button_shadow);
            const struct nk_color hi = t.color(sys_color::button_highlight);
            if (r.h <= 2) {
                look::fill(c, {r.x, r.y, r.w, 1}, shadow);
                look::fill(c, {r.x, r.y + 1, r.w, 1}, hi);
                return;
            }
            if (r.w <= 2) {
                look::fill(c, {r.x, r.y, 1, r.h}, shadow);
                look::fill(c, {r.x + 1, r.y, 1, r.h}, hi);
                return;
            }
            look::frame(c, {r.x + 1, r.y + 1, r.w - 1, r.h - 1}, hi, hi);
            look::frame(c, {r.x, r.y, r.w - 1, r.h - 1}, shadow, shadow);
        }
    }

    std::pair<int, int> base_units(const nkx::sdlpp::font& font) {
        const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        const int w = look::text_width(font, letters);
        return {(w / 26 + 1) / 2, static_cast<int>(font.native().height)};
    }

    dialog_box::dialog_box(wincommon::res::dialog_template tmpl, std::string name)
        : m_template(std::move(tmpl)),
          m_name(std::move(name)),
          m_caption(m_template.caption) {
        for (const dialog_control& c : m_template.controls) {
            m_controls.push_back({.text = c.text, .checked = false, .icon = nullptr, .items = {}, .selected = -1});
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

    irect dialog_box::to_pixels(int x, int y, int w, int h) const {
        return {mul_div(x, m_base_x, 4), mul_div(y, m_base_y, 8), mul_div(w, m_base_x, 4), mul_div(h, m_base_y, 8)};
    }

    void dialog_box::move_to(int x, int y) noexcept {
        m_bounds.x = x;
        m_bounds.y = y;
    }

    void dialog_box::open(const look::theme& t, std::optional<irect> owner) {
        std::tie(m_base_x, m_base_y) = base_units(t.font());
        const irect size = to_pixels(0, 0, m_template.width, m_template.height);
        m_client_w = size.w;
        m_client_h = size.h;
        const int outer_w = m_client_w + 2 * frame;
        const int outer_h = m_client_h + 2 * frame + t.appearance().caption_height;
        const int sw = t.screen_width(), sh = t.screen_height();
        m_bounds = {(sw - outer_w) / 2, (sh - outer_h) / 2, outer_w, outer_h};
        const bool centered = (m_template.style & ds_center) != 0 || (m_template.x == 0 && m_template.y == 0);
        if (!centered) {
            const irect at = to_pixels(m_template.x, m_template.y, 0, 0);
            const irect base = owner.value_or(irect{0, 0, 0, 0});
            m_bounds.x = std::clamp(base.x + at.x, 0, std::max(0, sw - outer_w));
            m_bounds.y = std::clamp(base.y + at.y, 0, std::max(0, sh - outer_h));
        }
        m_open = true;
    }

    void dialog_box::editable_combo(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, irect r,
                                    control_state& state) {
        // One sunken white box: the text field in it, the drop button at its right end; the button drops the
        // history down under the box
        nk_context* ctx = ui.native();
        constexpr int button_room = 18; // the button (16) and the edge after it
        const float h = ui.current_control_painter().combo_height(&t.font().native());
        const irect box{r.x, r.y, r.w, static_cast<int>(h)};
        const std::string field_name = m_name + ".combo." + std::to_string(id);
        nk_layout_space_push(ctx, nk_rect(static_cast<float>(box.x), static_cast<float>(box.y),
                                          static_cast<float>(box.w - button_room + 2), static_cast<float>(box.h)));
        (void)nkx::ui::edit(ui, field_name, state.text);
        struct nk_rect b{};
        nk_layout_space_push(ctx, nk_rect(static_cast<float>(box.right() - button_room), static_cast<float>(box.y),
                                          button_room, static_cast<float>(box.h)));
        (void)nk_widget(&b, ctx);
        const std::string title = field_name + ".list";
        const nkx::canvas c(ui.ref());
        const irect screen_box{static_cast<int>(b.x) + button_room - box.w, static_cast<int>(b.y), box.w, box.h};
        look::draw_edge(c, t, screen_box, look::edge::sunken);
        if (const auto* painter = dynamic_cast<const look::control_look*>(&ui.current_control_painter())) {
            painter->drop_button(c, screen_box.nk(), nkx::ui::is_menu_open(ui, title));
        }
        nkx_ui_menu_at(ui, title, b,
                       {.below = nk_vec2(static_cast<float>(screen_box.x), static_cast<float>(screen_box.bottom()))}) {
            for (const std::string& item : state.items) {
                if (nkx::ui::menu_item(ui, literal_ampersands(item))) {
                    state.text = item;
                }
            }
        }
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const look::theme& t) {
        if (!m_open) {
            return std::nullopt;
        }
        nk_context* ctx = ui.native();
        std::optional<std::uint16_t> result;
        bool open = true;
        const nkx::ui::modal_options options{.size = nk_vec2(static_cast<float>(m_bounds.w), static_cast<float>(m_bounds.h)),
                                             .title = m_caption,
                                             .closable = true,
                                             .movable = true,
                                             .system_box = false,
                                             .move = nkx::ui::move_mode::outline,
                                             .position = nk_vec2(static_cast<float>(m_bounds.x),
                                                                 static_cast<float>(m_bounds.y))};
        nkx_ui_dialog(ui, open, m_name, options) {
            const nkx::canvas c(ui.ref());
            const nkx::sdlpp::font& font = t.font();
            nkx_font_scope(ui, font.native()) {
                std::uint16_t default_id = id_ok;
                for (const dialog_control& ctl : m_template.controls) {
                    if (ctl.kind == control_kind::button && (ctl.style & 0x0F) == 1) {
                        default_id = ctl.id;
                    }
                }
                nk_layout_space_begin(ctx, NK_STATIC, static_cast<float>(m_client_h),
                                      static_cast<int>(m_template.controls.size()) * 2);
                for (std::size_t index = 0; index < m_template.controls.size(); ++index) {
                    const dialog_control& ctl = m_template.controls[index];
                    control_state& state = m_controls[index];
                    if ((ctl.style & ws_visible) == 0) {
                        continue;
                    }
                    const irect r = to_pixels(ctl.x, ctl.y, ctl.width, ctl.height);
                    const bool disabled = (ctl.style & ws_disabled) != 0;
                    const bool tab_stop = (ctl.style & ws_tabstop) != 0;
                    std::string& text = state.text;
                    if (ctl.kind == control_kind::combo_box && (ctl.style & 3) == 2) {
                        editable_combo(ui, t, ctl.id, r, state);
                        continue;
                    }
                    nk_layout_space_push(ctx, r.nk());
                    switch (ctl.kind) {
                        case control_kind::static_text: {
                            const std::uint32_t type = ctl.style & 0x1F;
                            struct nk_rect b{};
                            if (type == 3) { // SS_ICON
                                (void)nk_widget(&b, ctx);
                                if (state.icon != nullptr) {
                                    c.image(nk_rect(b.x, b.y, 32, 32), state.icon->image());
                                }
                            } else if (type >= 0x10 && type <= 0x12) { // SS_ETCHEDHORZ, VERT, FRAME
                                (void)nk_widget(&b, ctx);
                                irect e = irect::of(b);
                                if (type == 0x10) {
                                    e.h = 2;
                                } else if (type == 0x11) {
                                    e.w = 2;
                                }
                                etched(c, t, e);
                            } else if (type >= 4 && type <= 9) { // black, gray, white: rectangles (4-6), frames (7-9)
                                (void)nk_widget(&b, ctx);
                                const auto shade = (type - 4) % 3;
                                const struct nk_color color = t.color(shade == 0   ? sys_color::window_frame
                                                                      : shade == 1 ? sys_color::button_shadow
                                                                                   : sys_color::button_highlight);
                                if (type <= 6) {
                                    look::fill(c, irect::of(b), color);
                                } else {
                                    look::frame(c, irect::of(b), color, color);
                                }
                            } else {
                                const nk_flags align = type == 1 ? NK_TEXT_CENTERED : type == 2 ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
                                const bool wrap = type != 0x0B && type != 0x0C;
                                nkx::ui::label(ui, (ctl.style & ss_noprefix) != 0 ? literal_ampersands(text) : text,
                                               {.wrap = wrap, .align = align});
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
                                (void)nkx::ui::checkbox(ui, text, state.checked,
                                                        {.is_default = false, .disabled = disabled, .tab_stop = tab_stop,
                                                         .identity = {}});
                            } else if (type == 4 || type == 9) {
                                (void)nkx::ui::radio(ui, text, m_radio, ctl.id,
                                                     {.is_default = false, .disabled = disabled, .tab_stop = tab_stop,
                                                      .identity = {}});
                            } else if (type == 0x0B) { // BS_OWNERDRAW: its owner draws it; nothing here
                                struct nk_rect b{};
                                (void)nk_widget(&b, ctx);
                            } else { // a group box: an etched frame, its title over the frame's top
                                struct nk_rect b{};
                                (void)nk_widget(&b, ctx);
                                const irect g = irect::of(b);
                                const int half = static_cast<int>(font.native().height) / 2;
                                etched(c, t, {g.x, g.y + half, g.w, g.h - half});
                                if (!text.empty()) {
                                    const int tx = g.x + m_base_x;
                                    const int tw = look::text_width(font, text);
                                    look::fill(c, {tx - 2, g.y, tw + 4, static_cast<int>(font.native().height)},
                                               t.color(sys_color::button_face));
                                    look::text(c, font, text, tx, g.y, t.color(sys_color::window_text));
                                }
                            }
                            break;
                        }
                        case control_kind::edit:
                            (void)nkx::ui::edit(ui, m_name + ".edit." + std::to_string(ctl.id), text);
                            break;
                        case control_kind::combo_box: {
                            const nkx::ui::control_painter& painter = ui.current_control_painter();
                            const float row = painter.drop_row_height(&font.native());
                            const int rows = static_cast<int>((static_cast<float>(r.h) -
                                                               painter.combo_height(&font.native())) / row);
                            (void)nkx::ui::combo_box(ui, m_name + ".combo." + std::to_string(ctl.id), state.items,
                                                     state.selected, {.visible_rows = std::max(1, rows),
                                                                      .tab_stop = tab_stop});
                            break;
                        }
                        default: { // list boxes, custom controls: a sunken white placeholder
                            struct nk_rect b{};
                            (void)nk_widget(&b, ctx);
                            look::fill(c, irect::of(b), t.color(sys_color::window));
                            look::draw_edge(c, t, irect::of(b), look::edge::sunken);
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
