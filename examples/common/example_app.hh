#pragma once

/**
 * @file example_app.hh
 * @brief The application loop every example shares: a window, a renderer and an nkx::sdlpp::context
 *
 * An example derives from examples::app and writes only its UI:
 *
 * @code
 * class hello_app : public examples::app {
 *     public:
 *         hello_app() : app({.title = "Hello", .width = 800, .height = 600}) {}
 *     protected:
 *         void build(nkx::context_ref ctx) override {
 *             nkx_window(ctx, "Hello", nk_rect(50, 50, 200, 100), nkx::window_flags::title) {
 *                 nkx_row(ctx, 30, 1) { nkx::label(ctx, "Hello, world"); }
 *             }
 *         }
 * };
 * SDLPP_MAIN(hello_app)
 * @endcode
 *
 * Nuklear's input frame spans the events between two renders: input opens after a render and closes before the
 * next UI is built. ESC quits.
 *
 * Setting NKX_EXAMPLE_SCREENSHOT=<file.bmp> saves the window's contents after a few frames and quits (the frame
 * number is NKX_EXAMPLE_SCREENSHOT_FRAME, 5 by default): handy for smoke tests and documentation.
 */

#include <sdlpp/app/game_application.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>

#include <cstdlib>
#include <memory>
#include <string>

namespace examples {
    struct app_config {
        const char* title = "nuklearpp example";
        int width = 1280;
        int height = 800;
        struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f}; ///< behind the windows
    };

    class app : public sdlpp::game_application {
        public:
            explicit app(app_config config)
                : m_config(config) {
            }

        protected:
            /// Once, after the context exists: load fonts, textures, cursors
            virtual void setup(nkx::sdlpp::context& ui) { (void)ui; }

            /// Every frame: the whole UI
            virtual void build(nkx::context_ref ctx) = 0;

            /// Every frame, after the UI is built and before it is rendered (for example to set the cursor)
            virtual void before_render(nkx::context_ref ctx) { (void)ctx; }

            /// At exit: release everything that belongs to the context or the renderer (fonts, textures, cursors)
            virtual void teardown() noexcept {}

            /// The backend context (valid from setup() to teardown())
            [[nodiscard]] nkx::sdlpp::context& ui() noexcept { return *m_ui; }

        private:
            sdlpp::window_config get_window_config() final {
                return {m_config.title, m_config.width, m_config.height, sdlpp::window_flags::resizable, 60};
            }

            void on_ready() final {
                auto made = nkx::sdlpp::context::create(get_renderer(), {.window = &get_window()});
                if (!made) {
                    SDL_Log("%s", made.error().c_str());
                    quit();
                    return;
                }
                m_ui = std::move(*made);
                setup(*m_ui);
                m_ui->begin_input();
            }

            void handle_event(const sdlpp::event& e) final {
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

            void on_update(float) final {
                if (!m_ui) {
                    return;
                }
                m_ui->end_input();
                build(m_ui->ref());
            }

            void on_render(sdlpp::renderer& r) final {
                if (!m_ui) {
                    return;
                }
                const struct nk_colorf& bg = m_config.background;
                SDL_SetRenderDrawColorFloat(r.get(), bg.r, bg.g, bg.b, bg.a);
                SDL_RenderClear(r.get());
                before_render(m_ui->ref());
                if (auto drawn = m_ui->render(); !drawn) {
                    SDL_Log("%s", drawn.error().c_str());
                }
                take_screenshot(r);
                r.present();
                m_ui->begin_input();
            }

            void on_quit() noexcept final {
                if (m_ui) {
                    teardown();
                }
                m_ui.reset(); // before lib_sdlpp destroys the renderer
            }

            /// NKX_EXAMPLE_SCREENSHOT: saves the frame and quits, once the chosen frame is reached
            void take_screenshot(sdlpp::renderer& r) {
                const char* path = std::getenv("NKX_EXAMPLE_SCREENSHOT");
                if (path == nullptr) {
                    return;
                }
                const char* frame = std::getenv("NKX_EXAMPLE_SCREENSHOT_FRAME");
                const int wanted = frame != nullptr ? std::atoi(frame) : 5;
                if (++m_frames < wanted) {
                    return;
                }
                if (SDL_Surface* shot = SDL_RenderReadPixels(r.get(), nullptr)) {
                    if (!SDL_SaveBMP(shot, path)) {
                        SDL_Log("can't save %s: %s", path, SDL_GetError());
                    }
                    SDL_DestroySurface(shot);
                }
                quit();
            }

            app_config m_config;
            std::unique_ptr<nkx::sdlpp::context> m_ui;
            int m_frames = 0;
    };
}
