/**
 * @file sdlpp_context.cc
 * @brief nkx::sdlpp::context: Nuklear on lib_sdlpp (rendering, input, clipboard, text input, the built-in font)
 */

#include "sdlpp_impl.hh"

#include <cstddef>
#include <cstdlib>
#include <span>
#include <string>

#include <nuklearpp/detail/format.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/input.hh>

#include <sdlpp/system/clipboard.hh>

#include <SDL3/SDL.h>

#include <cmath>

// The built-in fonts NUKLEARPP_SDLPP_DEFAULT_FONT picks from (the build passes NKX_SDLPP_DEFAULT_FONT)
#define NKX_SDLPP_FONT_NONE 0
#define NKX_SDLPP_FONT_BIOS8X16 1
#define NKX_SDLPP_FONT_BIOS8X14 2
#define NKX_SDLPP_FONT_BIOS8X8 3
#define NKX_SDLPP_FONT_PROGGY 4
#ifndef NKX_SDLPP_DEFAULT_FONT
#define NKX_SDLPP_DEFAULT_FONT NKX_SDLPP_FONT_BIOS8X16
#endif
#if NKX_SDLPP_DEFAULT_FONT == NKX_SDLPP_FONT_PROGGY && !defined(NK_INCLUDE_FONT_BAKING)
#error "the proggy default font needs Nuklear's font baker (NUKLEARPP_FONT_BAKING)"
#endif

namespace nkx::sdlpp {
    namespace {
        static_assert(sizeof(nk_draw_index) == sizeof(std::uint16_t),
                      "the sdlpp backend draws Nuklear's default 16-bit indices");

        template<typename... Args>
        [[nodiscard]] auto context_error(const Args&... args) {
            return make_unexpected(std::string(nkx::detail::format_text("nkx::sdlpp::context: ", args...)));
        }

        constexpr nk_size initial_buffer_size = 4 * 1024; ///< grown by Nuklear as needed

        void* allocate(nk_handle, void*, nk_size size) { return std::malloc(size); }
        void release(nk_handle, void* memory) { std::free(memory); }

        /// The bytes of the first `glyphs` UTF-8 characters of `text`
        std::size_t utf8_bytes(const char* text, std::size_t glyphs) {
            std::size_t i = 0;
            for (std::size_t g = 0; g < glyphs && text[i] != '\0'; ++g) {
                ++i;
                while ((static_cast <unsigned char>(text[i]) & 0xC0u) == 0x80u) {
                    ++i;
                }
            }
            return i;
        }

        std::size_t utf8_glyphs(const std::string& text) {
            std::size_t n = 0;
            for (const char c : text) {
                n += (static_cast <unsigned char>(c) & 0xC0u) != 0x80u ? 1u : 0u;
            }
            return n;
        }

        // Nuklear passes a glyph count where its API says bytes (Nuklear PR #841): convert both ways
        void copy_to_clipboard(nk_handle, const char* text, int glyphs) {
            if (text == nullptr || glyphs <= 0) {
                return;
            }
            (void)::sdlpp::clipboard::set_text(std::string(text, utf8_bytes(text, static_cast <std::size_t>(glyphs))));
        }

        void paste_from_clipboard(nk_handle, struct nk_text_edit* edit) {
            const std::string text = ::sdlpp::clipboard::get_text();
            if (!text.empty()) {
                nk_textedit_paste(edit, text.c_str(), static_cast <int>(utf8_glyphs(text)));
            }
        }
    }

    context::context(std::unique_ptr <impl> state)
        : m_impl(std::move(state)) {
    }

    context::~context() {
        if (!m_impl) {
            return;
        }
        m_impl->default_bios_font.reset();
        for (font::impl* f : m_impl->fonts) {
            f->owner = nullptr; // fonts outliving the context no longer upload
        }
#ifdef NK_INCLUDE_FONT_BAKING
        if (m_impl->baked_atlas) {
            nk_font_atlas_clear(&m_impl->atlas);
        }
#endif
        if (m_impl->initialized) {
            nk_buffer_free(&m_impl->cmds);
            nk_buffer_free(&m_impl->vertices);
            nk_buffer_free(&m_impl->elements);
            nk_free(&m_impl->ctx);
        }
    }

