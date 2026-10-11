#pragma once

/**
 * @file sdlpp_texture.hh
 * @brief nkx::sdlpp::texture: an owned lib_sdlpp texture that makes the nk_image and nk_nine_slice values Nuklear
 * draws.
 */

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/nuklear.hh>

#include <sdlpp/image/image.hh>
#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/surface.hh>
#include <sdlpp/video/texture.hh>

namespace nkx::sdlpp {
    /// How a texture is sampled when drawn at another size.
    enum class scale_mode {
        linear = SDL_SCALEMODE_LINEAR,  ///< Smooth.
        nearest = SDL_SCALEMODE_NEAREST ///< Sharp pixels (pixel art).
    };

    /// Options of the nkx::sdlpp::texture factories.
    struct texture_options {
        scale_mode scaling = scale_mode::linear; ///< How the texture is sampled when drawn at another size.
    };

    namespace detail {
        /// An error result whose message starts with "nkx::sdlpp::texture: ".
        template<typename... Args>
        [[nodiscard]] auto texture_error(const Args&... args) {
            return make_unexpected(std::string(nkx::detail::format_text("nkx::sdlpp::texture: ", args...)));
        }
    }

    /**
     * @brief An image texture for the UI: any format lib_sdlpp's image loader reads (onyx_image: PNG, BMP, ...),
     * a surface, or RGBA pixels; makes the images, sub-images and nine-slices Nuklear draws.
     *
     * @code
     * auto icons = nkx::sdlpp::texture::load(renderer, "icons.png");
     * nkx::button(ctx, icons->image(), "Open");
     * nkx::image(ctx, icons->sub_image({0, 0, 32, 32}));
     * @endcode
     *
     * The images carry the texture's size, so sub-images and nine-slices address its pixels. Nuklear keeps only
     * the handle until the frame is rendered: keep the texture alive while frames use its images. Moving it keeps
     * them valid; destroying it doesn't. Textures made by the factories blend with their alpha channel. A texture is
     * movable, not copyable; a default-constructed one is empty.
     */
    class texture {
        public:
            /// An empty texture.
            texture() = default;

            /// Takes ownership of a lib_sdlpp texture, keeping its blend and scale modes as they are.
            explicit texture(::sdlpp::texture owned)
                : m_texture(std::move(owned)) {
                if (m_texture) {
                    if (auto size = m_texture.get_size()) {
                        m_width = size->width;
                        m_height = size->height;
                    }
                }
            }

            /**
             * @brief Loads an image file, in any format lib_sdlpp's image loader reads.
             * @param renderer The renderer the texture is for.
             * @param path     The file.
             * @param options  How the texture is sampled.
             * @return The texture, or an error message.
             */
            [[nodiscard]] static expected <texture, std::string> load(::sdlpp::renderer& renderer,
                                                                     const std::filesystem::path& path,
                                                                     const texture_options& options = {}) {
                auto surface = ::sdlpp::image::load(path);
                if (!surface) {
                    return detail::texture_error("can't load '", path.string(), "': ", surface.error());
                }
                return from_surface(renderer, *surface, options);
            }

            /**
             * @brief Makes a texture with the pixels of `surface` (the surface stays yours).
             * @param renderer The renderer the texture is for.
             * @param surface  The pixels.
             * @param options  How the texture is sampled.
             * @return The texture, or an error message.
             */
            [[nodiscard]] static expected <texture, std::string> from_surface(::sdlpp::renderer& renderer,
                                                                             const ::sdlpp::surface& surface,
                                                                             const texture_options& options = {}) {
                auto made = ::sdlpp::texture::create(renderer, surface);
                if (!made) {
                    return detail::texture_error("can't create a texture: ", made.error());
                }
                return finish(std::move(*made), options);
            }

            /**
             * @brief Makes a texture from RGBA pixels, 4 bytes each (R, G, B, A in memory order), row by row.
             * @param renderer The renderer the texture is for.
             * @param width    The width in pixels; positive (a debug build checks).
             * @param height   The height in pixels; positive (a debug build checks).
             * @param rgba     Exactly `width * height * 4` bytes; another size returns an error.
             * @param options  How the texture is sampled.
             * @return The texture, or an error message.
             */
            [[nodiscard]] static expected <texture, std::string> from_pixels(::sdlpp::renderer& renderer, int width,
                                                                            int height,
                                                                            std::span <const std::uint8_t> rgba,
                                                                            const texture_options& options = {}) {
                DEBUG_ENFORCE(width > 0 && height > 0 && "nkx::sdlpp::texture::from_pixels: the size must be positive");
                if (rgba.size() != static_cast <std::size_t>(width) * static_cast <std::size_t>(height) * 4u) {
                    return detail::texture_error(rgba.size(), " bytes for ", width, "x", height, " RGBA pixels (",
                                                 width * height * 4, " expected)");
                }
                auto made = ::sdlpp::texture::create(renderer,
                                                     static_cast <::sdlpp::pixel_format_enum>(SDL_PIXELFORMAT_RGBA32),
                                                     ::sdlpp::texture_access::static_access, width, height);
                if (!made) {
                    return detail::texture_error("can't create a texture: ", made.error());
                }
                if (auto updated = made->update(rgba.data(), width * 4); !updated) {
                    return detail::texture_error("can't upload the pixels: ", updated.error());
                }
                return finish(std::move(*made), options);
            }

