//
// Created by igor on 10/12/2026.
//

#pragma once

/**
 * @file image_ref.hh
 * @brief nkx::image_ref: what the library takes as an image, made from Nuklear's nk_image or from any type whose
 * own library converts it with a to_nk_image() function.
 *
 * Nuklear's nk_image only names a texture of the renderer backend: a handle, the texture's size and the region
 * shown. Functions and option fields that take an image take an nkx::image_ref, which converts from
 * - an nk_image;
 * - any type T for which a function `nk_image to_nk_image(const T&)` is found by argument-dependent lookup, that
 *   is, declared in T's namespace. A renderer's own picture handle is then passed wherever an image is taken:
 *
 * @code
 * namespace game {
 *     struct picture { int id; nk_ushort w, h; };
 *     inline struct nk_image to_nk_image(const picture& p) {
 *         return nk_subimage_id(p.id, p.w, p.h, nk_rect(0, 0, p.w, p.h));
 *     }
 * }
 *
 * nkx::image(ctx, coin);                                    // coin is a game::picture
 * if (nkx::button(ctx, coin, "Buy")) { ... }                // an icon
 * nkx::ui::tree_node_options options{.icon = coin};         // an option field
 * @endcode
 *
 * The backend that draws the frame turns the handle back into its texture.
 */

#include <concepts>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx {
    namespace detail::image_hook {
        // Only argument-dependent lookup may find a type's conversion: this declaration hides every to_nk_image of
        // the enclosing namespaces from the unqualified call below.
        void to_nk_image() = delete;

        /// T's library converts it to an nk_image with a to_nk_image(const T&) found by argument-dependent lookup,
        /// returning an nk_image by value or by reference (an atlas's table).
        template<typename T>
        concept convertible = requires(const T& t) { to_nk_image(t); } &&
                              std::same_as<std::remove_cvref_t<decltype(to_nk_image(std::declval<const T&>()))>,
                                           struct nk_image>;

        /// Converts `image` with its library's to_nk_image.
        template<convertible T>
        [[nodiscard]] constexpr struct nk_image convert(const T& image) {
            return to_nk_image(image);
        }
    }

    /**
     * @brief An image as the library takes one: Nuklear's nk_image, or anything its library converts to one (see
     * this file's description).
     *
     * It holds the nk_image (a handle, not the pixels), so it is trivially copyable and may outlive what it was made
     * from; the texture it names must outlive every frame that draws it, as for any nk_image.
     */
    class image_ref {
        public:
            /// Refers to the texture `image` names.
            constexpr image_ref(const struct nk_image& image) noexcept // NOLINT(google-explicit-constructor)
                : m_image(image) {
            }

            /// Refers to `image` through its library's to_nk_image().
            template<typename T>
                requires (!std::same_as<T, image_ref> && detail::image_hook::convertible<T>)
            constexpr image_ref(const T& image) // NOLINT(google-explicit-constructor)
                : m_image(detail::image_hook::convert(image)) {
            }

            /// Returns Nuklear's image.
            [[nodiscard]] constexpr const struct nk_image& native() const noexcept { return m_image; }

            /// Returns Nuklear's image, for Nuklear's functions.
            constexpr operator const struct nk_image&() const noexcept { return m_image; } // NOLINT

        private:
            struct nk_image m_image;
    };

    /// Any type the library takes as an image: an nk_image, an nkx::image_ref, or a type with a to_nk_image().
    template<typename T>
    concept image_like = std::convertible_to<const T&, image_ref>;

    /**
     * @brief Makes a nine-slice image for nkx::canvas::nine_slice and nkx::item: the corners keep their size, the
     * edges stretch along their length and the middle both ways.
     *
     * @code
     * nkx::style(ctx).window.fixed_background = nkx::item(nkx::nine_slice_image(panel, 4, 4, 4, 4));
     * @endcode
     *
     * @param image The image; the slices are cut from its region.
     * @param left, top, right, bottom The borders' widths, in the image's pixels.
     * @return The nine-slice, for nkx::item or a style field.
     * @pre The image has a region (Nuklear's sub-image form, as nk_subimage_* make it) and the borders fit in it. A
     *      debug build traps otherwise; a release build draws what Nuklear makes of it.
     */
    [[nodiscard]] inline struct nk_nine_slice nine_slice_image(image_ref image, nk_ushort left, nk_ushort top,
                                                               nk_ushort right, nk_ushort bottom) noexcept {
        const struct nk_image& img = image.native();
        DEBUG_ENFORCE(img.region[2] != 0 && img.region[3] != 0 &&
            "nkx::nine_slice_image: the image needs a region (a sub-image) to cut the slices from");
        DEBUG_ENFORCE(left + right <= img.region[2] && top + bottom <= img.region[3] &&
            "nkx::nine_slice_image: the borders don't fit in the image's region");
        struct nk_nine_slice slice{};
        slice.img = img;
        slice.l = left;
        slice.t = top;
        slice.r = right;
        slice.b = bottom;
        return slice;
    }
}