    expected <std::unique_ptr <context>, std::string> context::create(::sdlpp::renderer& renderer,
                                                                     const context_options& options) {
        DEBUG_ENFORCE(options.scale > 0.0f && "nkx::sdlpp::context: the scale must be positive");
        if (!(options.scale > 0.0f)) {
            return make_unexpected(std::string("nkx::sdlpp::context: the scale must be positive"));
        }
        auto state = std::make_unique <impl>();
        state->renderer = &renderer;
        state->options = options;
        if (options.allocator != nullptr) {
            state->allocator = *options.allocator;
        } else {
            state->allocator.alloc = &allocate;
            state->allocator.free = &release;
        }
        std::unique_ptr <context> made(new context(std::move(state)));
        impl& s = *made->m_impl;

        if (!nk_init(&s.ctx, &s.allocator, nullptr)) {
            return context_error("nk_init failed");
        }
        s.initialized = true;
        // Nuklear's default style draws a check box's and a radio button's mark darker than the box, so a checked
        // box reads as empty: the marks are drawn in the text's color instead
        for (struct nk_style_toggle* t : {&s.ctx.style.checkbox, &s.ctx.style.option}) {
            t->cursor_normal = nk_style_item_color(s.ctx.style.text.color);
            t->cursor_hover = nk_style_item_color(nk_rgb_factor(s.ctx.style.text.color, 1.2f));
        }
        nk_buffer_init(&s.cmds, &s.allocator, initial_buffer_size);
        nk_buffer_init(&s.vertices, &s.allocator, initial_buffer_size);
        nk_buffer_init(&s.elements, &s.allocator, initial_buffer_size);
        s.ctx.clip.copy = &copy_to_clipboard;
        s.ctx.clip.paste = &paste_from_clipboard;
        s.ctx.clip.userdata = nk_handle_ptr(&s);

#if NKX_SDLPP_DEFAULT_FONT == NKX_SDLPP_FONT_PROGGY
        // Nuklear's own ProggyClean, baked by Nuklear's font atlas into one texture
        nk_font_atlas_init(&s.atlas, &s.allocator);
        nk_font_atlas_begin(&s.atlas);
        s.baked_atlas = true;
        struct nk_font* proggy = nk_font_atlas_add_default(&s.atlas, 13.0f, nullptr);
        int w = 0;
        int h = 0;
        const void* pixels = nk_font_atlas_bake(&s.atlas, &w, &h, NK_FONT_ATLAS_RGBA32);
        if (pixels == nullptr || proggy == nullptr) {
            return context_error("can't bake the built-in font");
        }
        auto tex = ::sdlpp::texture::create(renderer, static_cast <::sdlpp::pixel_format_enum>(SDL_PIXELFORMAT_RGBA32),
                                            ::sdlpp::texture_access::static_access, w, h);
        if (!tex) {
            return context_error("can't create the built-in font's texture: ", tex.error());
        }
        (void)tex->update(pixels, w * 4);
        (void)tex->set_blend_mode(::sdlpp::blend_mode::blend);
        s.atlas_texture = std::move(*tex);
        nk_font_atlas_end(&s.atlas, nk_handle_ptr(s.atlas_texture.get()), nullptr);
        nk_font_atlas_cleanup(&s.atlas);
        s.default_font = &proggy->handle;
#elif NKX_SDLPP_DEFAULT_FONT != NKX_SDLPP_FONT_NONE
        constexpr bios_font which = NKX_SDLPP_DEFAULT_FONT == NKX_SDLPP_FONT_BIOS8X8    ? bios_font::cga_8x8
                                    : NKX_SDLPP_DEFAULT_FONT == NKX_SDLPP_FONT_BIOS8X14 ? bios_font::ega_8x14
                                                                                        : bios_font::vga_8x16;
        auto bios = font::load(*made, which);
        if (!bios) {
            return context_error("can't load the built-in font: ", bios.error());
        }
        s.default_bios_font = std::move(*bios);
        s.default_font = &s.default_bios_font->native();
#endif
        if (s.default_font != nullptr) {
            nk_style_set_font(&s.ctx, s.default_font);
        }
        return made;
    }

    context_ref context::ref() noexcept { return context_ref(&m_impl->ctx); }
    struct nk_context* context::native() noexcept { return &m_impl->ctx; }
    ::sdlpp::renderer& context::renderer() noexcept { return *m_impl->renderer; }
    const context_options& context::options() const noexcept { return m_impl->options; }
    font_ref context::default_font() const noexcept { return m_impl->default_font; }

