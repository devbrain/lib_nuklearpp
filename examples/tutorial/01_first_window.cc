/**
 * @file 01_first_window.cc
 * @brief Tutorial, chapter 1: the frame loop written out by hand, and a first window with a button
 *
 * See docs/tutorial/01-first-window.md.
 */

#include <nuklearpp/nuklearpp.hh>          // the wrapper: windows, rows, widgets
#include <nuklearpp/backend/sdlpp.hh>      // the backend: SDL events in, triangles out

#include <sdlpp/core/core.hh>
#include <sdlpp/core/sdl_main.hh>
#include <sdlpp/events/events.hh>
#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/window.hh>

#include <cstdlib>

int main(int, char**) {
    // 1. SDL: a window and a renderer to draw into it
    const sdlpp::init sdl(sdlpp::init_flags::video);
    auto window = sdlpp::window::create("Chapter 1: a first window", 640, 480, sdlpp::window_flags::resizable);
    if (!window) {
        SDL_Log("%s", window.error().c_str());
        return EXIT_FAILURE;
    }
    auto renderer = sdlpp::renderer::create(*window);
    if (!renderer) {
        SDL_Log("%s", renderer.error().c_str());
        return EXIT_FAILURE;
    }

    // 2. The UI context: Nuklear's state, fed by SDL events and drawn with the renderer
    auto ui = nkx::sdlpp::context::create(*renderer, {.window = &*window});
    if (!ui) {
        SDL_Log("%s", ui.error().c_str());
        return EXIT_FAILURE;
    }

    // 3. The application's own state: Nuklear doesn't keep it for us
    int clicks = 0;
    bool running = true;

    // 4. The frame loop: input, build, draw, again and again
    while (running) {
        // Input: every event since the last frame
        (*ui)->begin_input();
        while (auto event = sdlpp::event_queue::poll()) {
            if (event->type() == sdlpp::event_type::quit) { // the window's close button
                running = false;
            }
            (*ui)->handle_event(*event);
        }
        (*ui)->end_input();

        // Build: describe the whole UI, as it is now
        const nkx::context_ref ctx = (*ui)->ref();
        nkx_window(ctx, "Hello", nkx::rect(40, 40, 260, 160),
                   nkx::window_flags::title | nkx::window_flags::border | nkx::window_flags::movable) {
            nkx_row(ctx, 30, 1) {
                nkx::label(ctx, "You clicked ", clicks, " times");
            }
            nkx_row(ctx, 30, 1) {
                if (nkx::button(ctx, "Click me")) {
                    ++clicks;
                }
            }
        }

        // Draw: clear the screen, let the context draw what was built, show it
        (void)renderer->set_draw_color(sdlpp::color{30, 40, 50, 255});
        (void)renderer->clear();
        if (auto drawn = (*ui)->render(); !drawn) {
            SDL_Log("%s", drawn.error().c_str());
        }
        (void)renderer->present();
        SDL_Delay(16); // about 60 frames a second

#ifdef NKX_TUTORIAL_SCREENSHOTS // (for this repository's documentation, not part of the lesson)
        static int frame = 0;
        if (const char* shot = std::getenv("NKX_EXAMPLE_SCREENSHOT"); shot != nullptr && ++frame == 5) {
            if (SDL_Surface* s = SDL_RenderReadPixels(renderer->get(), nullptr)) {
                SDL_SaveBMP(s, shot);
                SDL_DestroySurface(s);
            }
            running = false;
        }
#endif
    }
    // `ui` is destroyed before `renderer` and `window` (reverse order of creation), as it must be
    return EXIT_SUCCESS;
}
