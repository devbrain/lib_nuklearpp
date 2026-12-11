/**
 * @file sdlpp_font.cc
 * @brief nkx::sdlpp::font: onyx_font glyph cache behind an nk_user_font
 */

#include "sdlpp_impl.hh"

#include <cmath>
#include <exception>
#include <fstream>
#include <iterator>
#include <string_view>

#include <nuklearpp/detail/format.hh>

#include <onyx_font/bios_font.hh>
#include <onyx_font/font_factory.hh>
#include <onyx_font/text/font_source.hh>
#include <onyx_font/text/utf8.hh>

#include <SDL3/SDL.h>

namespace nkx::sdlpp {
    namespace {
        template<typename... Args>
        [[nodiscard]] auto font_error(const Args&... args) {
            return make_unexpected(std::string(nkx::detail::format_text("nkx::sdlpp::font: ", args...)));
        }

        // (width_of and query_glyph run inside Nuklear's C code, which an exception may not cross: one ends the
        // program here)
        float width_of(nk_handle handle, float, const char* text, int length) noexcept {
            auto* f = static_cast <font::impl*>(handle.ptr);
            float width = 0;
            const float extra = f->bold ? 1.0f : 0.0f;
            for (const char32_t cp : onyx_font::utf8_view(std::string_view(text, static_cast <std::size_t>(length)))) {
                width += f->glyph(cp).advance_x + extra;
            }
            return width;
        }

        void query_glyph(nk_handle handle, float, struct nk_user_font_glyph* out, nk_rune codepoint, nk_rune) noexcept {
            auto* f = static_cast <font::impl*>(handle.ptr);
            const onyx_font::cached_glyph& g = f->glyph(static_cast <char32_t>(codepoint));
            const float side = static_cast <float>(f->atlas_size);
            const int extra = f->bold && g.rect.w > 0 ? 1 : 0; // the emboldened column, in the glyph's padding
            out->uv[0] = nk_vec2(static_cast <float>(g.rect.x) / side, static_cast <float>(g.rect.y) / side);
            out->uv[1] = nk_vec2(static_cast <float>(g.rect.x + g.rect.w + extra) / side,
                                 static_cast <float>(g.rect.y + g.rect.h) / side);
            // Nuklear places a glyph from the top of the text line: its top is ascent - bearing_y below it
            out->offset = nk_vec2(g.bearing_x, f->ascent - g.bearing_y);
            out->width = static_cast <float>(g.rect.w + extra);
            out->height = static_cast <float>(g.rect.h);
            out->xadvance = g.advance_x + (f->bold ? 1.0f : 0.0f);
        }

