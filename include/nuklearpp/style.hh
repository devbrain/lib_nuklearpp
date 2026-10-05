//
// Created by igor on 04/10/2026.
//

#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/color.hh>

namespace nkx {
    /**
     * @brief The context's style: Nuklear's `nk_style`, read and written directly.
     *
     * A skin is a function that writes fields once (`nkx::style(ctx).button.rounding = 0.0f;`); the changes last
     * until changed again. For temporary changes use nkx::style_override or nkx::style_scope.
     */
    [[nodiscard]] inline struct nk_style& style(context_ref ctx) noexcept {
        return ctx.native()->style;
    }

    // =========================================================================
    // Style items: the background of a widget state (a color, an image, a nine-slice, or nothing)
    // =========================================================================

    /// A solid-color background, from any color type
    template<detail::color_like Color>
    [[nodiscard]] constexpr struct nk_style_item item(const Color& color) noexcept {
        struct nk_style_item color_item{};
        color_item.type = NK_STYLE_ITEM_COLOR;
        color_item.data.color = detail::to_nk_color(color);
        return color_item;
    }

    /// An image background, stretched to the widget
    [[nodiscard]] inline struct nk_style_item item(const struct nk_image& image) noexcept {
        return nk_style_item_image(image);
    }

    /// A nine-slice background: fixed borders, stretched middle
    [[nodiscard]] inline struct nk_style_item item(const struct nk_nine_slice& slice) noexcept {
        return nk_style_item_nine_slice(slice);
    }

    /// No background (a fully transparent color, as Nuklear's nk_style_item_hide)
    inline constexpr struct nk_style_item item_hide = item(nk_color{0, 0, 0, 0});

    // =========================================================================
    // Temporary overrides
    // =========================================================================

    namespace detail {
        /**
         * @brief Values accepted for a style field of type Slot: the field's own type, plus two conversions:
         * any color type for an nk_style_item (a color background) or an nk_color field, and bool for an
         * nk_bool field. Anything else must match exactly, so e.g. a float can't land in a color.
         */
        template<typename Slot, typename Value>
        concept style_value_for =
            std::same_as <std::remove_cvref_t <Value>, Slot> ||
            ((std::same_as <Slot, struct nk_style_item> || std::same_as <Slot, struct nk_color>) &&
             color_like <std::remove_cvref_t <Value>>) ||
            (std::same_as <Slot, nk_bool> && std::same_as <std::remove_cvref_t <Value>, bool>);

        template<typename Slot, typename Value>
            requires style_value_for <Slot, Value>
        [[nodiscard]] constexpr Slot to_style_value(const Value& value) noexcept {
            if constexpr (std::same_as <std::remove_cvref_t <Value>, Slot>) {
                return value;
            } else if constexpr (std::same_as <Slot, struct nk_style_item>) {
                return item(value);
            } else if constexpr (std::same_as <Slot, struct nk_color>) {
                return to_nk_color(value);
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
     * Values must match the field's type, except a color for a background (nk_style_item) or nk_color field
     * and bool for an nk_bool field. Restoring doesn't use Nuklear's style stacks, so there is no depth limit.
     *
     * Window and group style is read when the panel begins or ends (its background at begin, its scrollbar at
     * end): to change it, declare the override before the window or group scope, not inside it.
     */
    template<typename T>
    class [[nodiscard]] style_override {
        public:
            template<typename V>
                requires detail::style_value_for <T, V>
            style_override(T& slot, const V& value)
                : m_slot(slot),
                  m_saved(slot) {
                m_slot = detail::to_style_value <T>(value);
            }

            ~style_override() {
                m_slot = m_saved;
            }

            style_override(const style_override&) = delete;
            style_override& operator =(const style_override&) = delete;

        private:
            T& m_slot;
            T m_saved;
    };

    template<typename T, typename V>
    style_override(T&, const V&) -> style_override <T>;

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
     * nk_style_button are larger: use nkx::style_override for those).
     */
    class [[nodiscard]] style_scope {
        public:
            static constexpr std::size_t capacity = 16;
            static constexpr std::size_t max_field_size = 64;

            style_scope() = default;

            ~style_scope() {
                while (m_count > 0) {
                    const entry& e = m_entries[--m_count];
                    std::memcpy(e.slot, e.saved, e.size);
                }
            }

            style_scope(const style_scope&) = delete;
            style_scope& operator =(const style_scope&) = delete;

            template<typename T, typename V>
                requires detail::style_value_for <T, V>
            style_scope& set(T& slot, const V& value) {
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

            /// set(slot, value), only when `condition` is true
            template<typename T, typename V>
                requires detail::style_value_for <T, V>
            style_scope& set_if(bool condition, T& slot, const V& value) {
                if (condition) {
                    set(slot, value);
                }
                return *this;
            }

        private:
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
     * Nested blocks are fine: only the outermost one ends the disabled state (Nuklear's end call would
     * re-enable everything). It applies to the enclosing window, including groups inside it.
     * At the end Nuklear resets the widgets' color factors to 1.0, so custom `color_factor` style values
     * don't survive a disabled block.
     */
    class [[nodiscard]] disabled {
        public:
            explicit disabled(context_ref ctx, bool when = true)
                : m_ctx(ctx),
                  m_active(begin_disabled(ctx, when)) {
            }

            ~disabled() {
                if (m_active) {
                    nk_widget_disable_end(m_ctx.native());
                }
            }

            disabled(const disabled&) = delete;
            disabled& operator =(const disabled&) = delete;

        private:
            /// True if this scope disabled the widgets and must end it
            static bool begin_disabled(context_ref ctx, bool when) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::disabled must be used inside a window");
                if (!when || ctx.native()->current->widgets_disabled) {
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
 * Form: `nkx_style_override(field, value)`, `field` = a field of nkx::style(ctx) (note: no ctx argument),
 * `value` = anything assignable to it (a color also works for an nk_style_item field).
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
