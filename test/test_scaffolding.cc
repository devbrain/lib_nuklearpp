#include <doctest/doctest.h>
#include <nuklearpp/nuklearpp.hh>

TEST_SUITE("scaffolding") {
    TEST_CASE("version check") {
        CHECK(!nuklearpp::version().empty());
        CHECK(nuklearpp::version() == "0.1.0");
    }

    TEST_CASE("expected error type check") {
        nuklearpp::expected<int, nuklearpp::error_type> exp = 42;
        CHECK(exp.has_value());
        CHECK(*exp == 42);

        nuklearpp::result res = {};
        CHECK(res.has_value());
    }

    TEST_CASE("nuklear and sdl3 backend integration") {
        // Initialize SDL with dummy driver
        bool sdl_init_ok = SDL_Init(SDL_INIT_VIDEO);
        CHECK(sdl_init_ok);

        if (sdl_init_ok) {
            SDL_Window* win = SDL_CreateWindow("Test Window", 800, 600, 0);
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

                        // Test basic Nuklear window layout
                        if (nk_begin(ctx, "Test", nk_rect(50, 50, 200, 200), NK_WINDOW_BORDER)) {
                            nk_layout_row_dynamic(ctx, 30, 1);
                            nk_label(ctx, "Hello from Nuklear Scaffolding", NK_TEXT_LEFT);
                        }
                        nk_end(ctx);

                        // Test backend render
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
