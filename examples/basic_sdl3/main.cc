/**
 * @file main.cc
 * @brief Modern SDL3 example with App callbacks using Nuklear
 */

#define SDL_MAIN_USE_CALLBACKS 1
#include <nuklearpp/backend/sdl3_main.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdl3.hh>

#include <memory>

struct AppState {
    SDL_Window* window{nullptr};
    SDL_Renderer* renderer{nullptr};
    struct nk_context* ctx{nullptr};
    struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f};
    int counter{0};
    float slider_value{50.0f};
};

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

    // Build Nuklear GUI
    if (nk_begin(app->ctx, "Nuklear Modern App", nk_rect(50, 50, 340, 300),
                 NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE |
                 NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE)) {
        nk_layout_row_dynamic(app->ctx, 28, 1);
        nk_label(app->ctx, "Nuklear with SDL3 App Callbacks", NK_TEXT_CENTERED);

        nk_layout_row_dynamic(app->ctx, 24, 1);
        nk_labelf(app->ctx, NK_TEXT_LEFT, "Library Version: %.*s",
                  static_cast<int>(nuklearpp::version().size()),
                  nuklearpp::version().data());

        nk_layout_row_dynamic(app->ctx, 30, 2);
        if (nk_button_label(app->ctx, "Increment")) {
            app->counter++;
        }
        if (nk_button_label(app->ctx, "Reset")) {
            app->counter = 0;
        }

        nk_layout_row_dynamic(app->ctx, 24, 1);
        nk_labelf(app->ctx, NK_TEXT_LEFT, "Counter value: %d", app->counter);

        nk_layout_row_dynamic(app->ctx, 25, 1);
        nk_slider_float(app->ctx, 0.0f, &app->slider_value, 100.0f, 1.0f);
        nk_labelf(app->ctx, NK_TEXT_LEFT, "Slider: %.1f", static_cast<double>(app->slider_value));

        nk_layout_row_dynamic(app->ctx, 32, 1);
        if (nk_button_label(app->ctx, "Exit Application")) {
            nk_end(app->ctx);
            return SDL_APP_SUCCESS;
        }
    }
    nk_end(app->ctx);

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
