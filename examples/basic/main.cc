/**
 * @file main.cc
 * @brief The smallest nuklearpp application: a window with labels, buttons and a slider, on the lib_sdlpp backend
 */

#include <sdlpp/app/entry_point.hh>
#include <sdlpp/app/game_application.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>

#include <memory>

struct AppState {
    int counter{0};
    float slider_value{50.0f};
};

/**
 * @brief Builds the GUI for one frame
 * @return true if the user asked to exit
 */
static bool draw_ui(nkx::context_ref ctx, AppState& app) {
    using nkx::window_flags;

    constexpr auto style = window_flags::border | window_flags::movable | window_flags::scalable |
                           window_flags::minimizable | window_flags::title;

    // nk_end runs when `win` goes out of scope, on every path (including the early return below)
    nkx_window(ctx, "Nuklear Modern App", nk_rect(50, 50, 340, 300), style) {
        nkx_row(ctx, 28, 1) {
            nkx::label(ctx, {.align = nkx::align::center}, "Nuklear on lib_sdlpp");
        }

        nkx_row(ctx, 24, 1) {
            nkx::label(ctx, "Library Version: ", nkx::version());
        }

        nkx_row(ctx, 30, 2) {
            if (nkx::button(ctx, "Increment")) {
                app.counter++;
            }
            if (nkx::button(ctx, "Reset")) {
                app.counter = 0;
            }
        }

        nkx_row(ctx, 24, 1) {
            nkx::label(ctx, "Counter value: ", app.counter);
        }

        // The slider fills the line; its value gets a fixed 110 px column on the right
        nkx_row(ctx, 25, nkx::fill, nkx::px(110)) {
            nkx::slider(ctx, app.slider_value, 0, 100, 1);
            nkx::label(ctx, {.align = nkx::align::right}, "Slider: ", nkx::fixed(app.slider_value, 1));
        }

        nkx_row(ctx, 32, 1) {
            if (nkx::button(ctx, "Exit Application")) {
                return true; // ends the row and the window on the way out
            }
        }
    }
    return false;
}

/// lib_sdlpp's application loop: Nuklear's input frame spans the events between two renders
class basic_app : public sdlpp::game_application {
    protected:
        sdlpp::window_config get_window_config() override {
            return {"Nuklear++ basic example", 800, 600, sdlpp::window_flags::resizable, 60};
        }

        void on_ready() override {
            auto made = nkx::sdlpp::context::create(get_renderer(), {.window = &get_window()});
            if (!made) {
                SDL_Log("%s", made.error().c_str());
                quit();
                return;
            }
            m_ui = std::move(*made);
            m_ui->begin_input();
        }

        void handle_event(const sdlpp::event& e) override {
            if (!m_ui) {
                return;
            }
            if (e.type() == sdlpp::event_type::key_down && e.raw().key.key == SDLK_ESCAPE) {
                quit();
                return;
            }
            SDL_Event raw = e.raw();
            SDL_ConvertEventToRenderCoordinates(get_renderer().get(), &raw);
            m_ui->handle_sdl_event(raw);
        }

        void on_update(float) override {
            if (!m_ui) {
                return;
            }
            m_ui->end_input();
            if (draw_ui(m_ui->ref(), m_app)) {
                quit();
            }
        }

        void on_render(sdlpp::renderer& r) override {
            if (!m_ui) {
                return;
            }
            SDL_SetRenderDrawColorFloat(r.get(), 0.10f, 0.18f, 0.24f, 1.0f);
            SDL_RenderClear(r.get());
            if (auto drawn = m_ui->render(); !drawn) {
                SDL_Log("%s", drawn.error().c_str());
            }
            r.present();
            m_ui->begin_input();
        }

        void on_quit() noexcept override {
            m_ui.reset(); // before lib_sdlpp destroys the renderer
        }

    private:
        AppState m_app;
        std::unique_ptr<nkx::sdlpp::context> m_ui;
};

SDLPP_MAIN(basic_app)
