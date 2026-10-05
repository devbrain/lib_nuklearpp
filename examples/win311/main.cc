/**
 * @file main.cc
 * @brief Windows 3.11's Program Manager, recreated with nkx (docs/design/win311_progman.md)
 *
 * Reads a Windows 3.x installation at run time: set NKX_WIN311_DIR to its WINDOWS directory. The screen is VGA's
 * 640x480, shown at twice its size.
 */

#include "apps/calculator.hh"
#include "example_app.hh"
#include "look/cursors.hh"
#include "look/theme.hh"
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
            auto theme = win311::look::theme::load(*m_installation, ui);
            if (!theme) {
                m_error = theme.error();
                return;
            }
            m_theme = std::move(*theme);
            auto pm = win311::progman::program_manager::create(*m_installation, *m_theme, ui.renderer());
            if (!pm) {
                m_error = pm.error();
                return;
            }
            m_progman = std::move(*pm);
            nkx::ui::set_menu_painter(toolkit(), &m_progman->menu_painter());
            nkx::ui::set_control_painter(toolkit(), &m_progman->control_painter());
            nkx::ui::set_window_painter(toolkit(), &m_progman->window_painter());
            if (auto calc = win311::apps::calculator::create(*m_installation, *m_theme, ui.renderer())) {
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
            const int calc_slot = m_progman->window_rect().empty() ? 1 : 0; // after Program Manager's icon
            if (m_calc) {
                if (m_calc_requested) {
                    m_calc_requested = false;
                    m_calc->open(toolkit());
                }
                m_calc->desktop_mouse(toolkit(), calc_slot);
                m_progman->set_active(!m_calc->is_open() || !nkx::ui::is_active(toolkit(), "Calculator"));
            }
            if (m_cursors) {
                m_cursors->show(m_progman->cursor_at(nkx::input(ctx).mouse_position()));
            }

            nkx_window(ctx, win311::progman::program_manager::desktop_name, screen,
                       window_flags::background | window_flags::no_scrollbar) {
                win311::look::fill(nkx::canvas(ctx), {0, 0, win311::look::screen_width, win311::look::screen_height},
                                   m_theme->color(win311::res::sys_color::background));
                m_progman->paint_desktop(ctx);
                if (m_calc) {
                    m_calc->paint_desktop(ctx, calc_slot);
                }
            }
            if (const win311::look::irect r = m_progman->window_rect(); !r.empty()) {
                nkx::set_window_bounds(ctx, win311::progman::program_manager::window_name, r.nk());
                nkx_window(ctx, win311::progman::program_manager::window_name, r.nk(), window_flags::no_scrollbar) {
                    m_progman->paint(ctx);
                }
            }
            // The applications: toolkit framed windows
            if (m_calc) {
                m_calc->build(toolkit());
            }
            // The menus: the toolkit draws them above every window, with Windows 3.1's painter
            m_progman->declare_menus(toolkit());
            m_progman->dialogs(toolkit());
            if (m_progman->quit_requested()) {
                quit(); // Exit Windows: OK
            }
        }

        void teardown() noexcept override {
            nkx::ui::set_menu_painter(toolkit(), nullptr);
            nkx::ui::set_control_painter(toolkit(), nullptr);
            nkx::ui::set_window_painter(toolkit(), nullptr);
            m_cursors.reset();
            m_calc.reset();
            m_progman.reset();
            if (m_theme) {
                m_theme->release();
            }
        }

    private:
        std::optional<win311::res::installation> m_installation;
        std::unique_ptr<win311::look::theme> m_theme;
        std::unique_ptr<win311::progman::program_manager> m_progman;
        std::unique_ptr<win311::apps::calculator> m_calc;
        bool m_calc_requested{false};
        std::optional<win311::look::cursors> m_cursors;
        std::string m_error;
};

SDLPP_MAIN(win311_app)