    void context::begin_input() {
        const std::uint64_t ticks = SDL_GetTicks();
        if (m_impl->last_ticks != 0) {
            m_impl->ctx.delta_time_seconds = static_cast <float>(ticks - m_impl->last_ticks) / 1000.0f;
        }
        m_impl->last_ticks = ticks;
        nk_input_begin(&m_impl->ctx);
    }

    void context::end_input() { nk_input_end(&m_impl->ctx); }

    bool context::handle_event(const ::sdlpp::event& e) { return handle_sdl_event(e.raw()); }

    bool context::handle_sdl_event(const SDL_Event& event) {
        DEBUG_ENFORCE(m_impl->ctx.style.font != nullptr &&
                      "nkx::sdlpp::context: no font is set (built with NUKLEARPP_SDLPP_DEFAULT_FONT=none?)");
        nk_context* ctx = &m_impl->ctx;
        const context_options& opts = m_impl->options;
        if (opts.window != nullptr && SDL_GetWindowFromEvent(&event) != opts.window->get()) {
            return false; // another window's event
        }
        // The mouse in the renderer's coordinates (its logical presentation, its scale), then the context's scale
        SDL_Event converted = event;
        SDL_ConvertEventToRenderCoordinates(m_impl->renderer->get(), &converted);
        const SDL_Event& e = converted;
        const float scale = opts.scale;
        switch (e.type) {
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_KEY_DOWN: {
                const bool down = e.type == SDL_EVENT_KEY_DOWN;
                const bool ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
                // With Alt held, keys are the application's (menus, accelerators; AltGr is Ctrl+Alt): no text editing
                // (a release still goes through). The toolkit's rule for a focused field agrees (nkx::text_edit_mods)
                const bool edits = down && nkx::text_edit_mods((e.key.mod & SDL_KMOD_ALT) != 0);
                const auto key = [&](nk_keys k, bool pressed) {
                    bool& held = m_impl->held[static_cast<std::size_t>(k)];
                    if (pressed || held) { // (a withheld press, or a release of a key not held, sends nothing)
                        nk_input_key(ctx, k, pressed ? nk_true : nk_false);
                        held = pressed;
                    }
                };
                switch (e.key.key) {
                    case SDLK_RSHIFT:
                    case SDLK_LSHIFT: key(NK_KEY_SHIFT, down); break;
                    case SDLK_RCTRL:
                    case SDLK_LCTRL: key(NK_KEY_CTRL, down); break;
                    case SDLK_DELETE: key(NK_KEY_DEL, edits); break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: key(NK_KEY_ENTER, down); break;
                    case SDLK_TAB: key(NK_KEY_TAB, down); break;
                    case SDLK_BACKSPACE: key(NK_KEY_BACKSPACE, edits); break;
                    case SDLK_HOME:
                        key(NK_KEY_TEXT_START, edits);
                        key(NK_KEY_SCROLL_START, down);
                        break;
                    case SDLK_END:
                        key(NK_KEY_TEXT_END, edits);
                        key(NK_KEY_SCROLL_END, down);
                        break;
                    case SDLK_PAGEDOWN: key(NK_KEY_SCROLL_DOWN, down); break;
                    case SDLK_PAGEUP: key(NK_KEY_SCROLL_UP, down); break;
                    case SDLK_A:
                    case SDLK_Z:
                    case SDLK_Y:
                    case SDLK_R:
                    case SDLK_C:
                    case SDLK_V:
                    case SDLK_X:
                    case SDLK_B:
                    case SDLK_E: {
                        // (one table with the toolkit's: nkx::text_shortcut)
                        const char32_t letter = U'A' + static_cast<char32_t>(e.key.key - SDLK_A);
                        key(static_cast<nk_keys>(*nkx::text_shortcut(letter)), edits && ctrl); // (Shift too: selecting)
                        break;
                    }
                    case SDLK_UP: key(NK_KEY_UP, edits); break;
                    case SDLK_DOWN: key(NK_KEY_DOWN, edits); break;
                    case SDLK_ESCAPE: key(NK_KEY_TEXT_RESET_MODE, down); break;
                    case SDLK_INSERT:
                        if (down) {
                            m_impl->insert_mode = !m_impl->insert_mode;
                        }
                        key(m_impl->insert_mode ? NK_KEY_TEXT_INSERT_MODE : NK_KEY_TEXT_REPLACE_MODE, down);
                        break;
                    case SDLK_LEFT:
                    case SDLK_RIGHT: {
                        // (by words with Ctrl; a release lets go of whichever is held, Ctrl changed meanwhile or not)
                        const bool left = e.key.key == SDLK_LEFT;
                        const nk_keys word = left ? NK_KEY_TEXT_WORD_LEFT : NK_KEY_TEXT_WORD_RIGHT;
                        const nk_keys plain = left ? NK_KEY_LEFT : NK_KEY_RIGHT;
                        if (down) {
                            key(ctrl ? plain : word, false);
                            key(ctrl ? word : plain, edits);
                        } else {
                            key(word, false);
                            key(plain, false);
                        }
                        break;
                    }
                    default: return false;
                }
                return true;
            }
            case SDL_EVENT_MOUSE_BUTTON_UP:
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                const int x = static_cast <int>(e.button.x / scale);
                const int y = static_cast <int>(e.button.y / scale);
                const nk_bool down = e.button.down ? nk_true : nk_false;
                switch (e.button.button) {
                    case SDL_BUTTON_LEFT:
                        if (e.button.clicks > 1) {
                            nk_input_button(ctx, NK_BUTTON_DOUBLE, x, y, down);
                        }
                        nk_input_button(ctx, NK_BUTTON_LEFT, x, y, down);
                        break;
                    case SDL_BUTTON_MIDDLE: nk_input_button(ctx, NK_BUTTON_MIDDLE, x, y, down); break;
                    case SDL_BUTTON_RIGHT: nk_input_button(ctx, NK_BUTTON_RIGHT, x, y, down); break;
                    case SDL_BUTTON_X1: nk_input_button(ctx, NK_BUTTON_X1, x, y, down); break;
                    case SDL_BUTTON_X2: nk_input_button(ctx, NK_BUTTON_X2, x, y, down); break;
                    default: return false;
                }
                return true;
            }
            case SDL_EVENT_MOUSE_MOTION:
                // Positions are kept as floats (nk_input_motion would round them)
                ctx->input.mouse.pos.x = e.motion.x / scale;
                ctx->input.mouse.pos.y = e.motion.y / scale;
                ctx->input.mouse.delta.x = ctx->input.mouse.pos.x - ctx->input.mouse.prev.x;
                ctx->input.mouse.delta.y = ctx->input.mouse.pos.y - ctx->input.mouse.prev.y;
                return true;
            case SDL_EVENT_MOUSE_WHEEL:
                nk_input_scroll(ctx, nk_vec2(e.wheel.x, e.wheel.y));
                return true;
            case SDL_EVENT_TEXT_INPUT:
                if (e.text.text != nullptr) {
                    // SDL may deliver several characters at once (an IME commit): one Nuklear rune each
                    const char* text = e.text.text;
                    int left = static_cast <int>(SDL_strlen(text));
                    while (left > 0) {
                        nk_rune rune = 0;
                        const int used = nk_utf_decode(text, &rune, left);
                        if (used <= 0) {
                            break;
                        }
                        nk_input_unicode(ctx, rune);
                        text += used;
                        left -= used;
                    }
                }
                return true;
            default:
                return false;
        }
    }

    expected <void, std::string> context::render() {
        impl& s = *m_impl;
        nk_context* ctx = &s.ctx;

        static const struct nk_draw_vertex_layout_element layout[] = {
            {NK_VERTEX_POSITION, NK_FORMAT_FLOAT, offsetof(SDL_Vertex, position)},
            {NK_VERTEX_TEXCOORD, NK_FORMAT_FLOAT, offsetof(SDL_Vertex, tex_coord)},
            {NK_VERTEX_COLOR, NK_FORMAT_R32G32B32A32_FLOAT, offsetof(SDL_Vertex, color)},
            {NK_VERTEX_LAYOUT_END}
        };
        struct nk_convert_config config{};
        config.vertex_layout = layout;
        config.vertex_size = sizeof(SDL_Vertex);
        config.vertex_alignment = alignof(SDL_Vertex);
        config.tex_null.texture = nk_handle_ptr(nullptr); // untextured shapes: drawn with the vertex colors
        config.tex_null.uv = nk_vec2(0.0f, 0.0f);
        config.circle_segment_count = 22;
        config.curve_segment_count = 22;
        config.arc_segment_count = 22;
        config.global_alpha = 1.0f;
        config.shape_AA = s.options.anti_aliasing ? NK_ANTI_ALIASING_ON : NK_ANTI_ALIASING_OFF;
        config.line_AA = config.shape_AA;

        nk_buffer_clear(&s.cmds);
        nk_buffer_clear(&s.vertices);
        nk_buffer_clear(&s.elements);
        const nk_flags converted = nk_convert(ctx, &s.cmds, &s.vertices, &s.elements, &config);
        if (s.options.snap_to_pixels) {
            auto* v = static_cast <SDL_Vertex*>(nk_buffer_memory(&s.vertices));
            const std::size_t count = s.vertices.needed / sizeof(SDL_Vertex);
            for (std::size_t i = 0; i < count; ++i) {
                v[i].position.x = std::floor(v[i].position.x + 0.5f);
                v[i].position.y = std::floor(v[i].position.y + 0.5f);
            }
        }

        // Glyphs new this frame (measured while building, or queried while converting) go up before drawing
        for (font::impl* f : s.fonts) {
            f->upload();
        }

        // Text input follows the keyboard: on while a text field has it
        if (s.options.window != nullptr) {
            const bool wanted = nkx::wants_keyboard(ref());
            if (wanted && !s.text_input) {
                s.text_input = SDL_StartTextInput(s.options.window->get());
            } else if (!wanted && s.text_input) {
                SDL_StopTextInput(s.options.window->get());
                s.text_input = false;
            }
        }

        SDL_Renderer* native = s.renderer->get();
        const bool clipping = SDL_RenderClipEnabled(native);
        SDL_Rect saved_clip{};
        SDL_GetRenderClipRect(native, &saved_clip);
        float saved_sx = 1.0f;
        float saved_sy = 1.0f;
        SDL_GetRenderScale(native, &saved_sx, &saved_sy);
        // Untextured shapes are drawn with the renderer's draw blend mode (textures carry their own): blend, so the
        // vertex colors' alpha counts (translucent fills, the color picker's transparent-to-black gradient)
        SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
        SDL_GetRenderDrawBlendMode(native, &saved_blend);
        SDL_SetRenderDrawBlendMode(native, SDL_BLENDMODE_BLEND);
        if (s.options.scale != 1.0f) {
            SDL_SetRenderScale(native, s.options.scale, s.options.scale);
        }

        // Nuklear's buffers are drawn as nk_convert() left them, through SDL itself: its texture handles are the
        // SDL textures the images carry (nkx::sdlpp::texture::native()), as the clip and scale above are SDL's.
        const auto* vertices = static_cast <const SDL_Vertex*>(nk_buffer_memory_const(&s.vertices));
        const auto vertex_count = static_cast <int>(s.vertices.needed / sizeof(SDL_Vertex));
        constexpr int stride = static_cast <int>(sizeof(SDL_Vertex));
        const auto* index = static_cast <const std::uint16_t*>(nk_buffer_memory_const(&s.elements));
        std::string failure;
        const struct nk_draw_command* cmd = nullptr;
        nk_draw_foreach(cmd, ctx, &s.cmds) {
            if (cmd->elem_count == 0) {
                continue;
            }
            const SDL_Rect clip{static_cast <int>(cmd->clip_rect.x), static_cast <int>(cmd->clip_rect.y),
                                static_cast <int>(cmd->clip_rect.w), static_cast <int>(cmd->clip_rect.h)};
            SDL_SetRenderClipRect(native, &clip);
            const bool drawn = SDL_RenderGeometryRaw(native, static_cast <SDL_Texture*>(cmd->texture.ptr),
                                                     &vertices->position.x, stride, &vertices->color, stride,
                                                     &vertices->tex_coord.x, stride, vertex_count,
                                                     index, static_cast <int>(cmd->elem_count),
                                                     static_cast <int>(sizeof(std::uint16_t)));
            if (!drawn && failure.empty()) {
                failure = SDL_GetError();
            }
            index += cmd->elem_count;
        }

        SDL_SetRenderScale(native, saved_sx, saved_sy);
        SDL_SetRenderClipRect(native, clipping ? &saved_clip : nullptr);
        SDL_SetRenderDrawBlendMode(native, saved_blend);
        nk_clear(ctx);

        if (converted != NK_CONVERT_SUCCESS) {
            return context_error("nk_convert failed (", static_cast <unsigned>(converted), ")");
        }
        if (!failure.empty()) {
            return context_error("drawing failed: ", failure);
        }
        return {};
    }
}
