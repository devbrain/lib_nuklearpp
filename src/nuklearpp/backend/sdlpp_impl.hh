#pragma once

/**
 * @file sdlpp_impl.hh
 * @brief Private state of nkx::sdlpp::context and nkx::sdlpp::font (shared by their implementation files)
 */

#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_set>
#include <variant>
#include <vector>

#include <nuklearpp/backend/sdlpp_context.hh>
#include <nuklearpp/backend/sdlpp_font.hh>

#include <onyx_font/bitmap_font.hh>
#include <onyx_font/text/glyph_cache.hh>
#include <onyx_font/vector_font.hh>
#if defined(ONYX_FONT_HAS_LOADER_TTF)
#include <onyx_font/ttf_font.hh>
#endif

#include <sdlpp/video/texture.hh>

namespace nkx::sdlpp {
    /**
     * @brief One page of a font's glyph atlas, as onyx_font's glyph cache fills it: coverage bytes, plus the region
     * written since the last upload to the texture.
     */
    /// Glyphs being written are emboldened (set while a synthetic-bold font's cache rasterizes)
    inline thread_local bool embolden_writes = false;

    /// Sets embolden_writes for a scope
    class embolden_scope {
        public:
            explicit embolden_scope(bool on) noexcept
                : m_saved(embolden_writes) {
                embolden_writes = on;
            }
            ~embolden_scope() { embolden_writes = m_saved; }
            embolden_scope(const embolden_scope&) = delete;
            embolden_scope& operator=(const embolden_scope&) = delete;

        private:
            bool m_saved;
    };

    class atlas_page {
        public:
            atlas_page(int width, int height)
                : m_width(width),
                  m_height(height),
                  m_alpha(static_cast <std::size_t>(width) * static_cast <std::size_t>(height), 0) {
            }

            [[nodiscard]] int width() const noexcept { return m_width; }
            [[nodiscard]] int height() const noexcept { return m_height; }

            void write_alpha(int x, int y, int w, int h, const std::uint8_t* pixels, int stride) {
                if (pixels == nullptr || w <= 0 || h <= 0) {
                    return;
                }
                const int x0 = std::max(x, 0);
                const int y0 = std::max(y, 0);
                const int x1 = std::min(x + w, m_width);
                const int y1 = std::min(y + h, m_height);
                if (x0 >= x1 || y0 >= y1) {
                    return;
                }
                for (int row = y0; row < y1; ++row) {
                    std::memcpy(m_alpha.data() + static_cast <std::size_t>(row) * static_cast <std::size_t>(m_width) +
                                    static_cast <std::size_t>(x0),
                                pixels + static_cast <std::ptrdiff_t>(row - y) * stride + (x0 - x),
                                static_cast <std::size_t>(x1 - x0));
                }
                int right = x1;
                if (embolden_writes && x1 < m_width) {
                    // Each pixel also one to the right (into the glyph's padding), right to left so it reads originals
                    for (int row = y0; row < y1; ++row) {
                        std::uint8_t* line = m_alpha.data() + static_cast <std::size_t>(row) * static_cast <std::size_t>(m_width);
                        line[x1] = 0;
                        for (int col = x1; col > x0; --col) {
                            line[col] = std::max(line[col], line[col - 1]);
                        }
                    }
                    right = x1 + 1;
                }
                mark(x0, y0, right, y1);
            }

            [[nodiscard]] const std::vector <std::uint8_t>& alpha() const noexcept { return m_alpha; }

            /// The region written since the last call, as [x0, y0, x1, y1); false if none
            bool take_dirty(int& x0, int& y0, int& x1, int& y1) const {
                if (!m_dirty) {
                    return false;
                }
                x0 = m_x0;
                y0 = m_y0;
                x1 = m_x1;
                y1 = m_y1;
                m_dirty = false;
                return true;
            }

            /// Marks the whole page for upload (a new texture's first contents)
            void mark_all() { mark(0, 0, m_width, m_height); }

        private:
            void mark(int x0, int y0, int x1, int y1) const {
                if (!m_dirty) {
                    m_x0 = x0;
                    m_y0 = y0;
                    m_x1 = x1;
                    m_y1 = y1;
                    m_dirty = true;
                    return;
                }
                m_x0 = std::min(m_x0, x0);
                m_y0 = std::min(m_y0, y0);
                m_x1 = std::max(m_x1, x1);
                m_y1 = std::max(m_y1, y1);
            }

            int m_width;
            int m_height;
            std::vector <std::uint8_t> m_alpha;
            // The dirty region is bookkeeping for uploads, changed through const access to the cache's pages
            mutable bool m_dirty = false;
            mutable int m_x0 = 0, m_y0 = 0, m_x1 = 0, m_y1 = 0;
    };

    static_assert(onyx_font::atlas_surface <atlas_page>);

    struct font::impl {
        context::impl* owner = nullptr; ///< the context the font uploads with (null once it is gone)
        std::vector <std::uint8_t> data; ///< the file's bytes (outline fonts refer to them)
#if defined(ONYX_FONT_HAS_LOADER_TTF)
        std::variant <std::monostate, onyx_font::bitmap_font, onyx_font::vector_font, onyx_font::ttf_font> loaded;
#else
        std::variant <std::monostate, onyx_font::bitmap_font, onyx_font::vector_font> loaded;
#endif
        std::unique_ptr <onyx_font::glyph_cache <atlas_page>> cache;
        ::sdlpp::texture texture;
        struct nk_user_font user{};
        float size = 0;
        float ascent = 0;
        int atlas_size = 0;
        bool bitmap = false;
        bool bold = false; ///< synthetic bold: glyphs are a pixel wider and advance a pixel more
        char32_t fallback = U'?';
        std::unordered_set <char32_t> overflowed;
        std::vector <std::uint8_t> rgba; ///< scratch for uploads

        /// The glyph to draw for `cp`: from the first atlas page, or the fallback
        const onyx_font::cached_glyph& glyph(char32_t cp);
        /// Uploads the atlas region written since the last upload
        void upload();
    };

    struct context::impl {
        ::sdlpp::renderer* renderer = nullptr;
        context_options options;
        struct nk_allocator allocator{};
        struct nk_context ctx{};
        bool initialized = false;
        struct nk_buffer cmds{};
        struct nk_buffer vertices{};
        struct nk_buffer elements{};
        std::vector <font::impl*> fonts; ///< fonts to upload before drawing
        std::unique_ptr <font> default_bios_font;
#ifdef NK_INCLUDE_FONT_BAKING
        bool baked_atlas = false;
        struct nk_font_atlas atlas{}; ///< the proggy default font's, baked by Nuklear
        ::sdlpp::texture atlas_texture;
#endif
        const struct nk_user_font* default_font = nullptr;
        bool text_input = false;
        bool insert_mode = false;
        /// The Nuklear keys pressed and not released yet: a press withheld (Alt held, a letter without Ctrl) sends
        /// nothing, a release only goes to a key held (Nuklear counts each call: two in a frame read as a press)
        std::array<bool, NK_KEY_MAX> held{};
        std::uint64_t last_ticks = 0;
    };
}
