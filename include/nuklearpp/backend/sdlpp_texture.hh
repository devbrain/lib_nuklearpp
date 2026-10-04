#pragma once

/**
 * @file sdlpp_texture.hh
 * @brief nkx::sdlpp::texture: an owned lib_sdlpp texture that makes the nk_image / nk_nine_slice values Nuklear draws
 */

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/detail/geometry.hh>
#include <nuklearpp/nuklear.hh>

#include <sdlpp/image/image.hh>
#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/surface.hh>
#include <sdlpp/video/texture.hh>

namespace nkx::sdlpp {
    /// How a texture is sampled when drawn at another size
    enum class scale_mode {
        linear = SDL_SCALEMODE_LINEAR,  ///< smooth
        nearest = SDL_SCALEMODE_NEAREST ///< sharp pixels (pixel art)
    };

    /// Options of the nkx::sdlpp::texture factories
    struct texture_options {
        scale_mode scaling = scale_mode::linear;
    };

    namespace detail {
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
     * nkx::image(ctx, icons->sub_image(nk_rect(0, 0, 32, 32)));
     * @endcode
     *
     * The images carry the texture's size, so sub-images and nine-slices address its pixels. Nuklear keeps only
     * the handle until the frame is rendered: keep the texture alive while frames use its images. Moving it keeps
     * them valid; destroying it doesn't.
     */
    class texture {
        public:
            texture() = default;

            /// Takes ownership of a lib_sdlpp texture
            explicit texture(::sdlpp::texture owned)
                : m_texture(std::move(owned)) {
                if (m_texture) {
                    if (auto size = m_texture.get_size()) {
                        m_width = size->width;
                        m_height = size->height;
                    }
                }
            }

            /// An image file, in any format lib_sdlpp's image loader reads
            [[nodiscard]] static expected <texture, std::string> load(::sdlpp::renderer& renderer,
                                                                     const std::filesystem::path& path,
                                                                     const texture_options& options = {}) {
                auto surface = ::sdlpp::image::load(path);
                if (!surface) {
                    return detail::texture_error("can't load '", path.string(), "': ", surface.error());
                }
                return from_surface(renderer, *surface, options);
            }

            /// A texture with the pixels of `surface` (the surface stays yours)
            [[nodiscard]] static expected <texture, std::string> from_surface(::sdlpp::renderer& renderer,
                                                                             const ::sdlpp::surface& surface,
                                                                             const texture_options& options = {}) {
                auto made = ::sdlpp::texture::create(renderer, surface);
                if (!made) {
                    return detail::texture_error("can't create a texture: ", made.error());
                }
                return finish(std::move(*made), options);
            }

            /// A texture from `width` x `height` RGBA pixels, 4 bytes each (R, G, B, A in memory order), row by row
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

            [[nodiscard]] SDL_Texture* native() const noexcept { return m_texture.get(); }
            [[nodiscard]] const ::sdlpp::texture& sdlpp_texture() const noexcept { return m_texture; }
            [[nodiscard]] int width() const noexcept { return m_width; }
            [[nodiscard]] int height() const noexcept { return m_height; }
            [[nodiscard]] explicit operator bool() const noexcept { return static_cast <bool>(m_texture); }

            /// The whole texture
            [[nodiscard]] struct nk_image image() const {
                return sub_image(nk_rect(0, 0, static_cast <float>(m_width), static_cast <float>(m_height)));
            }

            /// A region of the texture, in pixels (e.g. one icon of an atlas)
            template<nkx::detail::rect_like Rect>
            [[nodiscard]] struct nk_image sub_image(const Rect& region) const {
                const struct nk_rect r = checked_region(nkx::detail::to_nk(region));
                return nk_subimage_ptr(native(), size_u16(m_width), size_u16(m_height), r);
            }

            /// The whole texture as a nine-slice: borders of `left`, `top`, `right`, `bottom` pixels keep their size,
            /// the edges stretch along them and the center fills the rest (for skinning windows and buttons)
            [[nodiscard]] struct nk_nine_slice nine_slice(nk_ushort left, nk_ushort top, nk_ushort right,
                                                          nk_ushort bottom) const {
                return sub_nine_slice(nk_rect(0, 0, static_cast <float>(m_width), static_cast <float>(m_height)), left,
                                      top, right, bottom);
            }

            /// A region of the texture as a nine-slice (see nine_slice)
            template<nkx::detail::rect_like Rect>
            [[nodiscard]] struct nk_nine_slice sub_nine_slice(const Rect& region, nk_ushort left, nk_ushort top,
                                                              nk_ushort right, nk_ushort bottom) const {
                const struct nk_rect r = checked_region(nkx::detail::to_nk(region));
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

            /// Nuklear stores image sizes in 16 bits
            [[nodiscard]] static nk_ushort size_u16(int size) {
                DEBUG_ENFORCE(size <= 0xFFFF && "nkx::sdlpp::texture: Nuklear images are at most 65535 pixels wide");
                return static_cast <nk_ushort>(size);
            }

            ::sdlpp::texture m_texture;
            int m_width = 0;
            int m_height = 0;
    };
}
