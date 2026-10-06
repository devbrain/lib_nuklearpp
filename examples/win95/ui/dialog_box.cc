/**
 * @file dialog_box.cc
 * @brief Dialogs from their templates, as Windows 95 shows them
 */

#include "ui/dialog_box.hh"

namespace win95::ui {
    using res::sys_color;

    namespace {
        constexpr int frame = 3; // a dialog's frame (look::window_look)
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
