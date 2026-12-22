/**
 * @file test_sdlpp_backend.cc
 * @brief Unit tests for the lib_sdlpp backend: context, input, rendering, fonts, textures, cursors
 *
 * Everything runs on SDL's software renderer drawing into a surface: no window or video driver needed.
 */

#include <doctest/doctest.h>
#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/backend/sdlpp_input.hh>
#include <nuklearpp/nuklearpp.hh>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <sdlpp/core/core.hh>
#include <sdlpp/video/surface.hh>

namespace {
    /// A software renderer on a W x H surface, and a backend context on it
    struct headless {
        std::unique_ptr <sdlpp::surface> target;
        std::unique_ptr <sdlpp::renderer> renderer;
        std::unique_ptr <nkx::sdlpp::context> ui;

        explicit headless(int w = 400, int h = 300, nkx::sdlpp::context_options options = {}) {
            auto surface = sdlpp::surface::create_rgb(w, h, sdlpp::pixel_format_enum::RGBA8888);
            REQUIRE(surface.has_value());
            target = std::make_unique <sdlpp::surface>(std::move(*surface));
            auto made = sdlpp::renderer::create_software(target->get());
            REQUIRE(made.has_value());
            renderer = std::make_unique <sdlpp::renderer>(std::move(*made));
            auto context = nkx::sdlpp::context::create(*renderer, options);
            REQUIRE(context.has_value());
            ui = std::move(*context);
        }

        /// The color at (x, y) after the last present
        [[nodiscard]] nk_color pixel(int x, int y) const {
            Uint8 r = 0, g = 0, b = 0, a = 0;
            SDL_ReadSurfacePixel(target->get(), x, y, &r, &g, &b, &a);
            return nk_color{r, g, b, a};
        }

        template<typename Body>
        void frame(Body&& body) {
            ui->begin_input();
            ui->end_input();
            body(ui->ref());
            SDL_SetRenderDrawColor(renderer->get(), 0, 0, 0, 255);
            SDL_RenderClear(renderer->get());
            const auto drawn = ui->render();
            CHECK(drawn.has_value());
            SDL_RenderPresent(renderer->get());
        }
    };

    SDL_Event event_of(SDL_EventType type) {
        SDL_Event e;
        std::memset(&e, 0, sizeof(e));
        e.type = type;
        return e;
    }

