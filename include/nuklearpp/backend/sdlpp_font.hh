#pragma once

/**
 * @file sdlpp_font.hh
 * @brief nkx::sdlpp::font: a font of any format onyx_font reads, drawn by Nuklear from a glyph atlas
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp_sdlpp_export.h>

namespace nkx::sdlpp {
    class context;

    /// Options of the nkx::sdlpp::font loaders
    struct font_options {
        /// Side of the font's atlas texture, in pixels. Nuklear draws a font from one texture, so every glyph must
        /// fit in it: glyphs past a full atlas are drawn as `fallback` (a debug build warns).
        int atlas_size = 1024;
        std::string_view precache = {}; ///< UTF-8 characters to rasterize up front (ASCII always is)
        char32_t fallback = U'?';       ///< drawn for glyphs that don't fit in the atlas
        std::size_t index = 0;          ///< the font within a container (a .FON file can hold several)
        /// Bold as GDI synthesizes it from a regular face: each glyph drawn twice, a pixel apart, one pixel wider
        /// and advancing one pixel more (Windows 3.x dialogs' text). For bitmap fonts without a bold face.
        bool synthetic_bold = false;
        /// For a bitmap or stroke font of a code page onyx_font doesn't know (a Windows Cyrillic font loads as
        /// Latin-1): the code points its bytes 0x80-0xFF show, 0 for none. Read when the font loads.
        const std::array<char32_t, 128>* code_page = nullptr;
        /// A TrueType font without antialiasing, hinted for 1-bit pixels, as Windows 95 drew TrueType (Marlett's
        /// caption glyphs)
        bool monochrome = false;
    };

    /// The BIOS fonts compiled into onyx_font
    enum class bios_font {
        cga_8x8,  ///< 8x8
        ega_8x14, ///< 8x14
        vga_8x16  ///< 8x16
    };

    /**
     * @brief A font for the UI: TTF/OTF/TTC, Windows .FON/.FNT bitmap fonts, BGI stroke fonts or BIOS fonts, read by
     * onyx_font and drawn by Nuklear itself (text becomes textured triangles from the font's glyph atlas).
     *
     * @code
     * auto title = nkx::sdlpp::font::load(*ui, "fonts/serif.ttf", 20);   // expected<unique_ptr<font>, string>
     * nkx_font_scope(ctx, **title) { nkx::label(ctx, "Title"); }
     * nkx::set_font(ctx, **title);                                   // or as the context's font
     * @endcode
     *
     * - A font converts to `const nk_user_font&`, so the core's nkx::set_font / nkx::font_scope take it.
     * - Glyphs are rasterized on first use and uploaded by nkx::sdlpp::context::render. Bitmap fonts keep their
     *   pixels (nearest scaling); vector fonts are sampled linearly.
     * - Nuklear keeps a pointer to the font: it must outlive its use. Destroyed while it is the context's font, it
     *   puts the context's default font back (not while a font scope will put it back). A font belongs to the
     *   context it was loaded for; destroy fonts before their context.
     */
    class NKX_SDLPP_EXPORT font {
        public:
            /// A font file at `size` pixels (bitmap fonts: 0 or their own size)
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, const std::filesystem::path& path, float size, const font_options& options = {});

            /// A font in memory (the bytes are copied)
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, std::span <const std::uint8_t> data, float size, const font_options& options = {});

            /// One of onyx_font's built-in BIOS fonts
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, bios_font which, const font_options& options = {});

            ~font();
            font(const font&) = delete;
            font& operator=(const font&) = delete;

            /// What Nuklear uses
            [[nodiscard]] const struct nk_user_font& native() const noexcept;
            operator const struct nk_user_font&() const noexcept { return native(); } // NOLINT: nkx::set_font(ctx, f)

            [[nodiscard]] float height() const noexcept { return native().height; } ///< ascent + descent, pixels
            /// `text`'s width, pixels (nkx::text_width)
            [[nodiscard]] float width(std::string_view text) const { return nkx::text_width(native(), text); }
            [[nodiscard]] float size() const noexcept;                            ///< the requested size
            [[nodiscard]] bool is_bitmap() const noexcept;
            [[nodiscard]] float ascent() const noexcept;      ///< from the line's top to the baseline, pixels
            [[nodiscard]] bool is_synthetic_bold() const noexcept;

            /// Glyphs that didn't fit in the atlas so far (drawn as the fallback)
            [[nodiscard]] std::size_t overflowed_glyphs() const noexcept;

            struct impl;

        private:
            explicit font(std::unique_ptr <impl> state);
            std::unique_ptr <impl> m_impl;

            friend class context;
    };
}
