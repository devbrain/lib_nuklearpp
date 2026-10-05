/**
 * @file message_box.cc
 * @brief Message boxes laid out in code
 */

#include "ui/message_box.hh"

#include "look/paint.hh"

#include <algorithm>

namespace win311::ui {
    namespace {
        constexpr std::uint32_t ws_visible = 0x10000000;
        constexpr std::uint32_t ws_tabstop = 0x00010000;
        constexpr std::uint32_t ss_icon = 0x03;
        constexpr std::uint32_t ss_noprefix = 0x80;
        constexpr std::uint32_t bs_defpushbutton = 0x01;

        constexpr int margin = 12;
        constexpr int icon_size = 32;
        constexpr int max_text_width = 400;
        constexpr int button_gap = 12;
    }

    dialog_box make_message_box(const look::theme& t, std::string name, std::string caption, const std::string& text,
                                const nkx::sdlpp::texture* icon, mb_buttons buttons) {
        const nkx::sdlpp::font& font = t.system_font();
        const int line = static_cast<int>(font.height());
        const std::vector<std::string_view> lines = nkx::ui::wrap_text(&font.native(), text, max_text_width);
        int text_w = 0;
        for (const std::string_view l : lines) {
            text_w = std::max(text_w, look::text_width(font, l));
        }
        const int text_h = static_cast<int>(lines.size()) * line;

        struct choice {
            std::uint16_t id;
            const char* label;
        };
        std::vector<choice> choices;
        switch (buttons) {
            case mb_buttons::ok: choices = {{id_ok, "OK"}}; break;
            case mb_buttons::ok_cancel: choices = {{id_ok, "OK"}, {id_cancel, "Cancel"}}; break;
            case mb_buttons::yes_no: choices = {{id_yes, "&Yes"}, {id_no, "&No"}}; break;
            case mb_buttons::yes_no_cancel: choices = {{id_yes, "&Yes"}, {id_no, "&No"}, {id_cancel, "Cancel"}}; break;
            case mb_buttons::retry_cancel: choices = {{id_retry, "&Retry"}, {id_cancel, "Cancel"}}; break;
        }
        int button_w = 70;
        for (const choice& c : choices) {
            button_w = std::max(button_w, look::text_width(font, c.label) + 24);
        }
        const int button_h = line + 10;

        const int text_x = icon != nullptr ? margin + icon_size + margin : margin;
        const int text_y = margin + (icon != nullptr ? std::max(0, (icon_size - text_h) / 2) : 0);
        const int body_bottom = std::max(icon != nullptr ? margin + icon_size : 0, text_y + text_h);
        const int n = static_cast<int>(choices.size());
        const int row_w = n * button_w + (n - 1) * button_gap;
        const int client_w = std::max(text_x + text_w + margin, row_w + 2 * margin);
        const int buttons_y = body_bottom + margin;
        const int client_h = buttons_y + button_h + margin;

        res::dialog_template tmpl;
        tmpl.caption = std::move(caption);
        tmpl.width = client_w;
        tmpl.height = client_h;
        tmpl.font_name = {}; // the system font
        if (icon != nullptr) {
            tmpl.controls.push_back({res::control_kind::static_text, {}, 1088, margin, margin, icon_size, icon_size,
                                     ws_visible | ss_icon, {}, std::nullopt});
        }
        tmpl.controls.push_back({res::control_kind::static_text, {}, 1089, text_x, text_y, text_w + 1, text_h,
                                 ws_visible | ss_noprefix, text, std::nullopt});
        int x = (client_w - row_w) / 2;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            tmpl.controls.push_back({res::control_kind::button, {}, choices[i].id, x, buttons_y, button_w, button_h,
                                     ws_visible | ws_tabstop | (i == 0 ? bs_defpushbutton : 0u), choices[i].label,
                                     std::nullopt});
            x += button_w + button_gap;
        }
        dialog_box box(std::move(tmpl), std::move(name), true);
        box.set_icon(1088, icon);
        return box;
    }
}
