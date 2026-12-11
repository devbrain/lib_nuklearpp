//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file style.hh
 * @brief Access to the context's style, style items, temporary style overrides and disabled widget blocks.
 *
 * Nuklear keeps all widget appearance in one `nk_style` struct per context; nkx::style() returns it for direct
 * reading and writing. Permanent changes (a skin) are plain assignments. Temporary changes go through
 * nkx::style_override (one field) or nkx::style_scope (several fields), which restore the previous values when they
 * are destroyed; the nkx_style_override macro wraps the first in a block. nkx::item() builds the `nk_style_item`
 * backgrounds the style uses, and nkx::disabled / nkx_disabled dim a block of widgets and make them ignore input.
 *
 * @code
 * nkx::style(ctx).button.rounding = 0.0f;                     // permanent
 * nkx_style_override(nkx::style(ctx).button.normal, nk_rgb(170, 40, 40)) {
 *     if (nkx::button(ctx, "Delete")) { remove(); }           // temporary
 * }
 * nkx_disabled(ctx, !can_save) { if (nkx::button(ctx, "Save")) { save(); } }
 * @endcode
 */

#include <array>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/image_ref.hh>

namespace nkx {
    /**
     * @brief Returns the context's style, Nuklear's `nk_style`, for direct reading and writing.
     *
     * A skin is a function that writes fields once (`nkx::style(ctx).button.rounding = 0.0f;`); the changes last
     * until they are changed again. For temporary changes use nkx::style_override or nkx::style_scope.
     *
     * @param ctx The context whose style is returned.
     * @return A reference into the context; it stays valid as long as the context lives.
     */
    [[nodiscard]] inline struct nk_style& style(context_ref ctx) noexcept {
        return ctx.native()->style;
    }

    // =========================================================================
    // Style items: the background of a widget state (a color, an image, a nine-slice, or nothing)
    // =========================================================================

    /**
     * @brief Makes a solid-color background from any color type the library accepts.
     * @tparam Color A color type (nk_color, nk_colorf, nkx color types, ...).
     * @param color The background color.
     * @return An `nk_style_item` of type NK_STYLE_ITEM_COLOR.
     */
    template<detail::color_like Color>
    [[nodiscard]] constexpr struct nk_style_item item(const Color& color) noexcept {
        struct nk_style_item color_item{};
        color_item.type = NK_STYLE_ITEM_COLOR;
        color_item.data.color = detail::to_nk_color(color);
        return color_item;
    }

    /**
     * @brief Makes an image background, stretched over the whole widget.
     * @param image The image: an nk_image, or anything nkx::image_ref converts from. Nuklear stores the handle, so
     *        the texture must outlive every use of the item.
     * @return An `nk_style_item` of type NK_STYLE_ITEM_IMAGE.
     */
    [[nodiscard]] inline struct nk_style_item item(image_ref image) noexcept {
        return nk_style_item_image(image.native());
    }

    /**
     * @brief Makes a nine-slice background: the borders keep their size and the middle is stretched.
     * @param slice The nine-slice image (nkx::nine_slice_image makes one from any image); Nuklear stores the handle,
     *        so the texture must outlive every use of the item.
     * @return An `nk_style_item` of type NK_STYLE_ITEM_NINE_SLICE.
     */
    [[nodiscard]] inline struct nk_style_item item(const struct nk_nine_slice& slice) noexcept {
        return nk_style_item_nine_slice(slice);
    }

    /// No background: a fully transparent color item, the same as Nuklear's nk_style_item_hide().
    inline constexpr struct nk_style_item item_hide = item(nk_color{0, 0, 0, 0});

    // =========================================================================
    // Temporary overrides
    // =========================================================================

    namespace detail {
        /// A number for a float field: any arithmetic type except bool and the character types.
        template<typename V>
        concept style_number = std::is_arithmetic_v <V> && !std::same_as <V, bool> && !std::same_as <V, char> &&
                               !std::same_as <V, char8_t> && !std::same_as <V, char16_t> &&
                               !std::same_as <V, char32_t> && !std::same_as <V, wchar_t>;

