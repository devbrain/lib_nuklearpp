#pragma once

/**
 * @file sdlpp_font.hh
 * @brief nkx::sdlpp::font: a font of any format onyx_font reads, drawn by Nuklear from a glyph atlas.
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

    /// Options of the nkx::sdlpp::font loaders.
    struct font_options {
        /// Side of the font's square atlas texture, in pixels, at least 64 (a debug build checks). Nuklear draws a
        /// font from one texture, so every glyph must fit in it: glyphs past a full atlas are drawn as `fallback`
        /// (a debug build logs a warning).
        int atlas_size = 1024;
        std::string_view precache = {}; ///< UTF-8 characters to rasterize up front (ASCII always is).
        char32_t fallback = U'?';       ///< Drawn for glyphs that don't fit in the atlas.
        std::size_t index = 0;          ///< The font within a container (a .FON file can hold several).
        /// Bold as GDI synthesizes it from a regular face: each glyph drawn twice, a pixel apart, one pixel wider
        /// and advancing one pixel more (the text of Windows 3.x dialogs). For bitmap fonts without a bold face.
        bool synthetic_bold = false;
        /// For a bitmap or stroke font of a code page onyx_font doesn't know (a Windows Cyrillic font loads as
        /// Latin-1): the code points its bytes 0x80-0xFF show, 0 for none. Read when the font loads; null keeps the
        /// font's own mapping.
        const std::array<char32_t, 128>* code_page = nullptr;
        /// Renders a TrueType font without antialiasing, hinted for 1-bit pixels, as Windows 95 drew TrueType (e.g.
        /// Marlett's caption glyphs).
        bool monochrome = false;
    };

    /// The BIOS fonts compiled into onyx_font.
    enum class bios_font {
        cga_8x8,  ///< The CGA font, 8x8 pixels.
        ega_8x14, ///< The EGA font, 8x14 pixels.
        vga_8x16  ///< The VGA font, 8x16 pixels.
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
     *   puts the context's built-in font back. It must not be destroyed while a font scope will put it back (a debug
     *   build checks). A font belongs to the context it was loaded for; destroy fonts before their context.
     */
    class NKX_SDLPP_EXPORT font {
        public:
            /**
             * @brief Loads a font file.
             * @param ctx     The context the font is for.
             * @param path    The file: TTF/OTF/TTC, .FON/.FNT, a BGI stroke font.
             * @param size    The size in pixels; 0 gives a bitmap font its own size, and other fonts 16.
             * @param options Atlas size, precached characters, fallback, index in the file and rendering options.
             * @return The font, or an error message (unreadable file, no or unsupported font, index out of range,
             *         rasterizing or texture failure).
             */
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, const std::filesystem::path& path, float size, const font_options& options = {});

            /**
             * @brief As above, for a font in memory.
             * @param ctx     The context the font is for.
             * @param data    The font file's bytes; they are copied.
             * @param size    The size in pixels; 0 gives a bitmap font its own size, and other fonts 16.
             * @param options Atlas size, precached characters, fallback, index in the data and rendering options.
             */
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, std::span <const std::uint8_t> data, float size, const font_options& options = {});

            /**
             * @brief Loads one of onyx_font's built-in BIOS fonts, at its own size.
             * @param ctx     The context the font is for.
             * @param which   The font.
             * @param options Atlas size, precached characters, fallback and rendering options.
             */
            [[nodiscard]] static expected <std::unique_ptr <font>, std::string> load(
                context& ctx, bios_font which, const font_options& options = {});

            /// Detaches the font from its context, putting the built-in font back if this one is the context's font.
            ~font();
            font(const font&) = delete;
            font& operator=(const font&) = delete;

            /// Returns the nk_user_font Nuklear draws with; its address stays the same for the font's lifetime.
            [[nodiscard]] const struct nk_user_font& native() const noexcept;
            /// Same as native(), so a font can be passed to nkx::set_font and nkx::font_scope.
            operator const struct nk_user_font&() const noexcept { return native(); } // NOLINT: nkx::set_font(ctx, f)

            [[nodiscard]] float height() const noexcept { return native().height; } ///< Ascent plus descent, pixels.
            /// Returns the width of `text` in pixels (as nkx::text_width).
            [[nodiscard]] float width(std::string_view text) const { return nkx::text_width(native(), text); }
            /// Returns the size loaded, in pixels (the default size when 0 was asked).
            [[nodiscard]] float size() const noexcept;
            /// Returns true for a bitmap font (.FON/.FNT or BIOS), drawn with nearest scaling.
            [[nodiscard]] bool is_bitmap() const noexcept;
            [[nodiscard]] float ascent() const noexcept;    ///< From the line's top to the baseline, pixels.
            /// Returns true if the font was loaded with font_options::synthetic_bold.
            [[nodiscard]] bool is_synthetic_bold() const noexcept;

            /// Returns how many distinct glyphs didn't fit in the atlas so far (they are drawn as the fallback).
            [[nodiscard]] std::size_t overflowed_glyphs() const noexcept;

            struct impl; // the implementation's state (opaque)

        private:
            explicit font(std::unique_ptr <impl> state);
            std::unique_ptr <impl> m_impl;

            friend class context;
    };
}