            /// Returns the SDL texture (null when empty).
            [[nodiscard]] SDL_Texture* native() const noexcept { return m_texture.get(); }
            /// Returns the owned lib_sdlpp texture.
            [[nodiscard]] const ::sdlpp::texture& sdlpp_texture() const noexcept { return m_texture; }
            /// Returns the width in pixels (0 when empty).
            [[nodiscard]] int width() const noexcept { return m_width; }
            /// Returns the height in pixels (0 when empty).
            [[nodiscard]] int height() const noexcept { return m_height; }
            /// Returns the size in pixels.
            [[nodiscard]] nkx::size size() const noexcept { return {m_width, m_height}; }
            /// Returns true unless the texture is empty.
            [[nodiscard]] explicit operator bool() const noexcept { return static_cast <bool>(m_texture); }

            /**
             * @brief Returns the whole texture as an image.
             * @pre The texture isn't empty and is at most 65535 pixels on each side (debug builds check).
             */
            [[nodiscard]] struct nk_image image() const {
                return sub_image(nk_rect(0, 0, static_cast <float>(m_width), static_cast <float>(m_height)));
            }

            /**
             * @brief Returns a region of the texture as an image (e.g. one icon of an atlas).
             * @param region The region in the texture's pixels; it must have a positive size and lie inside the
             *               texture (debug builds check).
             */
            [[nodiscard]] struct nk_image sub_image(nkx::rect region) const {
                const struct nk_rect r = checked_region(region);
                return nk_subimage_ptr(native(), size_u16(m_width), size_u16(m_height), r);
            }

            /**
             * @brief Returns the whole texture as a nine-slice, for skinning windows and buttons.
             *
             * The corners keep their size, the edges stretch along their length and the center fills the rest.
             *
             * @param left   The left border's width, in pixels.
             * @param top    The top border's height, in pixels.
             * @param right  The right border's width, in pixels.
             * @param bottom The bottom border's height, in pixels.
             * @pre The borders fit in the texture (debug builds check).
             */
            [[nodiscard]] struct nk_nine_slice nine_slice(nk_ushort left, nk_ushort top, nk_ushort right,
                                                          nk_ushort bottom) const {
                return sub_nine_slice(nk_rect(0, 0, static_cast <float>(m_width), static_cast <float>(m_height)), left,
                                      top, right, bottom);
            }

            /**
             * @brief Returns a region of the texture as a nine-slice (see nine_slice()).
             * @param region The region in the texture's pixels; it must lie inside the texture.
             * @param left   The left border's width, in pixels.
             * @param top    The top border's height, in pixels.
             * @param right  The right border's width, in pixels.
             * @param bottom The bottom border's height, in pixels.
             * @pre The borders fit in the region (debug builds check).
             */
            [[nodiscard]] struct nk_nine_slice sub_nine_slice(nkx::rect region, nk_ushort left, nk_ushort top,
                                                              nk_ushort right, nk_ushort bottom) const {
                const struct nk_rect r = checked_region(region);
                DEBUG_ENFORCE(static_cast <float>(left + right) <= r.w && static_cast <float>(top + bottom) <= r.h &&
                              "nkx::sdlpp::texture: the nine-slice borders don't fit in the region");
                return nk_sub9slice_ptr(native(), size_u16(m_width), size_u16(m_height), r, left, top, right, bottom);
            }

        private:
            static expected <texture, std::string> finish(::sdlpp::texture made, const texture_options& options) {
                (void)made.set_blend_mode(::sdlpp::blend_mode::blend);
                (void)made.set_scale_mode(static_cast <::sdlpp::scale_mode>(options.scaling));
                return texture(std::move(made));
            }

            [[nodiscard]] struct nk_rect checked_region(struct nk_rect r) const {
                DEBUG_ENFORCE(static_cast <bool>(m_texture) && "nkx::sdlpp::texture: empty texture");
                DEBUG_ENFORCE(r.x >= 0 && r.y >= 0 && r.w > 0 && r.h > 0 &&
                              r.x + r.w <= static_cast <float>(m_width) && r.y + r.h <= static_cast <float>(m_height) &&
                              "nkx::sdlpp::texture: the region must lie inside the texture");
                return r;
            }

            /// Nuklear stores image sizes in 16 bits.
            [[nodiscard]] static nk_ushort size_u16(int size) {
                DEBUG_ENFORCE(size <= 0xFFFF && "nkx::sdlpp::texture: Nuklear images are at most 65535 pixels wide");
                return static_cast <nk_ushort>(size);
            }

            ::sdlpp::texture m_texture;
            int m_width = 0;
            int m_height = 0;
    };
}