    [[nodiscard]] bool same(nk_color a, nk_color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

    /// onyx_font's test fonts (fetched with it), or an empty path
    std::filesystem::path testdata(const char* file) {
#ifdef NUKLEARPP_ONYX_FONT_TESTDATA_DIR
        const std::filesystem::path p = std::filesystem::path(NUKLEARPP_ONYX_FONT_TESTDATA_DIR) / file;
        return std::filesystem::exists(p) ? p : std::filesystem::path{};
#else
        (void)file;
        return {};
#endif
    }
}

namespace {
    /// The height of the built-in font the build chose (NUKLEARPP_SDLPP_DEFAULT_FONT)
    [[nodiscard]] float default_font_height() {
        const std::string_view name = NUKLEARPP_TEST_DEFAULT_FONT;
        if (name == "bios8x14") return 14.0f;
        if (name == "bios8x8") return 8.0f;
        if (name == "proggy") return 13.0f;
        return 16.0f; // bios8x16
    }
}

TEST_SUITE("nuklearpp_sdlpp_backend") {

    // The clipboard callbacks run inside Nuklear's C code, which an exception may not cross
    static_assert(noexcept(nkx::sdlpp::detail::copy_to_clipboard(nk_handle{}, nullptr, 0)));
    static_assert(noexcept(nkx::sdlpp::detail::paste_from_clipboard(nk_handle{}, nullptr)));

    TEST_CASE("a context owns its nk_context and starts with the built-in font") {
        headless h;
        REQUIRE(h.ui->default_font() != nullptr);
        CHECK(h.ui->native()->style.font == h.ui->default_font());
        CHECK(nkx::font_height(h.ui->ref()) == doctest::Approx(default_font_height()));
        CHECK(h.ui->ref().native() == h.ui->native());
        CHECK(h.ui->native()->userdata.ptr == nullptr); // left to the application
    }

    TEST_CASE("render draws shapes and text through the renderer, clipped to their window") {
        headless h;
        struct nk_rect label{};
        h.frame([&](nkx::context_ref ctx) {
            nkx_window(ctx, "W", nk_rect(10, 10, 200, 120), nkx::window_flags::border) {
                nkx_row(ctx, 30, 1) {
                    label = nkx::label(ctx, nk_rgb(255, 0, 0), "HELLO HELLO").bounds;
                }
            }
        });
        // The window's background is drawn where it is and nowhere else
        CHECK(same(h.pixel(150, 100), nkx::style(h.ui->ref()).window.fixed_background.data.color));
        CHECK(same(h.pixel(300, 250), nk_rgb(0, 0, 0)));
        // Text: red pixels inside the label's cell, from the font's atlas
        int red = 0;
        for (int y = static_cast<int>(label.y); y < static_cast<int>(label.y + label.h); ++y) {
            for (int x = static_cast<int>(label.x); x < static_cast<int>(label.x + label.w); ++x) {
                const nk_color c = h.pixel(x, y);
                red += (c.r > 200 && c.g < 60 && c.b < 60) ? 1 : 0;
            }
        }
        CHECK(red > 50);
    }

    TEST_CASE("snap_to_pixels puts filled rectangles on whole pixels at scale 2") {
        const auto red_square = [](bool snap) {
            headless h(40, 40, {.anti_aliasing = false, .snap_to_pixels = snap, .scale = 2.0f});
            h.frame([](nkx::context_ref ctx) {
                nkx_window(ctx, "W", nk_rect(0, 0, 20, 20), nkx::window_flags::no_scrollbar) {
                    nkx::canvas(ctx).fill_rect(nk_rect(5, 5, 1, 1), nk_rgb(255, 0, 0));
                }
            });
            return h.pixel(9, 10).r == 255 && h.pixel(9, 10).g == 0; // red spills left of device pixel 10
        };
        CHECK(red_square(false)); // Nuklear grows the rectangle by half a pixel up and left
        headless h(40, 40, {.anti_aliasing = false, .snap_to_pixels = true, .scale = 2.0f});
        h.frame([](nkx::context_ref ctx) {
            nkx_window(ctx, "W", nk_rect(0, 0, 20, 20), nkx::window_flags::no_scrollbar) {
                nkx::canvas(ctx).fill_rect(nk_rect(5, 5, 1, 1), nk_rgb(255, 0, 0));
            }
        });
        const auto red = [&](int x, int y) { return same(h.pixel(x, y), nk_rgb(255, 0, 0)); };
        CHECK(red(10, 10));
        CHECK(red(11, 11));
        CHECK_FALSE(red(9, 10));
        CHECK_FALSE(red(10, 9));
        CHECK_FALSE(red(12, 10));
        CHECK_FALSE(red(10, 12));
    }

    TEST_CASE("translucent shapes blend with what is under them; the renderer's blend mode is restored") {
        headless h(40, 40, {.anti_aliasing = false});
        SDL_SetRenderDrawBlendMode(h.renderer->get(), SDL_BLENDMODE_NONE);
        h.frame([](nkx::context_ref ctx) {
            nkx_window(ctx, "W", nk_rect(0, 0, 40, 40), nkx::window_flags::no_scrollbar) {
                const nkx::canvas c(ctx);
                c.fill_rect(nk_rect(10, 10, 10, 10), nk_rgb(255, 255, 255));
                c.fill_rect(nk_rect(10, 10, 10, 10), nk_rgba(0, 0, 0, 128)); // half black over white: gray
            }
        });
        const nk_color p = h.pixel(15, 15);
        CHECK(p.r > 100);
        CHECK(p.r < 160);
        SDL_BlendMode mode = SDL_BLENDMODE_BLEND;
        SDL_GetRenderDrawBlendMode(h.renderer->get(), &mode);
        CHECK(mode == SDL_BLENDMODE_NONE);
    }

    TEST_CASE("render restores the renderer's clip rect and clears the frame") {
        headless h;
        const SDL_Rect clip{5, 5, 50, 50};
        SDL_SetRenderClipRect(h.renderer->get(), &clip);
        h.frame([](nkx::context_ref ctx) {
            nkx_window(ctx, "W", nk_rect(0, 0, 100, 100), nkx::window_flags::border) {}
        });
        SDL_Rect after{};
        SDL_GetRenderClipRect(h.renderer->get(), &after);
        CHECK(after.x == 5);
        CHECK(after.w == 50);
        // The commands were cleared: a second render with no UI draws nothing
        CHECK(h.ui->render().has_value());
    }

    TEST_CASE("Ctrl+letters are the text shortcuts of nkx::text_shortcut, one table with the toolkit's (§28 review)") {
        headless h;
        nk_context* ctx = h.ui->native();
        for (const SDL_Keymod mod : {SDL_Keymod{SDL_KMOD_LCTRL}, SDL_Keymod{SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT},
                                     SDL_Keymod{SDL_KMOD_LCTRL | SDL_KMOD_LALT}})
        for (char32_t letter = U'A'; letter <= U'Z'; ++letter) {
            h.ui->begin_input();
            SDL_Event e = event_of(SDL_EVENT_KEY_DOWN);
            e.key.key = SDLK_A + (letter - U'A');
            e.key.mod = mod;
            e.key.down = true;
            (void)h.ui->handle_sdl_event(e);
            h.ui->end_input();
            // (with Shift too; with Alt none: nkx::text_edit_mods)
            const auto expected = nkx::text_edit_mods((mod & SDL_KMOD_ALT) != 0) ? nkx::text_shortcut(letter)
                                                                                 : std::nullopt;
            for (int k = NK_KEY_NONE + 1; k < NK_KEY_MAX; ++k) {
                if (k == NK_KEY_CTRL || k == NK_KEY_SHIFT) {
                    continue;
                }
                const bool down = ctx->input.keyboard.keys[k].down != 0;
                CHECK_MESSAGE(down == (expected && static_cast<int>(*expected) == k), "Ctrl+", static_cast<char>(letter));
            }
            h.ui->begin_input(); // (released)
            e.type = SDL_EVENT_KEY_UP;
            e.key.down = false;
            (void)h.ui->handle_sdl_event(e);
            h.ui->end_input();
        }
    }

    TEST_CASE("with Alt held the backend gives text fields no editing keys; a release still goes through (§28 review)") {
        headless h;
        nk_context* ctx = h.ui->native();
        h.ui->begin_input();
        SDL_Event e = event_of(SDL_EVENT_KEY_DOWN);
        e.key.key = SDLK_LEFT;
        e.key.mod = SDL_KMOD_LALT;
        e.key.down = true;
        (void)h.ui->handle_sdl_event(e);
        h.ui->end_input();
        CHECK(ctx->input.keyboard.keys[NK_KEY_LEFT].down == 0);
        h.ui->begin_input();
        e.key.mod = SDL_KMOD_NONE;
        (void)h.ui->handle_sdl_event(e); // without Alt: the field's
        h.ui->end_input();
        CHECK(ctx->input.keyboard.keys[NK_KEY_LEFT].down != 0);
        h.ui->begin_input();
        e.type = SDL_EVENT_KEY_UP;
        e.key.down = false;
        e.key.mod = SDL_KMOD_LALT; // released with Alt held: still released
        (void)h.ui->handle_sdl_event(e);
        h.ui->end_input();
        CHECK(ctx->input.keyboard.keys[NK_KEY_LEFT].down == 0);
    }

    TEST_CASE("a withheld press and its release in one frame send nothing: Nuklear would count them a press (§28 review)") {
        headless h;
        nk_context* ctx = h.ui->native();
        const auto tap = [&](SDL_Keycode k, SDL_Keymod mod) { // pressed and released in one input frame
            h.ui->begin_input();
            SDL_Event e = event_of(SDL_EVENT_KEY_DOWN);
            e.key.key = k;
            e.key.mod = mod;
            e.key.down = true;
            (void)h.ui->handle_sdl_event(e);
            e.type = SDL_EVENT_KEY_UP;
            e.key.down = false;
            (void)h.ui->handle_sdl_event(e);
            h.ui->end_input();
        };
        tap(SDLK_BACKSPACE, SDL_KMOD_LALT);
        CHECK_FALSE(nk_input_is_key_pressed(&ctx->input, NK_KEY_BACKSPACE)); // Alt+Backspace: the application's
        tap(SDLK_A, SDL_KMOD_NONE);
        CHECK_FALSE(nk_input_is_key_pressed(&ctx->input, NK_KEY_TEXT_SELECT_ALL)); // a typed "a": not Ctrl+A
        tap(SDLK_BACKSPACE, SDL_KMOD_NONE);
        CHECK(nk_input_is_key_pressed(&ctx->input, NK_KEY_BACKSPACE)); // a real tap still is one

        // Ctrl+Left pressed, Ctrl let go, Left released: neither stays down
        h.ui->begin_input();
        SDL_Event e = event_of(SDL_EVENT_KEY_DOWN);
        e.key.key = SDLK_LEFT;
        e.key.mod = SDL_KMOD_LCTRL;
        e.key.down = true;
        (void)h.ui->handle_sdl_event(e);
        h.ui->end_input();
        CHECK(ctx->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down != 0);
        h.ui->begin_input();
        e.type = SDL_EVENT_KEY_UP;
        e.key.down = false;
        e.key.mod = SDL_KMOD_NONE;
        (void)h.ui->handle_sdl_event(e);
        h.ui->end_input();
        CHECK(ctx->input.keyboard.keys[NK_KEY_TEXT_WORD_LEFT].down == 0);
        CHECK(ctx->input.keyboard.keys[NK_KEY_LEFT].down == 0);
    }

    TEST_CASE("mouse events are converted to the renderer's coordinates: a logical presentation's (§28.9)") {
        headless h(400, 300);
        REQUIRE(SDL_SetRenderLogicalPresentation(h.renderer->get(), 200, 150, SDL_LOGICAL_PRESENTATION_STRETCH));
        nk_context* ctx = h.ui->native();
        h.ui->begin_input();
        SDL_Event motion = event_of(SDL_EVENT_MOUSE_MOTION);
        motion.motion.x = 100.0f;
        motion.motion.y = 60.0f;
        CHECK(h.ui->handle_sdl_event(motion));
        h.ui->end_input();
        CHECK(ctx->input.mouse.pos.x == doctest::Approx(50.0f));
        CHECK(ctx->input.mouse.pos.y == doctest::Approx(30.0f));
    }

    TEST_CASE("SDL events become Nuklear input; both entries agree") {
        headless h;
        nk_context* ctx = h.ui->native();
        h.ui->begin_input();

        SDL_Event motion = event_of(SDL_EVENT_MOUSE_MOTION);
        motion.motion.x = 42.5f;
        motion.motion.y = 17.0f;
        CHECK(h.ui->handle_sdl_event(motion));

        SDL_Event press = event_of(SDL_EVENT_MOUSE_BUTTON_DOWN);
        press.button.button = SDL_BUTTON_LEFT;
        press.button.down = true;
        press.button.clicks = 2;
        press.button.x = 42.5f;
        press.button.y = 17.0f;
        CHECK(h.ui->handle_event(sdlpp::event(press))); // through lib_sdlpp's event type

        SDL_Event key = event_of(SDL_EVENT_KEY_DOWN);
        key.key.key = SDLK_BACKSPACE;
        key.key.down = true;
        CHECK(h.ui->handle_sdl_event(key));

        SDL_Event copy = event_of(SDL_EVENT_KEY_DOWN);
        copy.key.key = SDLK_C;
        copy.key.mod = SDL_KMOD_LCTRL;
        copy.key.down = true;
        CHECK(h.ui->handle_sdl_event(copy));

        SDL_Event text = event_of(SDL_EVENT_TEXT_INPUT);
        text.text.text = "h\xc3\xa9!"; // several characters in one event
        CHECK(h.ui->handle_sdl_event(text));

        SDL_Event wheel = event_of(SDL_EVENT_MOUSE_WHEEL);
        wheel.wheel.y = -1.0f;
        CHECK(h.ui->handle_sdl_event(wheel));

        SDL_Event other = event_of(SDL_EVENT_JOYSTICK_ADDED);
        CHECK_FALSE(h.ui->handle_sdl_event(other));
        h.ui->end_input();

        CHECK(ctx->input.mouse.pos.x == doctest::Approx(42.5f));
        CHECK(ctx->input.mouse.buttons[NK_BUTTON_LEFT].down);
        CHECK(ctx->input.mouse.buttons[NK_BUTTON_DOUBLE].down);
        CHECK(ctx->input.keyboard.keys[NK_KEY_BACKSPACE].down);
        CHECK(ctx->input.keyboard.keys[NK_KEY_COPY].down);
        CHECK(std::string(ctx->input.keyboard.text, static_cast<std::size_t>(ctx->input.keyboard.text_len)) ==
              "h\xc3\xa9!");
        CHECK(ctx->input.mouse.scroll_delta.y == doctest::Approx(-1.0f));
    }

    TEST_CASE("a host owning its nk_context feeds it with input_event, mapping the mouse itself") {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float { return static_cast<float>(len) * 8.0f; };
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        nkx::sdlpp::use_sdl_clipboard(&ctx);
        CHECK(ctx.clip.copy != nullptr);
        CHECK(ctx.clip.paste != nullptr);

        nkx::sdlpp::key_state keys;
        // The host's UI is drawn at half size, 10 pixels from the window's left
        const auto to_ui = [](float x, float y) { return nk_vec2((x - 10.0f) * 2.0f, y * 2.0f); };
        nk_input_begin(&ctx);
        SDL_Event motion = event_of(SDL_EVENT_MOUSE_MOTION);
        motion.motion.x = 30.0f;
        motion.motion.y = 5.0f;
        CHECK(nkx::sdlpp::input_event(&ctx, keys, motion, to_ui));
        SDL_Event press = event_of(SDL_EVENT_MOUSE_BUTTON_DOWN);
        press.button.button = SDL_BUTTON_RIGHT;
        press.button.down = true;
        press.button.x = 30.0f;
        press.button.y = 5.0f;
        CHECK(nkx::sdlpp::input_event(&ctx, keys, sdlpp::event(press), to_ui)); // through lib_sdlpp's event type
        SDL_Event shift = event_of(SDL_EVENT_KEY_DOWN);
        shift.key.key = SDLK_LSHIFT;
        shift.key.down = true;
        CHECK(nkx::sdlpp::input_event(&ctx, keys, shift, to_ui));
        SDL_Event letter = event_of(SDL_EVENT_KEY_DOWN);
        letter.key.key = SDLK_Q; // no text command: Nuklear doesn't read it
        letter.key.down = true;
        CHECK_FALSE(nkx::sdlpp::input_event(&ctx, keys, letter, to_ui));
        nk_input_end(&ctx);

        CHECK(ctx.input.mouse.pos.x == doctest::Approx(40.0f));
        CHECK(ctx.input.mouse.pos.y == doctest::Approx(10.0f));
        CHECK(ctx.input.mouse.buttons[NK_BUTTON_RIGHT].down);
        CHECK(ctx.input.mouse.buttons[NK_BUTTON_RIGHT].clicked_pos.x == doctest::Approx(40.0f));
        CHECK(ctx.input.keyboard.keys[NK_KEY_SHIFT].down);
        nk_free(&ctx);
    }

    TEST_CASE("the SDL clipboard: a copy takes the glyphs Nuklear selected, a paste goes in whole") {
        auto init = sdlpp::init(sdlpp::init_flags::video);
        if (!init) {
            MESSAGE("no video driver: the clipboard is not tested");
            return;
        }
        // Nuklear passes the selection's first glyph and its glyph count: "é", then a byte that starts nothing
        nkx::sdlpp::detail::copy_to_clipboard(nk_handle{}, "\xC3\xA9\xA9" "b", 1);
        CHECK(sdlpp::clipboard::get_text() == "\xC3\xA9");

        REQUIRE(sdlpp::clipboard::set_text("\xE2\x82\xAC" "1").has_value());
        nk_text_edit ed;
        nk_textedit_init_default(&ed);
        ed.mode = NK_TEXT_EDIT_MODE_INSERT;
        nkx::sdlpp::detail::paste_from_clipboard(nk_handle{}, &ed);
        CHECK(std::string_view(static_cast<const char*>(ed.string.buffer.memory.ptr), ed.string.buffer.allocated) ==
              "\xE2\x82\xAC" "1");
        CHECK(ed.cursor == 2);
        nk_textedit_undo(&ed);
        CHECK(ed.string.len == 0);
        nk_textedit_free(&ed);
    }

    TEST_CASE("key_state::release_all lets go of every key held, once") {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float { return static_cast<float>(len) * 8.0f; };
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        nkx::sdlpp::key_state keys;
        const auto to_ui = [](float x, float y) { return nk_vec2(x, y); };

        nk_input_begin(&ctx);
        SDL_Event backspace = event_of(SDL_EVENT_KEY_DOWN);
        backspace.key.key = SDLK_BACKSPACE;
        backspace.key.down = true;
        CHECK(nkx::sdlpp::input_event(&ctx, keys, backspace, to_ui));
        SDL_Event shift = event_of(SDL_EVENT_KEY_DOWN);
        shift.key.key = SDLK_LSHIFT;
        shift.key.down = true;
        CHECK(nkx::sdlpp::input_event(&ctx, keys, shift, to_ui));
        nk_input_end(&ctx);
        CHECK(ctx.input.keyboard.keys[NK_KEY_BACKSPACE].down);
        CHECK(ctx.input.keyboard.keys[NK_KEY_SHIFT].down);

        nk_input_begin(&ctx);
        keys.release_all(&ctx);
        nk_input_end(&ctx);
        CHECK_FALSE(ctx.input.keyboard.keys[NK_KEY_BACKSPACE].down);
        CHECK_FALSE(ctx.input.keyboard.keys[NK_KEY_SHIFT].down);
        CHECK(ctx.input.keyboard.keys[NK_KEY_BACKSPACE].clicked == 1);

        // Nothing held any more: a second call and a late release send nothing
        nk_input_begin(&ctx);
        keys.release_all(&ctx);
        SDL_Event up = event_of(SDL_EVENT_KEY_UP);
        up.key.key = SDLK_BACKSPACE;
        (void)nkx::sdlpp::input_event(&ctx, keys, up, to_ui);
        nk_input_end(&ctx);
        CHECK(ctx.input.keyboard.keys[NK_KEY_BACKSPACE].clicked == 0);
        nk_free(&ctx);
    }

    TEST_CASE("the scale option divides mouse positions") {
        headless h(400, 300, {.scale = 2.0f});
        h.ui->begin_input();
        SDL_Event motion = event_of(SDL_EVENT_MOUSE_MOTION);
        motion.motion.x = 100.0f;
        motion.motion.y = 60.0f;
        (void)h.ui->handle_sdl_event(motion);
        h.ui->end_input();
        CHECK(h.ui->native()->input.mouse.pos.x == doctest::Approx(50.0f));
        CHECK(h.ui->native()->input.mouse.pos.y == doctest::Approx(30.0f));
    }

    TEST_CASE("fonts: measured widths are the drawn advances; glyph UVs lie in the atlas") {
        headless h;
        auto loaded = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::cga_8x8);
        REQUIRE(loaded.has_value());
        const nk_user_font& f = **loaded;
        CHECK(f.height == doctest::Approx(8.0f));
        CHECK((*loaded)->is_bitmap());

        const char* text = "Hello, w\xc3\xb6rld";
        const float measured = f.width(f.userdata, f.height, text, static_cast<int>(std::strlen(text)));
        float advances = 0;
        for (const nk_rune cp : {U'H', U'e', U'l', U'l', U'o', U',', U' ', U'w', U'ö', U'r', U'l', U'd'}) {
            nk_user_font_glyph g{};
            f.query(f.userdata, f.height, &g, cp, 0);
            advances += g.xadvance;
            CHECK(g.uv[0].x >= 0.0f);
            CHECK(g.uv[1].x <= 1.0f);
            CHECK(g.uv[1].y <= 1.0f);
        }
        CHECK(measured == doctest::Approx(advances));
        CHECK(measured == doctest::Approx(12 * 8.0f)); // a fixed 8-pixel font
    }