        expected <std::vector <std::uint8_t>, std::string> read_file(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                return font_error("can't open '", path.string(), "'");
            }
            return std::vector <std::uint8_t>(std::istreambuf_iterator <char>(in), std::istreambuf_iterator <char>());
        }
    }

    const onyx_font::cached_glyph& font::impl::glyph(char32_t cp) {
        const embolden_scope writes(bold);
        const onyx_font::cached_glyph& g = cache->get(cp);
        if (g.atlas_index == 0) {
            return g;
        }
        // Nuklear draws a font from one texture: a glyph on a later atlas page can't be drawn
        if (overflowed.insert(cp).second) {
#ifndef NDEBUG
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "nkx::sdlpp::font: U+%04X doesn't fit in the %dx%d atlas; drawn as the fallback",
                        static_cast <unsigned>(cp), atlas_size, atlas_size);
#endif
        }
        static const onyx_font::cached_glyph nothing{};
        const onyx_font::cached_glyph& fb = cache->get(fallback);
        return fb.atlas_index == 0 ? fb : nothing;
    }

    void font::impl::upload() {
        const atlas_page& page = cache->atlas(0);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (!texture || !page.take_dirty(x0, y0, x1, y1)) {
            return;
        }
        const int w = x1 - x0;
        const int h = y1 - y0;
        rgba.resize(static_cast <std::size_t>(w) * static_cast <std::size_t>(h) * 4u);
        const std::vector <std::uint8_t>& alpha = page.alpha();
        std::size_t out = 0;
        for (int y = y0; y < y1; ++y) {
            const std::uint8_t* row = alpha.data() + static_cast <std::size_t>(y) * static_cast <std::size_t>(atlas_size);
            for (int x = x0; x < x1; ++x) {
                rgba[out++] = 255; // white, modulated by the vertex color
                rgba[out++] = 255;
                rgba[out++] = 255;
                rgba[out++] = row[x];
            }
        }
        (void)texture.update(::sdlpp::rect_i{x0, y0, w, h}, rgba.data(), w * 4);
    }

    font::font(std::unique_ptr <impl> state)
        : m_impl(std::move(state)) {
    }

    font::~font() {
        if (m_impl && m_impl->owner != nullptr) {
            context::impl& owner = *m_impl->owner;
            auto& fonts = owner.fonts;
            fonts.erase(std::remove(fonts.begin(), fonts.end(), m_impl.get()), fonts.end());
            // The context's font (Nuklear keeps its pointer): the default one again; one a font scope will put back
            // can't be
            struct nk_context& ctx = owner.ctx;
            const struct nk_user_font* mine = &m_impl->user;
            for (int i = 0; i < ctx.stacks.fonts.head; ++i) {
                DEBUG_ENFORCE(ctx.stacks.fonts.elements[i].old_value != mine &&
                              "nkx::sdlpp::font: destroyed while a font scope will put it back");
            }
            if (ctx.style.font == mine) {
                ctx.style.font = owner.default_font != mine ? owner.default_font : nullptr;
            }
        }
    }

    const struct nk_user_font& font::native() const noexcept { return m_impl->user; }
    float font::size() const noexcept { return m_impl->size; }
    bool font::is_bitmap() const noexcept { return m_impl->bitmap; }
    float font::ascent() const noexcept { return m_impl->ascent; }
    bool font::is_synthetic_bold() const noexcept { return m_impl->bold; }
    std::size_t font::overflowed_glyphs() const noexcept { return m_impl->overflowed.size(); }

    namespace {
        /// Builds the cache, the texture and the nk_user_font of a loaded font, and registers it with the context
        expected <std::unique_ptr <font>, std::string> finish(context& ctx, std::unique_ptr <font::impl> state,
                                                               onyx_font::font_source source, float native_size,
                                                               float size, const font_options& options,
                                                               context::impl& owner, ::sdlpp::renderer& renderer,
                                                               auto make_font) {
            DEBUG_ENFORCE(options.atlas_size >= 64 && "nkx::sdlpp::font: the atlas must be at least 64 pixels");
            (void)ctx;
            if (options.code_page != nullptr) {
                source.set_code_page(onyx_font::code_page{.high = *options.code_page});
            }
            if (options.monochrome) {
                source.set_monochrome(true);
            }
            state->size = size > 0 ? size : native_size;
            state->atlas_size = options.atlas_size;
            state->fallback = options.fallback;
            state->bold = options.synthetic_bold;
            const embolden_scope writes(options.synthetic_bold);
            try {
                state->cache = std::make_unique <onyx_font::glyph_cache <atlas_page>>(
                    std::move(source), state->size,
                    onyx_font::glyph_cache_config{.atlas_size = options.atlas_size, .padding = 1,
                                                  .pre_cache_ascii = true});
                if (!options.precache.empty()) {
                    state->cache->cache_string(options.precache);
                }
                (void)state->cache->get(options.fallback);
            } catch (const std::exception& e) {
                return font_error("can't rasterize: ", e.what());
            }
            const onyx_font::scaled_metrics metrics = state->cache->metrics();
            state->ascent = metrics.ascent;

            auto made = ::sdlpp::texture::create(renderer,
                                                 static_cast <::sdlpp::pixel_format_enum>(SDL_PIXELFORMAT_RGBA32),
                                                 ::sdlpp::texture_access::static_access, options.atlas_size,
                                                 options.atlas_size);
            if (!made) {
                return font_error("can't create the atlas texture: ", made.error());
            }
            (void)made->set_blend_mode(::sdlpp::blend_mode::blend);
            (void)made->set_scale_mode(state->bitmap ? ::sdlpp::scale_mode::nearest : ::sdlpp::scale_mode::linear);
            state->texture = std::move(*made);

            // The texture starts undefined: the whole page goes up with the first render
            const_cast <atlas_page&>(state->cache->atlas(0)).mark_all();

            state->user.userdata = nk_handle_ptr(state.get());
            state->user.height = metrics.ascent + metrics.descent;
            state->user.width = &width_of;
            state->user.query = &query_glyph;
            state->user.texture = nk_handle_ptr(state->texture.get());

            state->owner = &owner;
            owner.fonts.push_back(state.get());
            return make_font(std::move(state));
        }
    }

    expected <std::unique_ptr <font>, std::string> font::load(context& ctx, const std::filesystem::path& path,
                                                               float size, const font_options& options) {
        auto bytes = read_file(path);
        if (!bytes) {
            return make_unexpected(bytes.error());
        }
        auto made = load(ctx, std::span <const std::uint8_t>(*bytes), size, options);
        if (!made) {
            return font_error("'", path.string(), "': ", made.error());
        }
        return made;
    }

    expected <std::unique_ptr <font>, std::string> font::load(context& ctx, std::span <const std::uint8_t> data,
                                                               float size, const font_options& options) {
        auto state = std::make_unique <impl>();
        state->data.assign(data.begin(), data.end());
        const std::span <const std::uint8_t> bytes(state->data);
        try {
            const onyx_font::container_info info = onyx_font::font_factory::analyze(bytes);
            if (info.fonts.empty()) {
                return font_error("no font found in the data");
            }
            if (options.index >= info.fonts.size()) {
                return font_error("font index ", options.index, " out of range (", info.fonts.size(), " fonts)");
            }
            const auto make = [](std::unique_ptr <impl> s) { return std::unique_ptr <font>(new font(std::move(s))); };
            switch (info.fonts[options.index].type) {
                case onyx_font::font_type::BITMAP: {
                    auto& bitmap = state->loaded.emplace <onyx_font::bitmap_font>(
                        onyx_font::font_factory::load_bitmap(bytes, options.index));
                    state->bitmap = true;
                    const auto native = static_cast <float>(bitmap.get_metrics().pixel_height);
                    auto source = onyx_font::font_source::from_bitmap(bitmap);
                    return finish(ctx, std::move(state), std::move(source), native, size, options, *ctx.m_impl,
                                  ctx.renderer(), make);
                }
                case onyx_font::font_type::VECTOR: {
                    auto& vector = state->loaded.emplace <onyx_font::vector_font>(
                        onyx_font::font_factory::load_vector(bytes, options.index));
                    auto source = onyx_font::font_source::from_vector(vector);
                    return finish(ctx, std::move(state), std::move(source), 16.0f, size, options, *ctx.m_impl,
                                  ctx.renderer(), make);
                }
#if defined(ONYX_FONT_HAS_LOADER_TTF)
                case onyx_font::font_type::OUTLINE: {
                    auto& outline = state->loaded.emplace <onyx_font::ttf_font>(
                        onyx_font::font_factory::load_ttf(bytes, options.index));
                    auto source = onyx_font::font_source::from_ttf(outline);
                    return finish(ctx, std::move(state), std::move(source), 16.0f, size, options, *ctx.m_impl,
                                  ctx.renderer(), make);
                }
#endif
                default:
                    return font_error("unsupported font type");
            }
        } catch (const std::exception& e) {
            return font_error(e.what());
        }
    }

    expected <std::unique_ptr <font>, std::string> font::load(context& ctx, bios_font which,
                                                               const font_options& options) {
        const onyx_font::bitmap_font& bios = which == bios_font::cga_8x8    ? onyx_font::bios_font_8x8()
                                             : which == bios_font::ega_8x14 ? onyx_font::bios_font_8x14()
                                                                             : onyx_font::bios_font_8x16();
        auto state = std::make_unique <impl>();
        state->bitmap = true;
        const auto make = [](std::unique_ptr <impl> s) { return std::unique_ptr <font>(new font(std::move(s))); };
        try {
            auto source = onyx_font::font_source::from_bitmap(bios);
            return finish(ctx, std::move(state), std::move(source), static_cast <float>(bios.get_metrics().pixel_height),
                          0.0f, options, *ctx.m_impl, ctx.renderer(), make);
        } catch (const std::exception& e) {
            return font_error(e.what());
        }
    }
}
