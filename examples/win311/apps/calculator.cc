/**
 * @file calculator.cc
 * @brief Calculator in a toolkit framed window
 */

#include "apps/calculator.hh"

#include "look/paint.hh"
#include "progman/group_window.hh"
#include "ui/message_box.hh"
#include "ui/shell_about.hh"

#include <nuklearpp/input.hh>

#include <SDL3/SDL_clipboard.h>

#include <array>

namespace win311::apps {
    using res::sys_color;

    namespace {
        constexpr const char* window_name = "Calculator";
        constexpr const char* menu_group = "calc";

        // Measured from Windows 3.1 at VGA: the client area under the menu bar ("the body"), its display, keys
        constexpr int client_w = 259;
        constexpr int menu_h = 18;                     // the bar, then its line
        constexpr int body_h = 229;
        constexpr irect display_box{44, 8, 200, 26};
        constexpr irect memory_box{192, 42, 40, 26};
        constexpr int key_w = 38, key_h = 28, key_x0 = 6, key_y0 = 72, key_dx = 42, key_dy = 36;
        constexpr int icon_size = 32;
        // USER draws a minimized window's title 2 pixels under the icon, centered on its middle column
        constexpr int min_title_gap = 2;
        constexpr int min_title_center = 15;

        // CALC.EXE's menu commands
        namespace cmd {
            constexpr std::uint16_t copy = 300, paste = 301, about = 303, scientific = 305, standard = 306;
        }

        // Its keys' colors (CALC's own, not the system's)
        constexpr struct nk_color red{255, 0, 0, 255};
        constexpr struct nk_color blue{0, 0, 255, 255};
        constexpr struct nk_color magenta{255, 0, 255, 255};
        constexpr struct nk_color gray{128, 128, 128, 255};
        constexpr struct nk_color black{0, 0, 0, 255};

        /// A key: a one-pixel outline with rounded corners (rows from the top: the line inset 4, then 3, 2, 1, 1, 1)
        void draw_key(const nkx::canvas& c, const irect& r, struct nk_color frame) {
            static constexpr std::array<int, 6> inset{4, 3, 2, 1, 1, 1};
            look::fill(c, {r.x + 4, r.y, r.w - 8, 1}, frame);
            look::fill(c, {r.x + 4, r.bottom() - 1, r.w - 8, 1}, frame);
            for (int row = 1; row < 6; ++row) {
                const int in = inset[static_cast<std::size_t>(row)];
                for (const int y : {r.y + row, r.bottom() - 1 - row}) {
                    look::fill(c, {r.x + in, y, 1, 1}, frame);
                    look::fill(c, {r.right() - 1 - in, y, 1, 1}, frame);
                }
            }
            look::fill(c, {r.x, r.y + 6, 1, r.h - 12}, frame);
            look::fill(c, {r.right() - 1, r.y + 6, 1, r.h - 12}, frame);
        }

        /// A window above `name`'s covers `p`
        [[nodiscard]] bool covered(const nk_context* ctx, const char* name, struct nk_vec2 p) {
            const struct nk_window* w = nk_window_find(ctx, name);
            if (w == nullptr) {
                return true;
            }
            for (w = w->next; w != nullptr; w = w->next) {
                if ((w->flags & NK_WINDOW_HIDDEN) == 0 && p.x >= w->bounds.x && p.x < w->bounds.x + w->bounds.w &&
                    p.y >= w->bounds.y && p.y < w->bounds.y + w->bounds.h) {
                    return true;
                }
            }
            return false;
        }

        /// Any window but the desktop's (a background window) covers `p`
        [[nodiscard]] bool over_a_window(const nk_context* ctx, struct nk_vec2 p) {
            for (const struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if ((w->flags & (static_cast<nk_flags>(NK_WINDOW_HIDDEN) | NK_WINDOW_BACKGROUND)) == 0 && p.x >= w->bounds.x &&
                    p.x < w->bounds.x + w->bounds.w && p.y >= w->bounds.y && p.y < w->bounds.y + w->bounds.h) {
                    return true;
                }
            }
            return false;
        }
    }

