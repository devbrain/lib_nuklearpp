//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file font.hh
 * @brief Fonts: a reference type for them, setting the context's font, temporary font scopes, and text measuring.
 *
 * Nuklear draws text with an `nk_user_font`: a height, a width callback and user data, provided by a backend (the
 * sdlpp backend's nkx::sdlpp::font, Nuklear's font baker, or your own). Nuklear keeps only a pointer, so a font
 * must stay alive, and in place, while the context uses it. nkx::font_ref is how the library takes a font: it
 * accepts lvalues only, so a temporary font doesn't compile. A renderer whose fonts are handles of its own (kept
 * alive by the renderer) makes them fonts of the library with a `nkx::font_ref to_nk_font(const T&)` found by
 * argument-dependent lookup, that is, declared in the handle's namespace; such a handle is passed wherever a font
 * is taken, temporaries included. A handle that owns its font, which goes with it, refuses temporaries: its
 * library also declares `nkx::font_ref to_nk_font(const T&&) = delete;`.
 *
 * nkx::set_font() sets the context's font for good; nkx::font_scope (and the nkx_font_scope macro) switches it for
 * a block. nkx::text_width(), nkx::font_height(), nkx::ellipsize() and nkx::wrap_text() measure and fit text.
 *
 * @code
 * nkx::set_font(ctx, body_font);
 * nkx_font_scope(ctx, heading_font) {
 *     nkx_row(ctx, 1) { nkx::label(ctx, "Settings"); }
 * }
 * const std::string shown = nkx::ellipsize(nkx::style(ctx).font, path, 200.0f);
 * @endcode
 */

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/export.hh>
#include <nuklearpp/detail/macros.hh>