        /**
         * @brief Values accepted for a style field of type Slot: the field's own type, plus conversions: any color
         * type for an nk_style_item (a color background) or an nk_color field, any image or a nine-slice for an
         * nk_style_item, bool for an nk_bool field, any number for a float field, any point or size type for an
         * nk_vec2 field, any rectangle type for an nk_rect field. Anything else is refused, so e.g. a number can't
         * land in a color.
         */
        template<typename Slot, typename Value>
        concept style_value_for =
            std::same_as <std::remove_cvref_t <Value>, Slot> ||
            ((std::same_as <Slot, struct nk_style_item> || std::same_as <Slot, struct nk_color>) &&
             color_like <std::remove_cvref_t <Value>>) ||
            (std::same_as <Slot, struct nk_style_item> &&
             (image_like <std::remove_cvref_t <Value>> ||
              std::same_as <std::remove_cvref_t <Value>, struct nk_nine_slice>)) ||
            (std::same_as <Slot, nk_bool> && std::same_as <std::remove_cvref_t <Value>, bool>) ||
            (std::same_as <Slot, float> && style_number <std::remove_cvref_t <Value>>) ||
            (std::same_as <Slot, struct nk_vec2> && dimension2_like <std::remove_cvref_t <Value>>) ||
            (std::same_as <Slot, struct nk_rect> && rect_like <std::remove_cvref_t <Value>>);

        /// The type a braced list makes for a field: `{0, 0}` a point for an nk_vec2, `{x, y, w, h}` a rect for an
        /// nk_rect, the field's own type otherwise.
        template<typename Slot>
        struct style_braced {
            using type = Slot;
        };
        template<>
        struct style_braced <struct nk_vec2> {
            using type = nkx::point;
        };
        template<>
        struct style_braced <struct nk_rect> {
            using type = nkx::rect;
        };
        /// Shorthand for style_braced<Slot>::type.
        template<typename Slot>
        using style_braced_t = typename style_braced <Slot>::type;

        /// A field that takes a braced list (a struct: an nk_vec2, an nk_rect, a color); a number field doesn't.
        template<typename Slot>
        concept style_takes_braces = std::is_class_v <Slot>;

        /// The value goes through the general (deduced) overload: anything accepted except the braced type of a
        /// field that takes braces, which has its own overload.
        template<typename Slot, typename Value>
        concept style_value_general = style_value_for <Slot, Value> &&
                                      (!style_takes_braces <Slot> ||
                                       !std::same_as <std::remove_cvref_t <Value>, style_braced_t <Slot>>);

        /// Converts an accepted value to the field's type.
        template<typename Slot, typename Value>
            requires style_value_for <Slot, Value>
        [[nodiscard]] constexpr Slot to_style_value(const Value& value) noexcept {
            if constexpr (std::same_as <std::remove_cvref_t <Value>, Slot>) {
                return value;
            } else if constexpr (std::same_as <Slot, struct nk_style_item>) {
                return item(value);
            } else if constexpr (std::same_as <Slot, struct nk_color>) {
                return to_nk_color(value);
            } else if constexpr (std::same_as <Slot, float>) {
                return static_cast <float>(value);
            } else if constexpr (std::same_as <Slot, struct nk_vec2>) {
                return to_nk_size(value);
            } else if constexpr (std::same_as <Slot, struct nk_rect>) {
                return to_nk_rect(value);
            } else {
                return value ? nk_true : nk_false;
            }
        }
    }

    /**
     * @brief Sets one style field for the lifetime of the object, then restores its previous value.
     *
     * @code
     * nkx::style_override spacing(nkx::style(ctx).window.spacing.y, 0.0f);
     * nkx::style_override face(nkx::style(ctx).button.normal, nk_rgb(192, 192, 192)); // color -> background
     * @endcode
     *
     * The value must be of the field's own type or convert to it: any color type, any image or a nine-slice for a
     * background (nk_style_item), any color type for an nk_color field, bool for an nk_bool field, any number (not
     * bool or a character) for a float field, any point or size type for an nk_vec2 field, any rectangle type for an
     * nk_rect field. Other values don't compile. Restoring doesn't use Nuklear's style stacks, so there is no depth limit.
     *
     * Window and group style is read when the panel begins or ends (its background at begin, its scrollbar at
     * end): to change it, declare the override before the window or group scope, not inside it.
     *
     * @tparam T The type of the style field (deduced).
     * @warning The field is written again in the destructor, so the style (the context) must outlive the object.
     * @see nkx::style_scope, nkx_style_override
     */
    template<typename T>
    class [[nodiscard]] style_override {
        public:
            /**
             * @brief Saves the field's current value and sets it to `value`.
             * @param slot The style field, usually a member of nkx::style(ctx); kept by reference.
             * @param value The temporary value, of the field's type or a type that converts to it.
             */
            template<typename V>
                requires detail::style_value_general <T, V>
            style_override(T& slot, const V& value)
                : m_slot(slot),
                  m_saved(slot) {
                m_slot = detail::to_style_value <T>(value);
            }

