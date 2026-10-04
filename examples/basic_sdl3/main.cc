/**
 * @file main.cc
 * @brief Modern SDL3 example with App callbacks using Nuklear
 */

#define SDL_MAIN_USE_CALLBACKS 1
#include <nuklearpp/backend/sdl3_main.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/backend/sdl3.hh>

#include <memory>

struct AppState {
    SDL_Window* window{nullptr};
    SDL_Renderer* renderer{nullptr};
    struct nk_context* ctx{nullptr}; // owned by the SDL3 backend (nk_sdl_init / nk_sdl_shutdown)
    struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f};
    int counter{0};
    float slider_value{50.0f};
};

/**
 * @brief Builds the GUI for one frame
 * @return true if the user asked to exit
 */
static bool draw_ui(nk::context_ref ctx, AppState& app) {
    using nk::window_flags;

    constexpr auto style = window_flags::border | window_flags::movable | window_flags::scalable |
                           window_flags::minimizable | window_flags::title;

    // nk_end runs when `win` goes out of scope, on every path (including the early return below)
    if (auto win = nk::window (ctx, "Nuklear Modern App", nk_rect(50, 50, 340, 300), style)) {
        nk_row(ctx, 28, 1) {
            nk_label(ctx, "Nuklear with SDL3 App Callbacks", NK_TEXT_CENTERED);
        }

        nk_row(ctx, 24, 1) {
            nk_labelf(ctx, NK_TEXT_LEFT, "Library Version: %.*s",
                      static_cast<int>(nk::version().size()),
                      nk::version().data());
        }

        nk_row(ctx, 30, 2) {
            if (nk_button_label(ctx, "Increment")) {
                app.counter++;
            }
            if (nk_button_label(ctx, "Reset")) {
                app.counter = 0;
            }
        }

        nk_row(ctx, 24, 1) {
            nk_labelf(ctx, NK_TEXT_LEFT, "Counter value: %d", app.counter);
        }

        // A row is one line: the slider and its value label get a row each
        nk_row(ctx, 25, 1) {
            nk_slider_float(ctx, 0.0f, &app.slider_value, 100.0f, 1.0f);
        }
        nk_row(ctx, 25, 1) {
            nk_labelf(ctx, NK_TEXT_LEFT, "Slider: %.1f", static_cast<double>(app.slider_value));
        }

        nk_row(ctx, 32, 1) {
            if (nk_button_label(ctx, "Exit Application")) {
                return true; // ends the row and the window on the way out
            }
        }
    }
    return false;
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    SDL_SetAppMetadata("Nuklear SDL3 App", "1.0", "org.neutrino.nuklearpp.example");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    auto app = std::make_unique<AppState>();

    if (!SDL_CreateWindowAndRenderer("Nuklear++ SDL3 App Callbacks Demo", 800, 600,
                                     SDL_WINDOW_RESIZABLE, &app->window, &app->renderer)) {
        SDL_Log("Failed to create window and renderer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    app->ctx = nk_sdl_init(app->window, app->renderer, nk_sdl_allocator());
    if (!app->ctx) {
        SDL_Log("Failed to initialize Nuklear SDL3 backend");
        return SDL_APP_FAILURE;
    }

    nk_sdl_style_set_debug_font(app->ctx);
    nk_input_begin(app->ctx);

    *appstate = app.release();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE) {
        return SDL_APP_SUCCESS;
    }

    SDL_ConvertEventToRenderCoordinates(app->renderer, event);
    nk_sdl_handle_event(app->ctx, event);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    nk_input_end(app->ctx);

    if (draw_ui(nk::context_ref(app->ctx), *app)) {
        return SDL_APP_SUCCESS;
    }

    // Render frame
    SDL_SetRenderDrawColorFloat(app->renderer, app->background.r, app->background.g,
                                app->background.b, app->background.a);
    SDL_RenderClear(app->renderer);

    nk_sdl_render(app->ctx, NK_ANTI_ALIASING_ON);
    nk_sdl_update_TextInput(app->ctx);

    SDL_RenderPresent(app->renderer);

    nk_input_begin(app->ctx);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    if (appstate) {
        auto* app = static_cast<AppState*>(appstate);
        if (app->ctx) {
            nk_input_end(app->ctx);
            nk_sdl_shutdown(app->ctx);
        }
        if (app->renderer) {
            SDL_DestroyRenderer(app->renderer);
        }
        if (app->window) {
            SDL_DestroyWindow(app->window);
        }
        delete app;
    }
}
