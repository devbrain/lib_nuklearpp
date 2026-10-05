/**
 * @file main.cc
 * @brief Windows 95's shell, recreated with nkx (docs/design/win95_shell.md)
 *
 * Reads a Windows 95 installation at run time: set NKX_WIN95_DIR to its WINDOWS directory. The screen is the
 * installation's (its display settings), shown at NKX_WIN95_SCALE times its size (1 by default).
 */

#include "example_app.hh"
#include "look/theme.hh"
#include "res/appearance.hh"
#include "res/installation.hh"
#include "res/shell.hh"
#include "shell/desktop.hh"
#include "shell/menu_look.hh"
#include "shell/start_menu.hh"
#include "shell/taskbar.hh"

#include <sdlpp/app/entry_point.hh>

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

namespace {
    [[nodiscard]] float scale_setting() {
        const char* s = std::getenv("NKX_WIN95_SCALE");
        const float v = s != nullptr ? static_cast<float>(std::atof(s)) : 1.0f;
        return v > 0 ? v : 1.0f;
    }

    /// The installation's screen size, for the window (800x600 if it can't be read)
    [[nodiscard]] examples::app_config config() {
        int w = 800, h = 600;
        if (const char* dir = std::getenv("NKX_WIN95_DIR")) {
            if (auto inst = win95::res::installation::open(dir)) {
                const win95::res::appearance a = win95::res::read_appearance(*inst);
                w = a.screen_width;
                h = a.screen_height;
            }
        }
        const float scale = scale_setting();
        return {.title = "Windows 95",
                .width = static_cast<int>(static_cast<float>(w) * scale),
                .height = static_cast<int>(static_cast<float>(h) * scale),
                .background = {0, 0, 0, 1},
                .scale = scale,
                .anti_aliasing = false,
                .snap_to_pixels = true,
                .escape_quits = false};
    }
}

class win95_app : public examples::app {
    public:
        win95_app()
            : app(config()) {
        }

    protected:
        void setup(nkx::sdlpp::context& ui) override {
            // We paint every pixel: Nuklear's windows get no padding, spacing, border or background
            auto& w = nkx::style(ui.ref()).window;
            w.padding = nk_vec2(0, 0);
            w.spacing = nk_vec2(0, 0);
            w.group_padding = nk_vec2(0, 0);
            w.border = 0;
            w.fixed_background = nkx::item_hide;

            const char* dir = std::getenv("NKX_WIN95_DIR");
            if (dir == nullptr) {
                m_error = "Set NKX_WIN95_DIR to a Windows 95 WINDOWS directory.";
                return;
            }
            auto inst = win95::res::installation::open(dir);
            if (!inst) {
                m_error = inst.error();
                return;
            }
            m_installation = std::move(*inst);
            auto theme = win95::look::theme::load(*m_installation, ui);
            if (!theme) {
                m_error = theme.error();
                return;
            }
            m_theme = std::move(*theme);
            m_menu_look = std::make_unique<win95::shell::menu_look>(*m_theme);
            nkx::ui::set_menu_painter(toolkit(), m_menu_look.get());
            ui.set_font(m_theme->font());

            m_start.emplace(*m_installation, *m_theme);
            const auto& ini = m_installation->win_ini();
            const int i_time = std::atoi(ini.get("intl", "iTime").value_or("0").c_str());
            const int i_tlzero = std::atoi(ini.get("intl", "iTLZero").value_or("0").c_str());
            const std::string am = ini.get("intl", "s1159").value_or("AM");
            const std::string pm = ini.get("intl", "s2359").value_or("PM");
            m_taskbar.emplace(*m_theme, m_start->button_text(),
                              win95::shell::clock_format(i_time, i_tlzero, ini.get("intl", "sTime").value_or(":"), am,
                                                         pm),
                              am, pm);
            m_desktop.emplace(*m_theme, win95::res::desktop_objects(*m_installation), m_taskbar->work_area());
        }

        void build(nkx::context_ref ctx) override {
            using nkx::window_flags;
            if (!m_theme) {
                nkx_window(ctx, "##error", nk_rect(0, 0, 800, 600), window_flags::no_scrollbar) {
                    nkx_row(ctx, 60, 1) { nkx::label_wrap(ctx, nk_rgb(255, 255, 255), m_error); }
                }
                return;
            }
            const float sw = static_cast<float>(m_theme->screen_width());
            const float sh = static_cast<float>(m_theme->screen_height());
            (void)m_desktop->update(toolkit());
            nkx_window(ctx, win95::shell::desktop::window_name, nk_rect(0, 0, sw, sh),
                       window_flags::background | window_flags::no_scrollbar) {
                m_desktop->paint(ctx);
            }
            // The taskbar, and the Start menu on its button
            const win95::look::irect bar = m_taskbar->bounds();
            nkx_window(ctx, win95::shell::taskbar::window_name, bar.nk(), window_flags::no_scrollbar) {
                m_taskbar->paint(ctx, nkx::ui::is_menu_open(toolkit(), win95::shell::start_menu::title));
            }
            const win95::shell::start_choice chosen = m_start->build(toolkit(), m_taskbar->start_button());
            if (chosen.command == win95::shell::start_command::shut_down) {
                quit(); // Shut Down: the dialog comes with step 4
            }
        }

        void teardown() noexcept override {
            nkx::ui::set_menu_painter(toolkit(), nullptr);
            m_desktop.reset();
            m_taskbar.reset();
            m_start.reset();
            if (m_theme) {
                m_theme->release();
            }
        }

    private:
        std::optional<win95::res::installation> m_installation;
        std::unique_ptr<win95::look::theme> m_theme;
        std::unique_ptr<win95::shell::menu_look> m_menu_look;
        std::optional<win95::shell::start_menu> m_start;
        std::optional<win95::shell::taskbar> m_taskbar;
        std::optional<win95::shell::desktop> m_desktop;
        std::string m_error;
};

SDLPP_MAIN(win95_app)