    nkx::expected<std::unique_ptr<calculator>, std::string>
    calculator::create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer) {
        auto calc = std::make_unique<calculator>();
        calc->m_theme = &t;
        auto exe = inst.module("CALC.EXE");
        if (!exe) {
            return nkx::make_unexpected(exe.error());
        }
        if (auto menu = exe->menu("SM")) {
            calc->m_menu = std::move(*menu);
        } else {
            return nkx::make_unexpected(menu.error());
        }
        for (std::uint16_t id = 67; id <= 70; ++id) {
            calc->m_errors.push_back(exe->string(id).value_or("Error"));
        }
        if (auto icon = exe->icon(0)) {
            if (auto texture = look::to_texture(renderer, *icon)) {
                calc->m_icon = std::move(*texture);
            }
        }
        calc->m_about = ui::shell_about(inst, "Calculator", "Microsoft Windows Calculator", &calc->m_icon,
                                        "calc.about");

        // The keypad: C, CE, Back; then four rows of six
        auto& k = calc->m_keys;
        k.push_back({"C", {6, 40, 50, 28}, red, red, action::clear});
        k.push_back({"CE", {60, 40, 50, 28}, red, red, action::clear_entry});
        k.push_back({"Back", {114, 40, 50, 28}, red, red, action::back});
        struct cell {
            const char* label;
            action what;
        };
        const std::array<std::array<cell, 6>, 4> grid{{
            {{{"MC", action::mc}, {"7", action::d7}, {"8", action::d8}, {"9", action::d9}, {"/", action::divide},
              {"sqrt", action::sqrt}}},
            {{{"MR", action::mr}, {"4", action::d4}, {"5", action::d5}, {"6", action::d6}, {"*", action::multiply},
              {"%", action::percent}}},
            {{{"MS", action::ms}, {"1", action::d1}, {"2", action::d2}, {"3", action::d3}, {"-", action::subtract},
              {"1/x", action::reciprocal}}},
            {{{"M+", action::mplus}, {"0", action::d0}, {"+/-", action::negate}, {".", action::point},
              {"+", action::add}, {"=", action::equals}}},
        }};
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 6; ++col) {
                const cell& c = grid[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)];
                const irect r{key_x0 + col * key_dx, key_y0 + row * key_dy, key_w, key_h};
                // Memory keys magenta, digits blue; operators a red outline and black text; sqrt, %, 1/x a gray one
                struct nk_color frame = col == 0 ? magenta : col <= 3 ? blue : red;
                struct nk_color text = col <= 3 ? frame : black;
                if (col == 5 && row < 3) {
                    frame = gray;
                }
                k.push_back({c.label, r, frame, text, c.what});
            }
        }
        // The frame: a one-pixel border, the caption and its line; the client area: the menu bar, its line, the body
        constexpr int frame_h = 1 + 18 + 1 + 1;
        calc->m_state.bounds = nk_rect(190, 105, client_w + 2, frame_h + menu_h + 1 + body_h);
        return calc;
    }

    void calculator::move_to(int x, int y) noexcept {
        m_state.bounds.x = static_cast<float>(x);
        m_state.bounds.y = static_cast<float>(y);
    }

    void calculator::open(nkx::ui::context& ui) {
        if (m_open) {
            m_state.show = nkx::ui::show_state::normal;
            nkx::ui::activate(ui, window_name);
            return;
        }
        m_engine = {};
        m_state.show = nkx::ui::show_state::normal;
        m_open = true;
    }

    void calculator::press(action a) {
        calc_engine& e = m_engine;
        switch (a) {
            case action::point: e.point(); break;
            case action::add: e.operation(calc_engine::op::add); break;
            case action::subtract: e.operation(calc_engine::op::subtract); break;
            case action::multiply: e.operation(calc_engine::op::multiply); break;
            case action::divide: e.operation(calc_engine::op::divide); break;
            case action::equals: e.equals(); break;
            case action::sqrt: e.sqrt(); break;
            case action::percent: e.percent(); break;
            case action::reciprocal: e.reciprocal(); break;
            case action::negate: e.negate(); break;
            case action::clear: e.clear(); break;
            case action::clear_entry: e.clear_entry(); break;
            case action::back: e.back(); break;
            case action::mc: e.memory_clear(); break;
            case action::mr: e.memory_recall(); break;
            case action::ms: e.memory_store(); break;
            case action::mplus: e.memory_add(); break;
            default: e.digit(static_cast<int>(a) - static_cast<int>(action::d0)); break;
        }
    }

    void calculator::command(std::uint16_t id, nkx::ui::context&) {
        const auto message = [&](const std::string& text) {
            m_message.emplace(ui::make_message_box(*m_theme, "calc.message", "Calculator", text, nullptr,
                                                   ui::mb_buttons::ok));
            m_message->open(*m_theme);
        };
        switch (id) {
            case cmd::copy: {
                const std::string text = m_engine.display();
                SDL_SetClipboardText(text.c_str());
                break;
            }
            case cmd::paste:
                if (char* text = SDL_GetClipboardText()) {
                    m_engine.paste(text);
                    SDL_free(text);
                }
                break;
            case cmd::about:
                if (m_about) {
                    m_about->open(*m_theme);
                }
                break;
            case cmd::standard: break;
            case cmd::scientific: message("The scientific view isn't in this playground yet."); break;
            default: message("Help isn't available in this playground."); break;
        }
    }

    void calculator::keyboard(nkx::ui::context& ui) {
        using nkx::ui::key;
        // Every key of the frame, in the order typed
        while (const auto k = nkx::ui::next_key(ui)) {
            const bool ctrl = k->mods.ctrl && !k->mods.alt;
            if (k->k == key::character && !ctrl && !k->mods.alt) {
                const char ch = k->ch;
                if (ch >= '0' && ch <= '9') {
                    press(static_cast<action>(static_cast<int>(action::d0) + (ch - '0')));
                    continue;
                }
                switch (ch) {
                    case '.': case ',': press(action::point); break;
                    case '+': press(action::add); break;
                    case '-': press(action::subtract); break;
                    case '*': press(action::multiply); break;
                    case '/': press(action::divide); break;
                    case '=': press(action::equals); break;
                    case '%': press(action::percent); break;
                    case '@': press(action::sqrt); break;
                    case 'R': press(action::reciprocal); break;
                    default: break;
                }
            } else if (k->k == key::character && ctrl) {
                switch (k->ch) {
                    case 'L': press(action::mc); break;
                    case 'R': press(action::mr); break;
                    case 'M': press(action::ms); break;
                    case 'P': press(action::mplus); break;
                    case 'C': command(cmd::copy, ui); break;
                    case 'V': command(cmd::paste, ui); break;
                    default: break;
                }
            } else if (!k->mods.alt && !ctrl) {
                switch (k->k) {
                    case key::enter: press(action::equals); break;
                    case key::escape: press(action::clear); break;
                    case key::del: press(action::clear_entry); break;
                    case key::backspace: press(action::back); break;
                    case key::f9: press(action::negate); break;
                    default: break;
                }
            }
        }
    }

    void calculator::build(nkx::ui::context& ui) {
        const look::theme& t = *m_theme;
        nk_context* ctx = ui.native();
        if (m_open) {
            std::optional<std::uint16_t> chosen;
            nkx_ui_window(ui, window_name, m_state,
                          {.title = "Calculator",
                           .kind = nkx::ui::frame_kind::window,
                           .buttons = nkx::ui::caption::close | nkx::ui::caption::minimize,
                           .system_box = true,
                           .minimize = nkx::ui::on_minimize::report,
                           .move = nkx::ui::move_mode::outline}) {
                const struct nk_rect region = nk_window_get_content_region(ctx);
                const int cx = static_cast<int>(region.x);
                const int cy = static_cast<int>(region.y);
                const nkx::canvas c(ui.ref());
                const auto clip = c.clip(nk_rect(static_cast<float>(cx), static_cast<float>(cy), client_w,
                                                 menu_h + 1 + body_h));
                const nkx::sdlpp::font& font = t.system_font();
                const int fh = static_cast<int>(font.height());

                // The menu bar: titles as wide as their text in average characters, plus one on each side
                const irect bar{cx, cy, client_w, menu_h};
                look::fill(c, bar, t.color(sys_color::menu));
                look::fill(c, {cx, bar.bottom(), client_w, 1}, t.color(sys_color::window_frame));
                const int unit = look::average_char_width(font);
                int x = cx;
                for (const res::menu_item& title : m_menu) {
                    const int w = ((look::text_width(font, title.text) + unit / 2) / unit + 2) * unit;
                    const irect hot{x, cy, w, menu_h};
                    x += w;
                    const bool lit = nkx::ui::is_menu_lit(ui, title.text, menu_group);
                    if (lit) {
                        look::fill(c, hot, t.color(sys_color::highlight));
                    }
                    look::text(c, font, title.text, hot.x + unit, hot.y,
                               t.color(lit ? sys_color::highlight_text : sys_color::menu_text));
                    nkx_ui_menu_at(ui, title.text, hot.nk(),
                                   {.group = menu_group,
                                    .below = nk_vec2(static_cast<float>(hot.x), static_cast<float>(bar.bottom() + 1)),
                                    .above_y = static_cast<float>(hot.y),
                                    .opens_on_press = true,
                                    .system_box = false}) {
                        for (const res::menu_item& it : title.children) {
                            if (it.separator) {
                                nkx::ui::menu_separator(ui);
                            } else if (nkx::ui::menu_item(ui, it.text, {.grayed = it.grayed,
                                                                        .checked = it.id == cmd::standard,
                                                                        .radio = false})) {
                                chosen = it.id;
                            }
                        }
                    }
                }

                // The body: the display, the memory box, the keys
                const int bx = cx;
                const int by = cy + menu_h + 1;
                look::fill(c, {bx, by, client_w, body_h}, t.color(sys_color::window));
                const irect display = display_box.moved(bx, by);
                look::outline(c, display, black);
                const calc_engine::error failure = m_engine.failure();
                const std::string shown = failure == calc_engine::error::none
                                              ? m_engine.display()
                                              : m_errors[static_cast<std::size_t>(failure) - 67];
                look::text(c, font, shown, display.right() - 8 - look::text_width(font, shown), display.y + 4, black);
                const irect memory = memory_box.moved(bx, by);
                look::outline(c, memory, black);
                if (m_engine.has_memory()) {
                    look::text(c, font, "M", memory.x + (memory.w - look::text_width(font, "M")) / 2,
                               memory.y + (memory.h - fh) / 2, black);
                }

                // The mouse: a key acts when the button comes up over it
                const auto in = nkx::input(ui);
                const struct nk_vec2 p = in.mouse_position();
                if (in.pressed(nkx::mouse_button::left) && !covered(ctx, window_name, p)) {
                    for (std::size_t i = 0; i < m_keys.size(); ++i) {
                        if (m_keys[i].r.moved(bx, by).contains(p)) {
                            m_pressed = static_cast<int>(i);
                        }
                    }
                }
                if (m_pressed >= 0) {
                    const key_def& held = m_keys[static_cast<std::size_t>(m_pressed)];
                    m_pressed_inside = held.r.moved(bx, by).contains(p);
                    if (!in.down(nkx::mouse_button::left)) {
                        if (m_pressed_inside) {
                            press(held.what);
                        }
                        m_pressed = -1;
                    }
                }
                for (std::size_t i = 0; i < m_keys.size(); ++i) {
                    const key_def& k = m_keys[i];
                    const irect r = k.r.moved(bx, by);
                    const bool down = static_cast<int>(i) == m_pressed && m_pressed_inside;
                    draw_key(c, r, k.frame);
                    // Held down: the label moves one pixel down and right (not measured)
                    const int o = down ? 1 : 0;
                    look::text(c, font, k.label, r.x + (r.w - look::text_width(font, k.label)) / 2 + o,
                               r.y + (r.h - fh) / 2 + o, k.text);
                }

                if (nkx::ui::is_active(ui, window_name) && !nkx::ui::any_menu_open(ui)) {
                    keyboard(ui);
                }
            }
            if (chosen) {
                command(*chosen, ui);
            }
            if (m_state.closed) {
                m_open = false;
                m_pressed = -1;
            }
            if (m_state.minimize_pressed) {
                m_state.show = nkx::ui::show_state::minimized; // an icon on the desktop (desktop_mouse)
            }
        }
        if (m_about) {
            if (m_about->run(ui, t)) {
                m_about->close();
            }
        }
        if (m_message) {
            if (m_message->run(ui, t)) {
                m_message.reset();
            }
        }
    }

    irect calculator::desktop_icon(int slot) const {
        const look::theme& t = *m_theme;
        return {slot * t.settings().icon_spacing + (t.settings().icon_spacing - icon_size) / 2,
                look::screen_height - t.settings().icon_vertical_spacing, icon_size, icon_size};
    }

    void calculator::paint_desktop(nkx::context_ref ctx, int slot) const {
        if (!m_open || m_state.show != nkx::ui::show_state::minimized) {
            return;
        }
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const irect icon = desktop_icon(slot);
        c.image(icon.nk(), m_icon.image());
        look::icon_title(c, t, "Calculator", icon.x + min_title_center, icon.bottom() + min_title_gap,
                         progman::title_width(t), t.settings().icon_title_wrap, false,
                         t.color(sys_color::window_text));
    }

    void calculator::desktop_mouse(nkx::ui::context& ui, int slot) {
        if (!m_open || m_state.show != nkx::ui::show_state::minimized) {
            m_icon_pressed = false;
            return;
        }
        const irect icon = desktop_icon(slot);
        const std::string title = "##calc.icon";
        bool restore = false, close = false;
        nkx_ui_menu_at(ui, title, icon.nk(),
                       {.group = {},
                        .below = nk_vec2(static_cast<float>(icon.x - 2), static_cast<float>(icon.bottom() + 2)),
                        .above_y = static_cast<float>(icon.y - 2),
                        .opens_on_press = false,
                        .system_box = false}) {
            restore = nkx::ui::menu_item(ui, "&Restore");
            (void)nkx::ui::menu_item(ui, "&Move", {.grayed = true, .checked = false, .radio = false});
            (void)nkx::ui::menu_item(ui, "&Size", {.grayed = true, .checked = false, .radio = false});
            (void)nkx::ui::menu_item(ui, "Mi&nimize", {.grayed = true, .checked = false, .radio = false});
            (void)nkx::ui::menu_item(ui, "Ma&ximize", {.grayed = true, .checked = false, .radio = false});
            nkx::ui::menu_separator(ui);
            close = nkx::ui::menu_item(ui, "&Close\tAlt+F4");
        }
        if (nkx::ui::menu_double_clicked(ui, title)) {
            restore = true;
        }
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (in.pressed(nkx::mouse_button::double_click) && icon.contains(p) && !over_a_window(ui.native(), p)) {
            restore = true;
            m_icon_pressed = false;
        } else if (in.pressed(nkx::mouse_button::left) && icon.contains(p) && !over_a_window(ui.native(), p)) {
            m_icon_pressed = true;
        } else if (m_icon_pressed && !in.down(nkx::mouse_button::left)) {
            m_icon_pressed = false;
            if (icon.contains(p)) {
                nkx::ui::open_menu(ui, title); // a click opens its system menu
            }
        }
        if (restore) {
            open(ui);
        }
        if (close) {
            m_open = false;
        }
    }
}
