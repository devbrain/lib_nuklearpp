/**
 * @file main.cc
 * @brief Basic SDL3 example using Nuklear scaffolding
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdl3.hh>
#include <iostream>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    std::cout << "Starting Nuklear + SDL3 example (nuklearpp "
              << nuklearpp::version() << ")...\n";

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "Failed to init SDL: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("Nuklear SDL3 Scaffolding Demo", 800, 600, SDL_WINDOW_RESIZABLE);
    if (!window) {
        std::cerr << "Failed to create window: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        std::cerr << "Failed to create renderer: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    struct nk_context* ctx = nk_sdl_init(window, renderer, nk_sdl_allocator());
    if (!ctx) {
        std::cerr << "Failed to init Nuklear SDL3 backend\n";
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    nk_sdl_style_set_debug_font(ctx);

    bool running = true;
    while (running) {
        SDL_Event evt;
        nk_input_begin(ctx);
        while (SDL_PollEvent(&evt)) {
            if (evt.type == SDL_EVENT_QUIT) {
                running = false;
            }
            nk_sdl_handle_event(ctx, &evt);
        }
        nk_input_end(ctx);

        // Simple GUI window
        if (nk_begin(ctx, "Demo", nk_rect(50, 50, 300, 200),
                     NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_TITLE)) {
            nk_layout_row_dynamic(ctx, 30, 1);
            nk_label(ctx, "Nuklear C++20 Scaffolding", NK_TEXT_CENTERED);

            if (nk_button_label(ctx, "Quit")) {
                running = false;
            }
        }
        nk_end(ctx);

        SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
        SDL_RenderClear(renderer);

        nk_sdl_render(ctx, NK_ANTI_ALIASING_ON);

        SDL_RenderPresent(renderer);
    }

    nk_sdl_shutdown(ctx);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
