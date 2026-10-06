/**
 * @file main.cc
 * @brief Windows 95's shell, recreated with nkx (docs/design/win95_shell.md)
 *
 * Reads a Windows 95 installation at run time: set NKX_WIN95_DIR to its WINDOWS directory. The screen is the
 * installation's (its display settings), shown at NKX_WIN95_SCALE times its size (1 by default).
 */

#include "example_app.hh"
#include "look/control_look.hh"
#include "look/scrollbar.hh"
#include "look/widget_look.hh"
#include "look/theme.hh"
#include "look/window_look.hh"
#include "res/appearance.hh"
#include "res/installation.hh"
#include "res/shell.hh"
#include "shell/desktop.hh"
#include "shell/dialogs.hh"
#include "shell/folder_window.hh"
#include "shell/menu_look.hh"
#include "shell/start_menu.hh"
#include "shell/taskbar.hh"

#include <sdlpp/app/entry_point.hh>

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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
            m_window_look = std::make_unique<win95::look::window_look>(*m_theme);
            m_control_look = std::make_unique<win95::look::control_look>(*m_theme);
            nkx::ui::set_menu_painter(toolkit(), m_menu_look.get());
            nkx::ui::set_window_painter(toolkit(), m_window_look.get());
            nkx::ui::set_control_painter(toolkit(), m_control_look.get());
            m_scrollbar_look = std::make_unique<win95::look::scrollbar_look>(*m_theme);
            nkx::ui::set_scrollbar_painter(toolkit(), m_scrollbar_look.get());
            m_widget_look = std::make_unique<win95::look::widget_look>(*m_theme);
            nkx::ui::set_widget_painter(toolkit(), m_widget_look.get());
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
            m_dialogs.emplace(*m_installation, *m_theme);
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
            nkx::ui::context& ui = toolkit();
            if (const auto opened = m_desktop->update(ui)) {
                open_object(*opened);
            }
            nkx_window(ctx, win95::shell::desktop::window_name, nk_rect(0, 0, sw, sh),
                       window_flags::background | window_flags::no_scrollbar) {
                m_desktop->paint(ui);
            }

            // The folder windows
            for (std::size_t i = 0; i < m_windows.size();) {
                const win95::shell::folder_events ev = m_windows[i]->build(ui, *m_theme, *m_installation);
                if (ev.about) {
                    m_dialogs->open_about();
                }
                if (ev.open) {
                    open_folder(*ev.open);
                }
                if (ev.closed) {
                    m_windows.erase(m_windows.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    ++i;
                }
            }
            // A window restored last frame is shown now: it can become the active one
            if (!m_activate.empty()) {
                nkx::ui::activate(ui, m_activate);
                m_activate.clear();
            }

            // The taskbar: the Start menu on its button, the windows' buttons
            const win95::look::irect bar = m_taskbar->bounds();
            // The active window (pressing the taskbar leaves it active)
            std::string active;
            for (const auto& w : m_windows) {
                if (w->state().show != nkx::ui::show_state::hidden && nkx::ui::is_active(ui, w->name())) {
                    active = w->name();
                }
            }
            std::vector<win95::shell::taskbar::task> tasks;
            for (const auto& w : m_windows) {
                tasks.push_back({.title = w->title(), .icon = &m_theme->icon(w->icon(), 16), .active = w->name() == active});
            }
            // A bar above the windows, which doesn't take activation
            nkx_ui_bar(ui, win95::shell::taskbar::window_name, bar.nk()) {
                m_taskbar->paint(ctx, nkx::ui::is_menu_open(ui, win95::shell::start_menu::title), tasks);
                const auto in = nkx::input(ctx);
                const struct nk_vec2 p = in.mouse_position();
                if (in.pressed(nkx::mouse_button::left) && !nkx::ui::covered(ui, win95::shell::taskbar::window_name, p)) {
                    if (const auto i = m_taskbar->task_at(p, tasks.size())) {
                        // A click on the active window's button minimizes it; on another's, brings it up
                        auto& w = *m_windows[*i];
                        if (tasks[*i].active) {
                            w.state().show = nkx::ui::show_state::hidden;
                        } else {
                            if (w.state().show == nkx::ui::show_state::hidden) {
                                w.restore();
                                m_activate = w.name(); // once it is shown again
                            } else {
                                nkx::ui::activate(ui, w.name());
                            }
                        }
                    }
                }
            }
            const win95::shell::start_choice chosen = m_start->build(ui, m_taskbar->start_button());
            switch (chosen.command) {
                case win95::shell::start_command::run: m_dialogs->open_run(m_taskbar->work_area()); break;
                case win95::shell::start_command::shut_down: m_dialogs->open_shut_down(); break;
                default: break;
            }

            // Shut Down shades the screen under it, the taskbar too
            if (m_dialogs->shading()) {
                nkx_ui_bar(ui, "##win95.shade", nk_rect(0, 0, sw, sh), {.on_top = true, .activates = false, .input = false}) {
                    nkx::canvas(ctx).image(nk_rect(0, 0, sw, sh), m_theme->halftone().image(), nk_rgb(0, 0, 0));
                }
            }
            const win95::shell::dialog_result r = m_dialogs->run(ui);
            if (r.open_folder) {
                open_folder(*r.open_folder);
            }
            if (r.quit) {
                quit();
            }
        }

        /// Opens desktop object `i`: My Computer, or a folder of the Desktop
        void open_object(std::size_t i) {
            const win95::res::desktop_object& o = m_desktop->objects()[i];
            if (o.clsid == "{20D04FE0-3AEA-1069-A2D8-08002B30309D}") {
                show_window("##win95.folder.mycomputer", [&](std::string name) {
                    return win95::shell::folder_window::my_computer(*m_installation, std::move(name));
                });
            } else if (o.entry && o.entry->folder) {
                open_folder(o.entry->file);
            }
        }

        /// Opens a folder window on `dir` (or brings up the one open)
        void open_folder(const std::filesystem::path& dir) {
            show_window("##win95.folder." + dir.string(), [&](std::string name) {
                return win95::shell::folder_window::directory(*m_installation, std::move(name), dir);
            });
        }

        template<typename Make>
        void show_window(const std::string& name, Make&& make) {
            // Activated next frame, once it is shown (Nuklear drops a hidden window that is the active one)
            for (auto& w : m_windows) {
                if (w->name() == name) {
                    if (w->state().show == nkx::ui::show_state::hidden) {
                        w->restore();
                    }
                    m_activate = name;
                    return;
                }
            }
            // Cascaded, as CW_USEDEFAULT places new windows
            auto w = std::make_unique<win95::shell::folder_window>(make(name));
            const float step = static_cast<float>(m_theme->appearance().caption_height + 4);
            const float n = static_cast<float>(m_cascade++ % 8);
            w->state().bounds = nk_rect(40 + n * step, 30 + n * step, 440, 300);
            m_windows.push_back(std::move(w));
            m_activate = name;
        }

        void teardown() noexcept override {
            nkx::ui::set_menu_painter(toolkit(), nullptr);
            nkx::ui::set_window_painter(toolkit(), nullptr);
            nkx::ui::set_control_painter(toolkit(), nullptr);
            nkx::ui::set_scrollbar_painter(toolkit(), nullptr);
            nkx::ui::set_widget_painter(toolkit(), nullptr);
            m_windows.clear();
            m_dialogs.reset();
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
        std::optional<win95::shell::dialogs> m_dialogs;
        std::unique_ptr<win95::look::window_look> m_window_look;
        std::unique_ptr<win95::look::control_look> m_control_look;
        std::unique_ptr<win95::look::scrollbar_look> m_scrollbar_look;
        std::unique_ptr<win95::look::widget_look> m_widget_look;
        std::vector<std::unique_ptr<win95::shell::folder_window>> m_windows;
        int m_cascade{0};
        std::string m_activate; ///< a window to activate once it is shown
        std::string m_error;
};

SDLPP_MAIN(win95_app)
