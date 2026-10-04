/**
 * @file test_sdl3_backend.cc
 * @brief Unit tests for nuklearpp SDL3 backend (nuklearpp_sdl3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/backend/sdl3.hh>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {
    /// A software renderer drawing into a surface: no window or video driver needed
    struct software_renderer {
        SDL_Surface* target = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_RGBA32);
        SDL_Renderer* renderer = target ? SDL_CreateSoftwareRenderer(target) : nullptr;

        software_renderer() = default;
        ~software_renderer() {
            if (renderer) SDL_DestroyRenderer(renderer);
            if (target) SDL_DestroySurface(target);
        }
        software_renderer(const software_renderer&) = delete;
        software_renderer& operator=(const software_renderer&) = delete;
    };

    std::vector<std::uint8_t> checker(int w, int h) {
        std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w * h * 4));
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            rgba[i] = 255;
            rgba[i + 3] = 255;
        }
        return rgba;
    }
}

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

    TEST_CASE("texture::from_pixels: size, and images that carry it") {
        software_renderer sw;
        REQUIRE(sw.renderer != nullptr);
        const auto pixels = checker(4, 2);
        auto made = nkx::sdl3::texture::from_pixels(sw.renderer, 4, 2, pixels);
        REQUIRE(made.has_value());
        const nkx::sdl3::texture& tex = *made;
        CHECK(static_cast<bool>(tex));
        CHECK(tex.width() == 4);
        CHECK(tex.height() == 2);

        const struct nk_image whole = tex.image();
        CHECK(whole.handle.ptr == tex.native());
        CHECK(whole.w == 4);
        CHECK(whole.h == 2);
        CHECK(whole.region[2] == 4);
        CHECK(whole.region[3] == 2);

        const struct nk_image part = tex.sub_image(nk_rect(1, 0, 2, 2));
        CHECK(part.region[0] == 1);
        CHECK(part.region[2] == 2);
        CHECK(part.w == 4); // the texture's size, for Nuklear's texture coordinates

        const struct nk_nine_slice slice = tex.nine_slice(1, 0, 1, 0);
        CHECK(slice.img.handle.ptr == tex.native());
        CHECK(slice.l == 1);
        CHECK(slice.r == 1);
    }

    TEST_CASE("texture::from_pixels rejects a wrong pixel count") {
        software_renderer sw;
        REQUIRE(sw.renderer != nullptr);
        const auto pixels = checker(2, 2);
        const auto made = nkx::sdl3::texture::from_pixels(sw.renderer, 4, 2, pixels);
        REQUIRE_FALSE(made.has_value());
        INFO(made.error());
        CHECK(made.error().find("16 bytes") != std::string::npos);
    }

    TEST_CASE("texture::load: a BMP file, and an error naming a missing file") {
        software_renderer sw;
        REQUIRE(sw.renderer != nullptr);
        const std::filesystem::path file = std::filesystem::temp_directory_path() / "nuklearpp_texture_test.bmp";
        {
            auto pixels = checker(5, 3);
            SDL_Surface* surface = SDL_CreateSurfaceFrom(5, 3, SDL_PIXELFORMAT_RGBA32, pixels.data(), 5 * 4);
            REQUIRE(surface != nullptr);
            REQUIRE(SDL_SaveBMP(surface, file.string().c_str()));
            SDL_DestroySurface(surface);
        }
        auto loaded = nkx::sdl3::texture::load(sw.renderer, file.string(), {.scaling = nkx::sdl3::scale_mode::nearest});
        std::filesystem::remove(file);
        REQUIRE(loaded.has_value());
        CHECK(loaded->width() == 5);
        CHECK(loaded->height() == 3);
        SDL_ScaleMode mode = SDL_SCALEMODE_LINEAR;
        REQUIRE(SDL_GetTextureScaleMode(loaded->native(), &mode));
        CHECK(mode == SDL_SCALEMODE_NEAREST);

        const auto missing = nkx::sdl3::texture::load(sw.renderer, "no/such/image.png");
        REQUIRE_FALSE(missing.has_value());
        CHECK(missing.error().find("no/such/image.png") != std::string::npos);
    }

    TEST_CASE("texture: moving keeps the SDL texture (and its images) alive") {
        software_renderer sw;
        REQUIRE(sw.renderer != nullptr);
        const auto pixels = checker(2, 2);
        nkx::sdl3::texture first = std::move(*nkx::sdl3::texture::from_pixels(sw.renderer, 2, 2, pixels));
        const struct nk_image img = first.image();
        nkx::sdl3::texture second = std::move(first);
        CHECK_FALSE(static_cast<bool>(first));
        CHECK(first.width() == 0);
        CHECK(second.native() == img.handle.ptr);
        nkx::sdl3::texture third;
        third = std::move(second);
        CHECK(third.native() == img.handle.ptr);
        CHECK(third.width() == 2);
    }

    TEST_CASE("system_cursors loads placeholders that tell requests apart, and unloads them") {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float { return static_cast<float>(len) * 8.0f; };
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        {
            nkx::sdl3::system_cursors cursors{nkx::context_ref(&ctx)};
            for (const nk_cursor* loaded : ctx.style.cursors) {
                CHECK(loaded != nullptr);
            }
            ctx.style.cursor_active = ctx.style.cursors[NK_CURSOR_TEXT];
            CHECK(nkx::wanted_cursor(nkx::context_ref(&ctx)) == nkx::cursor::text);
            CHECK_FALSE(ctx.style.cursor_visible); // placeholders are never drawn
        }
        for (const nk_cursor* loaded : ctx.style.cursors) {
            CHECK(loaded == nullptr);
        }
        CHECK(ctx.style.cursor_active == nullptr);
        nk_free(&ctx);

        static_assert(nkx::sdl3::system_cursors::system_kind(nkx::cursor::text) == SDL_SYSTEM_CURSOR_TEXT);
        static_assert(nkx::sdl3::system_cursors::system_kind(nkx::cursor::resize_top_right_down_left) ==
                      SDL_SYSTEM_CURSOR_NESW_RESIZE);
        static_assert(nkx::sdl3::system_cursors::system_kind(nkx::cursor::arrow) == SDL_SYSTEM_CURSOR_DEFAULT);
    }
}
