/**
 * @file test_sdl3_backend.cc
 * @brief Unit tests for nuklearpp SDL3 backend (nuklearpp_sdl3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/backend/sdl3.hh>

TEST_SUITE("nuklearpp_sdl3_backend") {
    TEST_CASE("sdl3 backend lifecycle") {
        bool sdl_init_ok = SDL_Init(SDL_INIT_VIDEO);
        CHECK(sdl_init_ok);

        if (sdl_init_ok) {
            SDL_Window* win = SDL_CreateWindow("Backend Test Window", 800, 600, 0);
            CHECK(win != nullptr);

            if (win) {
                SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
                CHECK(ren != nullptr);

                if (ren) {
                    struct nk_allocator alloc = nk_sdl_allocator();
                    struct nk_context* ctx = nk_sdl_init(win, ren, alloc);
                    CHECK(ctx != nullptr);

                    if (ctx) {
                        nk_sdl_style_set_debug_font(ctx);

                        if (nk_begin(ctx, "SDL3 Test", nk_rect(50, 50, 200, 200), NK_WINDOW_BORDER)) {
                            nk_layout_row_dynamic(ctx, 30, 1);
                            nk_label(ctx, "SDL3 Backend Works", NK_TEXT_LEFT);
                        }
                        nk_end(ctx);

                        nk_sdl_render(ctx, NK_ANTI_ALIASING_ON);

                        nk_sdl_shutdown(ctx);
                    }
                    SDL_DestroyRenderer(ren);
                }
                SDL_DestroyWindow(win);
            }
            SDL_Quit();
        }
    }
}