    TEST_CASE("fonts: glyphs past a full atlas are drawn as the fallback") {
        headless h;
        auto loaded = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::vga_8x16,
                                             {.atlas_size = 64}); // room for a few dozen glyphs
        REQUIRE(loaded.has_value());
        const nk_user_font& f = **loaded;
        nk_user_font_glyph fallback{};
        f.query(f.userdata, f.height, &fallback, U'?', 0);
        REQUIRE(fallback.width > 0); // '?' is in the atlas
        // Ask for more glyphs than fit, ones the font has (code page 437 has all of U+2550-U+256C): the late ones
        // come back as '?'
        nk_user_font_glyph last{};
        for (nk_rune cp = 0x2550; cp <= 0x256C; ++cp) {
            f.query(f.userdata, f.height, &last, cp, 0);
        }
        CHECK((*loaded)->overflowed_glyphs() > 0);
        CHECK(last.uv[0].x == doctest::Approx(fallback.uv[0].x));
        CHECK(last.uv[0].y == doctest::Approx(fallback.uv[0].y));
    }

    TEST_CASE("fonts: a font scope draws with a loaded font") {
        headless h;
        auto big = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::cga_8x8);
        REQUIRE(big.has_value());
        float inside = 0;
        h.frame([&](nkx::context_ref ctx) {
            nkx_window(ctx, "W", nk_rect(0, 0, 200, 100), {}) {
                nkx_font_scope(ctx, **big) { inside = nkx::font_height(ctx); }
            }
        });
        CHECK(inside == doctest::Approx(8.0f));
        CHECK(nkx::font_height(h.ui->ref()) == doctest::Approx(default_font_height())); // back to the default
    }

    TEST_CASE("fonts: one destroyed while it is the context's font puts the default font back (§31.13)") {
        headless h;
        auto small = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::cga_8x8);
        REQUIRE(small.has_value());
        nkx::set_font(h.ui->ref(), **small);
        REQUIRE(h.ui->native()->style.font == &(*small)->native());
        small->reset();
        CHECK(h.ui->native()->style.font == h.ui->default_font());
        // One that isn't the context's leaves it alone
        auto used = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::cga_8x8);
        auto other = nkx::sdlpp::font::load(*h.ui, nkx::sdlpp::bios_font::cga_8x8);
        REQUIRE(used.has_value());
        REQUIRE(other.has_value());
        nkx::set_font(h.ui->ref(), **used);
        other->reset();
        CHECK(h.ui->native()->style.font == &(*used)->native());
        nkx::set_font(h.ui->ref(), h.ui->default_font());
    }

    TEST_CASE("fonts: files of onyx_font's test data (TTF, Windows FON) and errors") {
        headless h;
        if (const auto fon = testdata("winfonts/HELVA.FON"); !fon.empty()) {
            auto f = nkx::sdlpp::font::load(*h.ui, fon, 0);
            REQUIRE_MESSAGE(f.has_value(), (f ? "" : f.error()));
            CHECK((*f)->is_bitmap());
            CHECK((*f)->height() > 4.0f);
        }
        if (const auto ttf = testdata("winfonts/ARIAL.TTF"); !ttf.empty()) {
            auto f = nkx::sdlpp::font::load(*h.ui, ttf, 20);
            REQUIRE_MESSAGE(f.has_value(), (f ? "" : f.error()));
            CHECK_FALSE((*f)->is_bitmap());
            CHECK((*f)->size() == doctest::Approx(20.0f));
            const nk_user_font& u = **f;
            CHECK(u.width(u.userdata, u.height, "Wide", 4) > u.width(u.userdata, u.height, "iiii", 4));
        }
        const auto missing = nkx::sdlpp::font::load(*h.ui, std::filesystem::path("no/such/font.ttf"), 12);
        REQUIRE_FALSE(missing.has_value());
        CHECK(missing.error().find("no/such/font.ttf") != std::string::npos);
        const std::vector<std::uint8_t> garbage(64, 0x5A);
        CHECK_FALSE(nkx::sdlpp::font::load(*h.ui, garbage, 12).has_value());
    }

    TEST_CASE("textures: from pixels, with images that carry the size") {
        headless h;
        std::vector<std::uint8_t> rgba(4 * 2 * 4, 255);
        auto tex = nkx::sdlpp::texture::from_pixels(*h.renderer, 4, 2, rgba, {.scaling = nkx::sdlpp::scale_mode::nearest});
        REQUIRE(tex.has_value());
        CHECK(tex->width() == 4);
        CHECK(tex->height() == 2);
        const struct nk_image img = tex->image();
        CHECK(img.handle.ptr == tex->native());
        CHECK(img.w == 4);
        CHECK(tex->sub_image(nk_rect(1, 0, 2, 2)).region[0] == 1);
        CHECK(tex->nine_slice(1, 0, 1, 0).l == 1);
        CHECK(tex->size() == nkx::size(4, 2));
        CHECK(tex->sub_image({2, 0, 2, 2}).region[0] == 2); // braces: an nkx::rect (§28.16)
        CHECK(tex->sub_nine_slice({0, 0, 4, 2}, 1, 0, 1, 0).r == 1);
        CHECK_FALSE(nkx::sdlpp::texture::from_pixels(*h.renderer, 4, 4, rgba).has_value()); // wrong byte count
    }

    TEST_CASE("system cursors load placeholders that tell requests apart, and unload them") {
        headless h;
        {
            nkx::sdlpp::system_cursors cursors{h.ui->ref()};
            for (const nk_cursor* loaded : h.ui->native()->style.cursors) {
                CHECK(loaded != nullptr);
            }
            h.ui->native()->style.cursor_active = h.ui->native()->style.cursors[NK_CURSOR_MOVE];
            CHECK(nkx::wanted_cursor(h.ui->ref()) == nkx::cursor::move);
        }
        for (const nk_cursor* loaded : h.ui->native()->style.cursors) {
            CHECK(loaded == nullptr);
        }
        static_assert(nkx::sdlpp::system_cursors::system_kind(nkx::cursor::text) == sdlpp::system_cursor::text);
    }
}