#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace nkx {
    class font_ref;

    namespace detail::font_hook {
        // Only argument-dependent lookup may find a type's conversion: this declaration hides every to_nk_font of
        // the enclosing namespaces from the unqualified call below.
        void to_nk_font() = delete;

        /// T's library converts it to a font with a to_nk_font(const T&) found by argument-dependent lookup, returning
        /// an nkx::font_ref by value or by reference.
        template<typename T>
        concept convertible = requires(const T& t) { to_nk_font(t); } &&
                              std::same_as<std::remove_cvref_t<decltype(to_nk_font(std::declval<const T&>()))>,
                                           font_ref>;

        /// T is convertible, but its library deletes to_nk_font for a temporary: a T owns its font, and a temporary
        /// one would take it away before it is used.
        template<typename T>
        concept refuses_temporaries = convertible<T> && !requires(const T&& t) { to_nk_font(std::move(t)); };

        /// Converts `font` with its library's to_nk_font.
        template<convertible T>
        [[nodiscard]] font_ref convert(const T& font);
    }

    /**
     * @brief A font as the library takes one: Nuklear's font by reference, a pointer that may be null (such as the
     * style's), or anything that converts to Nuklear's font (the SDL backend's font).
     *
     * It converts to Nuklear's pointer, so code reading it reads a `const nk_user_font*`. It must refer to a font
     * that lives on: a temporary font of Nuklear's (or of a backend) doesn't compile; a renderer's handle with a
     * to_nk_font, whose font its renderer keeps alive, may be a temporary, unless the handle owns its font (its
     * library deletes to_nk_font for a temporary). In a conditional expression, write both sides as font_ref, since
     * each side would otherwise convert to the other's type. It is a non-owning, trivially copyable handle.
     */
    class font_ref {
        public:
            /// No font (null).
            constexpr font_ref() noexcept = default;
            /// No font (null).
            constexpr font_ref(std::nullptr_t) noexcept {} // NOLINT(google-explicit-constructor)
            /// Refers to the font `font` points to; null means no font.
            constexpr font_ref(const struct nk_user_font* font) noexcept : m_font(font) {} // NOLINT
            /// Refers to `font`, which must outlive every use of the reference.
            constexpr font_ref(const struct nk_user_font& font) noexcept : m_font(&font) {} // NOLINT
            /// Deleted: a temporary font would be gone before it is used; pass an lvalue.
            font_ref(const struct nk_user_font&&) = delete;

            /**
             * @brief Refers to a backend's font (one that converts to `const nk_user_font&`).
             * @param font The font; it must outlive every use of the reference.
             */
            template<typename F>
                requires std::convertible_to<const F&, const struct nk_user_font&> &&
                         (!std::same_as<std::remove_cvref_t<F>, struct nk_user_font>) &&
                         (!std::same_as<std::remove_cvref_t<F>, font_ref>)
            font_ref(const F& font) noexcept // NOLINT(google-explicit-constructor)
                : m_font(&static_cast<const struct nk_user_font&>(font)) {
            }
            template<typename F>
                requires std::convertible_to<const F&, const struct nk_user_font&> &&
                         (!std::same_as<std::remove_cvref_t<F>, font_ref>) && (!std::is_lvalue_reference_v<F>)
            /// Deleted: a temporary backend font would be gone before it is used; pass an lvalue.
            font_ref(F&& font) = delete;

            /**
             * @brief Refers to the font of `font`, a handle whose library converts it with a to_nk_font() found by
             * argument-dependent lookup; that library keeps the Nuklear font alive, so a temporary handle is fine,
             * unless the handle owns its font (below).
             */
            template<typename F>
                requires (!std::same_as<std::remove_cvref_t<F>, font_ref>) &&
                         (!std::convertible_to<const F&, const struct nk_user_font&>) &&
                         detail::font_hook::convertible<F>
            font_ref(const F& font) // NOLINT(google-explicit-constructor)
                : font_ref(detail::font_hook::convert(font)) {
            }
            /// Deleted: a temporary handle that owns its font (its library deletes to_nk_font for a temporary) takes
            /// the font away before it is used; pass an lvalue.
            // (An rvalue makes F the type itself, maybe const. GCC 13 rejects std::remove_cvref_t<F> in this
            // constraint: it reports the deleted to_nk_font() above when it reads the declaration.)
            template<typename F>
                requires (!std::is_lvalue_reference_v<F>) && detail::font_hook::refuses_temporaries<F>
            font_ref(F&& font) = delete;

            /// Returns Nuklear's font pointer (null for no font).
            constexpr operator const struct nk_user_font*() const noexcept { return m_font; } // NOLINT
            /// Accesses the font's fields (`height`, `width`, `userdata`). @pre The reference is not null.
            constexpr const struct nk_user_font* operator->() const noexcept { return m_font; }
            /// Returns Nuklear's font pointer (null for no font).
            [[nodiscard]] constexpr const struct nk_user_font* native() const noexcept { return m_font; }

            /// True if both refer to the same Nuklear font object (or both are null).
            friend constexpr bool operator==(font_ref, font_ref) noexcept = default;
            /// True if `f` refers to no font.
            friend constexpr bool operator==(font_ref f, std::nullptr_t) noexcept { return f.m_font == nullptr; }
            /// True if `f` refers to the font `p` points to.
            friend constexpr bool operator==(font_ref f, const struct nk_user_font* p) noexcept { return f.m_font == p; }

        private:
            const struct nk_user_font* m_font{nullptr};
    };

    template<detail::font_hook::convertible T>
    font_ref detail::font_hook::convert(const T& font) {
        return to_nk_font(font);
    }

    /// Any type the library takes as a font: an nk_user_font (or a backend font converting to one), a pointer to one,
    /// an nkx::font_ref, or a handle with a to_nk_font().
    template<typename T>
    concept font_like = std::convertible_to<const T&, font_ref>;

    /**
     * @brief Makes `font` the context's font for everything that follows (Nuklear's nk_style_set_font).
     *
     * Fonts are plain nk_user_font, from any backend (the sdlpp backend's nkx::sdlpp::font, Nuklear's font baker,
     * or your own). Nuklear keeps a pointer: the font must stay alive, and in place, while the context uses it (a
     * temporary font doesn't compile, a renderer's handle may be one unless it owns its font: font_ref). Inside an nkx::font_scope, the scope's end restores the font it
     * replaced, so set the default font outside scopes.
     *
     * @param ctx The context.
     * @param font The new font; kept by pointer.
     * @pre `font` is not null and has a width callback. Checked by DEBUG_ENFORCE; in release builds such a font is
     *      ignored (the context keeps its font).
     */
    inline void set_font(context_ref ctx, font_ref font) {
        DEBUG_ENFORCE(font != nullptr && font->width != nullptr && "nkx::set_font: no font, or one without a width callback");
        if (font != nullptr && font->width != nullptr) {
            nk_style_set_font(ctx.native(), font);
        }
    }

    /**
     * @brief Returns `text`'s width in pixels in `font`, as Nuklear measures it.
     * @param font The font; may be null (the style may hold none), or lack a width callback.
     * @param text The text, UTF-8.
     * @return The width, or 0 for an empty text, a null font or a font without a width callback.
     */
    [[nodiscard]] inline float text_width(font_ref font, std::string_view text) {
        if (text.empty() || font == nullptr || font->width == nullptr) {
            return 0;
        }
        return font->width(font->userdata, font->height, text.data(), static_cast<int>(text.size()));
    }

    /**
     * @brief Returns `text` cut to fit `max_width` with "..." after it, or `text` unchanged when it already fits.
     *
     * The cut falls between whole UTF-8 characters. When even "..." doesn't fit, the result is as many dots as fit,
     * possibly none.
     *
     * @param font The font that measures the text (a null font measures everything as 0 wide).
     * @param text The text, UTF-8.
     * @param max_width The available width, in pixels.
     * @return A new string that is at most `max_width` wide.
     */
    [[nodiscard]] NUKLEARPP_EXPORT std::string ellipsize(font_ref font, std::string_view text, float max_width);

    /**
     * @brief Splits `text` into the lines it wraps to at `max_width`.
     *
     * Lines break greedily at spaces (the spaces at a break are dropped), and every '\n' starts a new line (an
     * empty line between two '\n'). A word wider than `max_width` takes a line of its own and is not cut. An empty
     * text gives one empty line.
     *
     * @param font The font that measures the text.
     * @param text The text, UTF-8.
     * @param max_width The available width, in pixels.
     * @return The lines, as views into `text`.
     * @warning The views point into `text`: keep the text alive (and unchanged) while the lines are used.
     */
    [[nodiscard]] NUKLEARPP_EXPORT std::vector<std::string_view> wrap_text(font_ref font, std::string_view text,
                                                                          float max_width);

    /**
     * @brief Returns `text`'s width in pixels in the context's current font (the style's), the counterpart of
     * nkx::font_height().
     * @param ctx The context.
     * @param text The text, UTF-8.
     * @return The width, or 0 for an empty text or when no font is set.
     */
    [[nodiscard]] inline float text_width(context_ref ctx, std::string_view text) {
        return text_width(ctx.native()->style.font, text);
    }

    /**
     * @brief Returns the current font's height in pixels: what automatic row heights are based on.
     * @param ctx The context.
     * @pre A font is set. A debug build traps otherwise; a release build returns 0.
     */
    [[nodiscard]] inline float font_height(context_ref ctx) {
        DEBUG_ENFORCE(ctx->style.font != nullptr && "nkx::font_height: no font is set");
        return ctx->style.font != nullptr ? ctx->style.font->height : 0.0f;
    }

    /**
     * @brief Draws with `font` until the scope ends:
     * `nkx_font_scope(ctx, heading_font) { nkx::label(ctx, "Title"); }`.
     *
     * - Every widget inside uses the font. Rows with an automatic height size themselves to it: Nuklear computes a
     *   panel's minimum row height once, from the font of the moment the window or group begins, so the scope
     *   recomputes it for its font (Nuklear's nk_layout_reset_min_row_height) and restores it at the end. An
     *   nkx_min_row_height inside the scope still applies on top.
     * - The previous font (and minimum row height) come back when the scope ends, on every path.
     * - Scopes nest up to Nuklear's NK_FONT_STACK_SIZE (8); past that the font isn't changed (a debug check
     *   reports it).
     * - As for nkx::set_font, the font must outlive its use (a temporary font doesn't compile, a renderer's handle
     *   may be one unless it owns its font: font_ref).
     * - It also works outside a window (it then only changes the font); the minimum row height is handled only for
     *   the window or group being built when the scope begins.
     *
     * @see nkx_font_scope, nkx::set_font
     */
    class [[nodiscard]] font_scope {
        public:
            /**
             * @brief Pushes `font` on Nuklear's font stack and recomputes the current panel's minimum row height.
             * @param ctx The context.
             * @param font The font; kept by pointer until the scope ends.
             * @pre `font` is not null and has a width callback, and fewer than NK_FONT_STACK_SIZE font scopes are
             *      open. Checked by DEBUG_ENFORCE; in release builds a null font, one without a width callback or a
             *      full stack leaves the font unchanged and the scope does nothing.
             */
            font_scope(context_ref ctx, font_ref font)
                : m_ctx(ctx) {
                DEBUG_ENFORCE(font != nullptr && font->width != nullptr &&
                              "nkx::font_scope: no font, or one without a width callback");
                m_pushed = font != nullptr && font->width != nullptr && nk_style_push_font(ctx.native(), font) != 0;
                DEBUG_ENFORCE(m_pushed && "nkx::font_scope: too many nested font scopes (Nuklear's NK_FONT_STACK_SIZE)");
                nk_context* native = ctx.native();
                if (m_pushed && native->current != nullptr && native->current->layout != nullptr) {
                    m_panel = native->current->layout;
                    m_saved_min_height = m_panel->row.min_height;
                    nk_layout_reset_min_row_height(native);
                }
            }

            /// Restores the minimum row height and pops the font, if the constructor pushed it.
            ~font_scope() {
                if (!m_pushed) {
                    return;
                }
                if (m_panel != nullptr) {
                    m_panel->row.min_height = m_saved_min_height;
                }
                nk_style_pop_font(m_ctx.native());
            }

            font_scope(const font_scope&) = delete;            ///< Not copyable.
            font_scope& operator=(const font_scope&) = delete; ///< Not copyable.

        private:
            context_ref m_ctx;
            bool m_pushed = false;
            struct nk_panel* m_panel = nullptr; ///< The window or group the scope began in, if any.
            float m_saved_min_height = 0.0f;
    };
}

/**
 * @brief The widgets inside draw with `font`; the previous font comes back at the closing brace. The body always
 * runs.
 *
 * Form: `nkx_font_scope(ctx, font)`, where `font` is anything nkx::font_ref accepts: an nk_user_font lvalue or
 * pointer, a backend font that converts to one (such as nkx::sdlpp::font), or a renderer's handle with a
 * to_nk_font. Rows with automatic height inside
 * follow the font's height.
 * @code
 * nkx_font_scope(ctx, *title_font) { nkx_row(ctx, 1) { nkx::label(ctx, "Big title"); } }
 * @endcode
 * @see nkx::font_scope, nkx::set_font
 */
#define nkx_font_scope(...) \
    NKX_SCOPE_ALWAYS(::nkx::font_scope, nkx_font_scope_, __VA_ARGS__)
