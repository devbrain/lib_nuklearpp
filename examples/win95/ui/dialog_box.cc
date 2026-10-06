/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates, as Windows 95 shows them
 */

#include "ui/dialog_box.hh"

#include "look/control_look.hh"

namespace win95::ui {
    using res::sys_color;
    using wincommon::ui::control_outcome;
    using wincommon::ui::control_state;

    namespace {
        constexpr int frame = 3; // a dialog's frame (look::window_look)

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

    // ------------------------------------------------------------------------------------------------- the look

    const nkx::sdlpp::font& dialog_look::font(const wincommon::res::dialog_template&) const {
        return m_theme->font();
    }

    struct nk_vec2 dialog_look::frame_size() const {
        return nk_vec2(2 * frame, static_cast<float>(2 * frame + m_theme->appearance().caption_height));
    }

    irect dialog_look::screen() const {
        return {0, 0, m_theme->screen_width(), m_theme->screen_height()};
    }

    struct nk_color dialog_look::static_color(int shade) const {
        return m_theme->color(shade == 0   ? sys_color::window_frame
                              : shade == 1 ? sys_color::button_shadow
                                           : sys_color::button_highlight);
    }

    void dialog_look::etched(const nkx::canvas& c, irect r) const {
        const struct nk_color shadow = m_theme->color(sys_color::button_shadow);
        const struct nk_color hi = m_theme->color(sys_color::button_highlight);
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

    void dialog_look::group_box(const nkx::canvas& c, irect r, std::string_view text, const nkx::sdlpp::font& font,
                                int base_x) const {
        // An etched frame, its title over the frame's top
        const int half = static_cast<int>(font.native().height) / 2;
        etched(c, {r.x, r.y + half, r.w, r.h - half});
        if (!text.empty()) {
            const int tx = r.x + base_x;
            const int tw = look::text_width(font, text);
            look::fill(c, {tx - 2, r.y, tw + 4, static_cast<int>(font.native().height)},
                       m_theme->color(sys_color::button_face));
            look::text(c, font, text, tx, r.y, m_theme->color(sys_color::window_text));
        }
    }

    void dialog_look::placeholder(const nkx::canvas& c, irect r) const {
        look::fill(c, r, m_theme->color(sys_color::window));
        look::draw_edge(c, *m_theme, r, look::edge::sunken);
    }

    control_outcome dialog_look::control(nkx::ui::context& ui, std::string_view name,
                                         const wincommon::res::dialog_control& ctl, control_state& state,
                                         irect r) const {
        if (ctl.kind != wincommon::res::control_kind::combo_box || (ctl.style & 3) != 2) {
            return {};
        }
        const look::theme& t = *m_theme;
        // One sunken white box: the text field in it, the drop button at its right end; the button drops the
        // history down under the box
        nk_context* ctx = ui.native();
        constexpr int button_room = 18; // the button (16) and the edge after it
        const float h = ui.current_control_painter().combo_height(&t.font().native());
        const irect box{r.x, r.y, r.w, static_cast<int>(h)};
        const std::string field_name = std::string(name) + ".combo." + std::to_string(ctl.id);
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
        return {.handled = true};
    }

    // ------------------------------------------------------------------------------------------------ the dialog

    dialog_box::dialog_box(wincommon::res::dialog_template tmpl, std::string name)
        : wincommon::ui::dialog_box(std::move(tmpl), std::move(name)) {
    }

    void dialog_box::open(const look::theme& t, std::optional<look::irect> owner) {
        wincommon::ui::dialog_box::open(dialog_look(t), owner.value_or(look::irect{0, 0, 0, 0}));
    }

    std::optional<std::uint16_t> dialog_box::run(nkx::ui::context& ui, const look::theme& t) {
        return wincommon::ui::dialog_box::run(ui, dialog_look(t));
    }
}
