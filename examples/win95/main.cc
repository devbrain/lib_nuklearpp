/**
 * @file main.cc
 * @brief Windows 95's shell, recreated with nkx (docs/design/win95_shell.md)
 *
 * Reads a Windows 95 installation at run time: set NKX_WIN95_DIR to its WINDOWS directory. The screen is the
 * installation's (its display settings), shown at NKX_WIN95_SCALE times its size (1 by default).
 */

#include "engine/engine.hh"
#include "example_app.hh"
#include "res/appearance.hh"
#include "res/installation.hh"
#include "res/shell.hh"
#include "shell/desktop.hh"
#include "shell/dialogs.hh"
#include "shell/folder_window.hh"
#include "shell/start_menu.hh"
#include "shell/taskbar.hh"

#include <sdlpp/app/entry_point.hh>

#include <algorithm>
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
            // Windows 95's look for the toolkit's windows, menus, controls, scroll bars and icon views
            auto engine = win95::engine::load(*m_installation, ui);
            if (!engine) {
                m_error = engine.error();
                return;
            }
            m_engine = std::move(*engine);
            m_engine->apply(toolkit());
            m_theme = &m_engine->theme();
            nkx::set_font(ui.ref(), m_theme->font());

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
            // What the taskbar leaves: where windows maximize and modals center
            const win95::look::irect work = m_taskbar->work_area();
            toolkit().set_work_area(nkx::rect(static_cast<float>(work.x), static_cast<float>(work.y),
                                              static_cast<float>(work.w), static_cast<float>(work.h)));
            m_dialogs.emplace(*m_installation, *m_theme);
        }

        void build(nkx::context_ref ctx) override {
            using nkx::window_flags;
            if (!m_theme) {
                nkx_window(ctx, "##error", nkx::rect(0, 0, 800, 600), window_flags::no_scrollbar) {
                    nkx_row(ctx, 60, 1) { nkx::label_wrap(ctx, nkx::color(255, 255, 255), m_error); }
                }
                return;
            }
            const float sw = static_cast<float>(m_theme->screen_width());
            const float sh = static_cast<float>(m_theme->screen_height());
            nkx::ui::context& ui = toolkit();
            if (const auto opened = m_desktop->update(ui)) {
                open_object(*opened);
            }
            nkx_window(ctx, win95::shell::desktop::window_name, nkx::rect(0, 0, sw, sh),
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
            // The taskbar: the Start menu on its button, the windows' buttons
            const win95::look::irect bar = m_taskbar->bounds();
            // The windows' buttons: the toolkit's framed windows, the active one pressed (pressing the taskbar leaves
            // it active)
            const std::vector<nkx::ui::window_entry> windows = nkx::ui::window_list(ui);
            std::vector<win95::shell::taskbar::task> tasks;
            for (const nkx::ui::window_entry& e : windows) {
                tasks.push_back({.title = e.title, .icon = e.icon, .active = e.active});
            }
            // A bar above the windows, which doesn't take activation; the Start menu is the bar's (a press reaches
            // its button only where the bar shows)
            win95::shell::start_choice chosen{};
            nkx_ui_bar(ui, win95::shell::taskbar::window_name, bar) {
                m_taskbar->paint(ctx, nkx::ui::is_menu_open(ui, win95::shell::start_menu::title), tasks);
                const auto in = nkx::input(ctx);
                const struct nk_vec2 p = in.mouse_position();
                if (in.mouse_pressed(nkx::mouse_button::left) && !nkx::ui::covered(ui, win95::shell::taskbar::window_name, p)) {
                    if (const auto i = m_taskbar->task_at(p, tasks.size())) {
                        // A click on the active window's button minimizes it; on another's, brings it up
                        const nkx::ui::window_entry& e = windows[*i];
                        const auto it = std::ranges::find_if(m_windows, [&](const auto& w) { return w->name() == e.name; });
                        if (it != m_windows.end()) {
                            auto& w = **it;
                            if (e.active) {
                                w.state().show = nkx::ui::show_state::hidden;
                            } else {
                                if (e.show == nkx::ui::show_state::hidden) {
                                    w.restore();
                                }
                                nkx::ui::activate_window(ui, w.name()); // (a hidden one: once it is shown again)
                            }
                        }
                    }
                }
                chosen = m_start->build(ui, m_taskbar->start_button());
            }
            switch (chosen.command) {
                case win95::shell::start_command::run: m_dialogs->open_run(m_taskbar->work_area()); break;
                case win95::shell::start_command::shut_down: m_dialogs->open_shut_down(); break;
                default: break;
            }

            // Shut Down shades the screen under it, the taskbar too
            if (m_dialogs->shading()) {
                nkx_ui_bar(ui, "##win95.shade", nkx::rect(0, 0, sw, sh), {.on_top = true, .activates = false, .input = false}) {
                    nkx::canvas(ctx).image(nkx::rect(0, 0, sw, sh), m_theme->halftone().image(), nkx::color(0, 0, 0));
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
            // Activated now, or once it is shown (a hidden one) or first built (a new one)
            for (auto& w : m_windows) {
                if (w->name() == name) {
                    if (w->state().show == nkx::ui::show_state::hidden) {
                        w->restore();
                    }
                    nkx::ui::activate_window(toolkit(), name);
                    return;
                }
            }
            // Cascaded, as CW_USEDEFAULT places new windows (in the desktop's work area, from 40, 30)
            auto w = std::make_unique<win95::shell::folder_window>(make(name));
            const nkx::point at = nkx::ui::next_cascade_position(
                toolkit(), nkx::rect(40, 30, static_cast<float>(m_theme->screen_width() - 40),
                                     static_cast<float>(m_theme->appearance().taskbar_y - 30)));
            w->state().bounds = nkx::rect(at.x, at.y, 440, 300);
            m_windows.push_back(std::move(w));
            nkx::ui::activate_window(toolkit(), name);
        }

        void teardown() noexcept override {
            win95::engine::remove(toolkit());
            m_windows.clear();
            m_dialogs.reset();
            m_desktop.reset();
            m_taskbar.reset();
            m_start.reset();
            m_theme = nullptr;
            m_engine.reset(); // the theme's textures and fonts, before the renderer goes
        }

    private:
        std::optional<win95::res::installation> m_installation;
        std::unique_ptr<win95::engine> m_engine;
        const win95::look::theme* m_theme{nullptr}; ///< the engine's
        std::optional<win95::shell::start_menu> m_start;
        std::optional<win95::shell::taskbar> m_taskbar;
        std::optional<win95::shell::desktop> m_desktop;
        std::optional<win95::shell::dialogs> m_dialogs;
        std::vector<std::unique_ptr<win95::shell::folder_window>> m_windows;
        std::string m_error;
};

SDLPP_MAIN(win95_app)