            /**
             * @brief As above, but also accepts a braced list for a struct field: `{0, 0}` makes an nkx::point for
             * an nk_vec2 field, `{x, y, w, h}` an nkx::rect for an nk_rect field.
             * @param slot The style field; kept by reference.
             * @param value The temporary value.
             */
            style_override(T& slot, const detail::style_braced_t <T>& value)
                requires detail::style_takes_braces <T>
                : m_slot(slot),
                  m_saved(slot) {
                m_slot = detail::to_style_value <T>(value);
            }

            /// Restores the value the field had when the object was constructed.
            ~style_override() {
                m_slot = m_saved;
            }

            style_override(const style_override&) = delete;             ///< Not copyable.
            style_override& operator =(const style_override&) = delete; ///< Not copyable.

        private:
            T& m_slot;
            T m_saved;
    };

    /// Deduces the override's type from the field, not from the value.
    template<typename T, typename V>
        requires detail::style_value_general <T, V>
    style_override(T&, const V&) -> style_override <T>;
    /// Deduces the override's type from the field when the value is a braced list.
    template<typename T>
        requires detail::style_takes_braces <T>
    style_override(T&, const detail::style_braced_t <T>&) -> style_override <T>;

    /**
     * @brief Several temporary style changes restored together, in reverse order, when the scope ends.
     *
     * @code
     * auto& mb = nkx::style(ctx).menu_button;
     * nkx::style_scope s;
     * s.set(mb.normal, mb.active)
     *  .set(mb.text_normal, mb.text_active)
     *  .set_if(is_open, mb.hover, mb.active);   // only when is_open
     * @endcode
     *
     * Values follow the rules of nkx::style_override. Saved values are kept inline (no allocation): up to
     * `capacity` changes per scope, each field at most `max_field_size` bytes (whole sub-structs such as
     * nk_style_button are larger: use nkx::style_override for those). A field that is too large doesn't compile.
     * Setting the same field twice is fine: the reverse-order restore brings back the original value.
     *
     * @warning The fields are written again in the destructor, so the style (the context) must outlive the scope.
     * @see nkx::style_override
     */
    class [[nodiscard]] style_scope {
        public:
            /// The most changes one scope can hold.
            static constexpr std::size_t capacity = 16;
            /// The largest field, in bytes, a scope can save.
            static constexpr std::size_t max_field_size = 64;

            /// Creates an empty scope; nothing is changed until set() is called.
            style_scope() = default;

            /// Restores every changed field, last change first.
            ~style_scope() {
                while (m_count > 0) {
                    const entry& e = m_entries[--m_count];
                    std::memcpy(e.slot, e.saved, e.size);
                }
            }

            style_scope(const style_scope&) = delete;             ///< Not copyable.
            style_scope& operator =(const style_scope&) = delete; ///< Not copyable.

            /**
             * @brief Saves a field's current value and sets it to a braced value: `{0, 0}` makes an nkx::point for
             * an nk_vec2 field, `{x, y, w, h}` an nkx::rect for an nk_rect field.
             * @param slot The style field, usually a member of nkx::style(ctx); kept by address until the scope ends.
             * @param value The temporary value.
             * @return `*this`, for chaining.
             * @pre Fewer than `capacity` changes so far. Checked by DEBUG_ENFORCE; in release builds a change past
             *      the capacity is ignored (the field keeps its value).
             */
            template<typename T>
                requires detail::style_takes_braces <T>
            style_scope& set(T& slot, const detail::style_braced_t <T>& value) {
                return set_value(slot, value);
            }

            /**
             * @brief Saves a field's current value and sets it to `value`.
             * @param slot The style field; kept by address until the scope ends.
             * @param value The temporary value, of the field's type or a type that converts to it
             *              (see nkx::style_override).
             * @return `*this`, for chaining.
             * @pre Fewer than `capacity` changes so far. Checked by DEBUG_ENFORCE; in release builds a change past
             *      the capacity is ignored (the field keeps its value).
             */
            template<typename V, typename T>
                requires detail::style_value_general <T, V>
            style_scope& set(T& slot, const V& value) {
                return set_value(slot, value);
            }

            /**
             * @brief As set() with a braced value, but only when `condition` is true; otherwise does nothing.
             * @param condition Whether to make the change.
             * @param slot The style field.
             * @param value The temporary value.
             * @return `*this`, for chaining.
             */
            template<typename T>
                requires detail::style_takes_braces <T>
            style_scope& set_if(bool condition, T& slot, const detail::style_braced_t <T>& value) {
                return condition ? set(slot, value) : *this;
            }

