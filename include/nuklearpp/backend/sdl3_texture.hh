#pragma once

/**
 * @file sdl3_texture.hh
 * @brief nkx::sdl3::texture: an owned SDL_Texture that makes the nk_image / nk_nine_slice values Nuklear draws
 */

#include <cstdint>
#include <span>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include <failsafe/enforce.hh>
#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/detail/geometry.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx::sdl3 {
    /// How a texture is sampled when drawn at another size
    enum class scale_mode {
        linear = SDL_SCALEMODE_LINEAR,  ///< smooth
        nearest = SDL_SCALEMODE_NEAREST ///< sharp pixels (pixel art)
    };

    namespace detail {
        /// An error of the texture factories: the arguments joined without separators
        template<typename... Args>
        [[nodiscard]] auto texture_error(const Args&... args) {
            return make_unexpected(std::string(nkx::detail::format_text("nkx::sdl3::texture: ", args...)));
        }
    }

    /// Options of the nkx::sdl3::texture factories
    struct texture_options {
        scale_mode scaling = scale_mode::linear;
    };

    /**
     * @brief An owned SDL_Texture of the renderer the SDL3 backend draws with; makes the images Nuklear draws.
     *
     * @code
     * auto icons = nkx::sdl3::texture::load(renderer, "icons.png");   // BMP or PNG
     * if (!icons) SDL_Log("%s", icons.error().c_str());
     * nkx::button(ctx, icons->image(), "Open");
     * nkx::image(ctx, icons->sub_image(nk_rect(0, 0, 32, 32)));      // one cell of an atlas
     * nkx::style(ctx).window.fixed_background = nkx::item(frame->nine_slice(8, 8, 8, 8));
     * @endcode
     *
     * - The images carry the texture's size, so sub-images and nine-slices address pixels of it.
     * - Nuklear keeps only the texture's handle until nk_sdl_render: keep the texture alive until the frames that
     *   use its images are rendered. Moving a texture keeps its images valid; destroying it does not.
     */
    class texture {
        public:
            texture() noexcept = default;

            /// Takes ownership of `native` (may be null: an empty texture)
            explicit texture(SDL_Texture* native) noexcept
                : m_texture(native) {
                if (m_texture != nullptr) {
                    float w = 0;
                    float h = 0;
                    SDL_GetTextureSize(m_texture, &w, &h);
                    m_width = static_cast<int>(w);
                    m_height = static_cast<int>(h);
                }
            }

            ~texture() {
                if (m_texture != nullptr) {
                    SDL_DestroyTexture(m_texture);
                }
            }

            texture(texture&& other) noexcept
                : m_texture(std::exchange(other.m_texture, nullptr)),
                  m_width(std::exchange(other.m_width, 0)),
                  m_height(std::exchange(other.m_height, 0)) {
            }

            texture& operator=(texture&& other) noexcept {
                if (this != &other) {
                    texture old(std::move(*this));
                    m_texture = std::exchange(other.m_texture, nullptr);
                    m_width = std::exchange(other.m_width, 0);
                    m_height = std::exchange(other.m_height, 0);
                }
                return *this;
            }

            texture(const texture&) = delete;
            texture& operator=(const texture&) = delete;

            /// Loads a BMP or PNG file (SDL_LoadSurface)
            template<nkx::detail::text_like Path>
            [[nodiscard]] static expected<texture, std::string> load(SDL_Renderer* renderer, const Path& path,
                                                                     const texture_options& options = {}) {
                const auto file = nkx::detail::to_null_terminated(path);
                SDL_Surface* surface = SDL_LoadSurface(file.c_str());
                if (surface == nullptr) {
                    return detail::texture_error("can't load '", file.c_str(), "': ", SDL_GetError());
                }
                auto made = from_surface(renderer, surface, options);
                SDL_DestroySurface(surface);
                return made;
            }

            /// A texture with the pixels of `surface` (the surface stays yours)
            [[nodiscard]] static expected<texture, std::string> from_surface(SDL_Renderer* renderer, SDL_Surface* surface,
                                                                             const texture_options& options = {}) {
                DEBUG_ENFORCE(renderer != nullptr && surface != nullptr &&
                              "nkx::sdl3::texture::from_surface: null renderer or surface");
                SDL_Texture* native = SDL_CreateTextureFromSurface(renderer, surface);
                if (native == nullptr) {
                    return detail::texture_error("can't create a texture: ", SDL_GetError());
                }
                SDL_SetTextureScaleMode(native, static_cast<SDL_ScaleMode>(options.scaling));
                return texture(native);
            }

            /// A texture from `width` x `height` RGBA pixels, 4 bytes each (R, G, B, A in memory order), row by row
            [[nodiscard]] static expected<texture, std::string> from_pixels(SDL_Renderer* renderer, int width, int height,
                                                                            std::span<const std::uint8_t> rgba,
                                                                            const texture_options& options = {}) {
                DEBUG_ENFORCE(width > 0 && height > 0 && "nkx::sdl3::texture::from_pixels: the size must be positive");
                if (rgba.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u) {
                    return detail::texture_error(rgba.size(), " bytes for ", width, "x", height,
                                            " RGBA pixels (", width * height * 4, " expected)");
                }
                // The surface only borrows the pixels for the copy into the texture: it never writes them
                SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32,
                                                             const_cast<std::uint8_t*>(rgba.data()), width * 4);
                if (surface == nullptr) {
                    return detail::texture_error("can't wrap the pixels: ", SDL_GetError());
                }
                auto made = from_surface(renderer, surface, options);
                SDL_DestroySurface(surface);
                return made;
            }

            [[nodiscard]] SDL_Texture* native() const noexcept { return m_texture; }
            [[nodiscard]] int width() const noexcept { return m_width; }
            [[nodiscard]] int height() const noexcept { return m_height; }
            [[nodiscard]] explicit operator bool() const noexcept { return m_texture != nullptr; }

            /// The whole texture
            [[nodiscard]] struct nk_image image() const {
                return sub_image(nk_rect(0, 0, static_cast<float>(m_width), static_cast<float>(m_height)));
            }

            /// A region of the texture, in pixels (e.g. one icon of an atlas)
            template<nkx::detail::rect_like Rect>
            [[nodiscard]] struct nk_image sub_image(const Rect& region) const {
                const struct nk_rect r = checked_region(nkx::detail::to_nk(region));
                return nk_subimage_ptr(m_texture, size_u16(m_width), size_u16(m_height), r);
            }

            /// The whole texture as a nine-slice: borders of `left`, `top`, `right`, `bottom` pixels keep their size,
            /// the edges stretch along them and the center fills the rest (for skinning windows and buttons)
            [[nodiscard]] struct nk_nine_slice nine_slice(nk_ushort left, nk_ushort top, nk_ushort right,
                                                          nk_ushort bottom) const {
                return sub_nine_slice(nk_rect(0, 0, static_cast<float>(m_width), static_cast<float>(m_height)), left,
                                      top, right, bottom);
            }

            /// A region of the texture as a nine-slice (see nine_slice)
            template<nkx::detail::rect_like Rect>
            [[nodiscard]] struct nk_nine_slice sub_nine_slice(const Rect& region, nk_ushort left, nk_ushort top,
                                                              nk_ushort right, nk_ushort bottom) const {
                const struct nk_rect r = checked_region(nkx::detail::to_nk(region));
                DEBUG_ENFORCE(static_cast<float>(left + right) <= r.w && static_cast<float>(top + bottom) <= r.h &&
                              "nkx::sdl3::texture: the nine-slice borders don't fit in the region");
                return nk_sub9slice_ptr(m_texture, size_u16(m_width), size_u16(m_height), r, left, top, right, bottom);
            }

        private:
            [[nodiscard]] struct nk_rect checked_region(struct nk_rect r) const {
                DEBUG_ENFORCE(m_texture != nullptr && "nkx::sdl3::texture: empty texture");
                DEBUG_ENFORCE(r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 &&
                              r.x + r.w <= static_cast<float>(m_width) && r.y + r.h <= static_cast<float>(m_height) &&
                              "nkx::sdl3::texture: the region must lie inside the texture");
                return r;
            }

            /// Nuklear stores image sizes in 16 bits
            [[nodiscard]] static nk_ushort size_u16(int size) {
                DEBUG_ENFORCE(size <= 0xFFFF && "nkx::sdl3::texture: Nuklear images are at most 65535 pixels wide");
                return static_cast<nk_ushort>(size);
            }

            SDL_Texture* m_texture = nullptr;
            int m_width = 0;
            int m_height = 0;
    };
}
