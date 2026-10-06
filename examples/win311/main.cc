/**
 * @file main.cc
 * @brief Windows 3.11's Program Manager, recreated with nkx (docs/design/win311_progman.md)
 *
 * Reads a Windows 3.x installation at run time: set NKX_WIN311_DIR to its WINDOWS directory. The screen is VGA's
 * 640x480, shown at twice its size.
 */

#include "apps/calculator.hh"
#include "engine/engine.hh"
#include "example_app.hh"
#include "look/cursors.hh"
#include "progman/program_manager.hh"
#include "res/installation.hh"

#include <sdlpp/app/entry_point.hh>

#include <cctype>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

class win311_app : public examples::app {
    public:
        win311_app()
            : app({.title = "Program Manager",
                   .width = win311::look::screen_width * 2,
                   .height = win311::look::screen_height * 2,
                   .background = {0, 0, 0, 1},
                   .scale = 2.0f,
                   .anti_aliasing = false,
                   .snap_to_pixels = true,
                   .escape_quits = false}) { // Windows doesn't quit on Escape: applications get it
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

            const char* dir = std::getenv("NKX_WIN311_DIR");
            if (dir == nullptr) {
                m_error = "Set NKX_WIN311_DIR to a Windows 3.x WINDOWS directory.";
                return;
            }
            auto inst = win311::res::installation::open(dir);
            if (!inst) {
                m_error = inst.error();
                return;
            }
            m_installation = std::move(*inst);
            // Windows 3.1's look for the toolkit's windows, menus, controls, scroll bars and icon views
            auto engine = win311::engine::load(*m_installation, ui);
            if (!engine) {
                m_error = engine.error();
                return;
            }
            m_engine = std::move(*engine);
            m_engine->apply(toolkit());
            const win311::look::theme& theme = m_engine->theme();
            auto pm = win311::progman::program_manager::create(*m_installation, *m_engine, ui.renderer());
            if (!pm) {
                m_error = pm.error();
                return;
            }
            m_progman = std::move(*pm);
            m_desktop.emplace(theme);
            if (auto calc = win311::apps::calculator::create(*m_installation, theme, ui.renderer())) {
                m_calc = std::move(*calc);
            } else {
                SDL_Log("%s", calc.error().c_str());
            }
            // The programs the playground has
            m_progman->set_launcher([this](const std::string& command) {
                std::string file = command.substr(command.find_last_of("\\:") + 1);
                for (char& ch : file) {
                    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                }
                if (file == "CALC.EXE" && m_calc) {
                    m_calc_requested = true;
                    return true;
                }
                return false;
            });
            auto cursors = win311::look::cursors::load(*m_installation, 2);
            if (cursors) {
                m_cursors = std::move(*cursors);
            } else {
                SDL_Log("%s", cursors.error().c_str());
            }
        }

        void build(nkx::context_ref ctx) override {
            using nkx::window_flags;
            const struct nk_rect screen = nk_rect(0, 0, win311::look::screen_width, win311::look::screen_height);
            if (!m_progman) {
                nkx_window(ctx, "##error", screen, window_flags::no_scrollbar) {
                    nkx_row(ctx, 60, 1) { nkx::label_wrap(ctx, nk_rgb(255, 255, 255), m_error); }
                }
                return;
            }
            m_progman->update(toolkit());
            if (m_calc && m_calc_requested) {
                m_calc_requested = false;
                m_calc->open(toolkit());
            }
            // The desktop's icons: the minimized programs'
            m_desktop->begin_frame();
            m_progman->add_icon(*m_desktop);
            if (m_calc) {
                m_calc->add_icon(*m_desktop);
            }
            m_desktop->update(toolkit());
            m_progman->icon_events(*m_desktop);
            if (m_calc) {
                m_calc->icon_events(toolkit(), *m_desktop);
            }
            nkx_window(ctx, win311::wm::desktop::window_name, screen,
                       window_flags::background | window_flags::no_scrollbar) {
                win311::look::fill(nkx::canvas(ctx), {0, 0, win311::look::screen_width, win311::look::screen_height},
                                   m_engine->theme().color(win311::res::sys_color::background));
                m_desktop->paint(ctx);
            }
            m_progman->build_window(toolkit());
            // The applications: toolkit framed windows
            if (m_calc) {
                m_calc->build(toolkit());
            }
            // The menus: the toolkit draws them above every window, with Windows 3.1's painter
            m_progman->declare_menus(toolkit());
            m_progman->dialogs(toolkit());
            // The cursor: a framed window's sizing border (the toolkit's), else Program Manager's group windows
            if (m_cursors) {
                using shape = win311::look::cursor_shape;
                switch (nkx::ui::cursor_hint(toolkit())) {
                    case nkx::ui::cursor_shape::size_we: m_cursors->show(shape::size_we); break;
                    case nkx::ui::cursor_shape::size_ns: m_cursors->show(shape::size_ns); break;
                    case nkx::ui::cursor_shape::size_nwse: m_cursors->show(shape::size_nwse); break;
                    case nkx::ui::cursor_shape::size_nesw: m_cursors->show(shape::size_nesw); break;
                    default: m_cursors->show(m_progman->cursor_at(nkx::input(ctx).mouse_position())); break;
                }
            }
            if (m_progman->quit_requested()) {
                quit(); // Exit Windows: OK
            }
        }

        void teardown() noexcept override {
            win311::engine::remove(toolkit());
            m_cursors.reset();
            m_calc.reset();
            m_progman.reset();
            m_desktop.reset();
            m_engine.reset(); // the theme's textures, before the renderer goes
        }

    private:
        std::optional<win311::res::installation> m_installation;
        std::unique_ptr<win311::engine> m_engine;
        std::unique_ptr<win311::progman::program_manager> m_progman;
        std::unique_ptr<win311::apps::calculator> m_calc;
        std::optional<win311::wm::desktop> m_desktop;
        bool m_calc_requested{false};
        std::optional<win311::look::cursors> m_cursors;
        std::string m_error;
};

SDLPP_MAIN(win311_app)