            /**
             * @brief As set(), but only when `condition` is true; otherwise does nothing.
             * @param condition Whether to make the change.
             * @param slot The style field.
             * @param value The temporary value.
             * @return `*this`, for chaining.
             */
            template<typename V, typename T>
                requires detail::style_value_general <T, V>
            style_scope& set_if(bool condition, T& slot, const V& value) {
                return condition ? set(slot, value) : *this;
            }

        private:
            template<typename T, typename V>
            style_scope& set_value(T& slot, const V& value) {
                static_assert(std::is_trivially_copyable_v <T>, "nkx::style_scope: style fields are plain data");
                static_assert(sizeof(T) <= max_field_size,
                              "nkx::style_scope: field too large; use nkx::style_override for whole style structs");
                DEBUG_ENFORCE(m_count < capacity && "nkx::style_scope: too many changes in one scope");
                if (m_count == capacity) {
                    return *this;
                }
                entry& e = m_entries[m_count++];
                e.slot = &slot;
                e.size = sizeof(T);
                std::memcpy(e.saved, &slot, sizeof(T));
                slot = detail::to_style_value <T>(value);
                return *this;
            }

            struct entry {
                void* slot;
                std::size_t size;
                alignas(std::max_align_t) unsigned char saved[max_field_size];
            };

            std::array <entry, capacity> m_entries{};
            std::size_t m_count{0};
    };

    // =========================================================================
    // Disabled widgets
    // =========================================================================

    /**
     * @brief Widgets placed during its lifetime are drawn dimmed and ignore input (nk_widget_disable_begin / end).
     *
     * `disabled(ctx, false)` does nothing, so `nkx_disabled(ctx, !can_save) { save button }` works.
     * Nested blocks are fine: only the outermost active one ends the disabled state (Nuklear's end call would
     * re-enable everything). It applies to the enclosing window, including groups inside it.
     * At the end Nuklear resets the widgets' color factors to 1.0, so custom `color_factor` style values
     * don't survive a disabled block.
     *
     * @see nkx_disabled
     */
    class [[nodiscard]] disabled {
        public:
            /**
             * @brief Starts disabling widgets in the current window when `when` is true.
             * @param ctx The context; it must be inside a window (or group).
             * @param when Whether to disable; false makes the object do nothing.
             * @pre A window is being built. Checked by DEBUG_ENFORCE; in release builds the object does nothing.
             */
            explicit disabled(context_ref ctx, bool when = true)
                : m_ctx(ctx),
                  m_active(begin_disabled(ctx, when)) {
            }

            /// Ends the disabled state if this object started it.
            ~disabled() {
                if (m_active) {
                    nk_widget_disable_end(m_ctx.native());
                }
            }

            disabled(const disabled&) = delete;             ///< Not copyable.
            disabled& operator =(const disabled&) = delete; ///< Not copyable.

        private:
            /// Returns true if this scope disabled the widgets and must end it.
            static bool begin_disabled(context_ref ctx, bool when) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::disabled must be used inside a window");
                if (!when || ctx.native()->current == nullptr || ctx.native()->current->widgets_disabled) {
                    return false;
                }
                nk_widget_disable_begin(ctx.native());
                return true;
            }

            context_ref m_ctx;
            bool m_active;
    };
}


/**
 * @brief One style field has `value` inside the block; the old value comes back at the closing brace. The body
 * always runs.
 *
 * Form: `nkx_style_override(field, value)`, where `field` is a field of nkx::style(ctx) (note: there is no ctx
 * argument) and `value` is a value nkx::style_override accepts for it (the field's type, a color for an
 * nk_style_item or nk_color field, a number for a float field, and so on).
 * @code
 * nkx_style_override(nkx::style(ctx).button.rounding, 10.0f) { (void)nkx::button(ctx, "Rounded"); }
 * nkx_style_override(nkx::style(ctx).button.normal, nk_rgb(170, 40, 40)) { (void)nkx::button(ctx, "Delete"); }
 * @endcode
 * @see nkx::style_override, nkx::style_scope (several fields at once)
 */
#define nkx_style_override(...) \
    NKX_SCOPE_ALWAYS(::nkx::style_override, nkx_style_override_, __VA_ARGS__)

/**
 * @brief The widgets inside are dimmed and ignore input. The body always runs.
 *
 * Forms:
 * - `nkx_disabled(ctx)`              always disabled
 * - `nkx_disabled(ctx, condition)`   disabled while `condition` (bool) is true
 * @code
 * nkx_disabled(ctx, !can_save) { if (nkx::button(ctx, "Save")) save(); }
 * @endcode
 * @see nkx::disabled
 */
#define nkx_disabled(...) \
    NKX_SCOPE_ALWAYS(::nkx::disabled, nkx_disabled_, __VA_ARGS__)
