//
// Created by igor on 04/10/2026.
//

#pragma once

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>

#include <concepts>
#include <cstddef>
#include <string_view>

namespace nkx {
    /**
     * @brief Makes `font` the context's font for everything that follows (Nuklear's nk_style_set_font).
     *
     * Fonts are plain nk_user_font, from any backend (the sdlpp backend's nkx::sdlpp::font, Nuklear's font baker,
     * or your own). Nuklear keeps a pointer: the font must stay alive, and in place, while the context uses it.
     * Inside an nkx::font_scope, the scope's end restores the font it replaced, so set the default font outside
     * scopes.
     */
    inline void set_font(context_ref ctx, const struct nk_user_font& font) {
        DEBUG_ENFORCE(font.width != nullptr && "nkx::set_font: the font has no width callback");
        nk_style_set_font(ctx.native(), &font);
    }

    /**
     * @brief A font as the wrapper takes one (docs/design/toolkit.md §26.2): Nuklear's font by reference, a pointer
     * that may be null (the style's), or anything that converts to Nuklear's font (the SDL backend's font). It converts
     * to Nuklear's pointer, so code reading it reads a `const nk_user_font*`. It refers to a font that lives on (a
     * temporary doesn't compile). In a conditional, write both sides as font_ref: each converts to the other.
     */
    class font_ref {
        public:
            constexpr font_ref() noexcept = default;
            constexpr font_ref(std::nullptr_t) noexcept {} // NOLINT(google-explicit-constructor)
            constexpr font_ref(const struct nk_user_font* font) noexcept : m_font(font) {} // NOLINT
            constexpr font_ref(const struct nk_user_font& font) noexcept : m_font(&font) {} // NOLINT
            font_ref(const struct nk_user_font&&) = delete; ///< a temporary font would be gone: a lvalue only

            /// A backend's font (it converts to Nuklear's)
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
            font_ref(F&& font) = delete; ///< a temporary backend font would be gone

            constexpr operator const struct nk_user_font*() const noexcept { return m_font; } // NOLINT
            constexpr const struct nk_user_font* operator->() const noexcept { return m_font; }
            [[nodiscard]] constexpr const struct nk_user_font* native() const noexcept { return m_font; }

        private:
            const struct nk_user_font* m_font{nullptr};
    };

    /// `text`'s width in `font`, as Nuklear measures it (0 for an empty text)
    [[nodiscard]] inline float text_width(const struct nk_user_font& font, std::string_view text) {
        DEBUG_ENFORCE(font.width != nullptr && "nkx::text_width: the font has no width callback");
        if (text.empty() || font.width == nullptr) {
            return 0;
        }
        return font.width(font.userdata, font.height, text.data(), static_cast<int>(text.size()));
    }

    /// `text`'s width in a font that may be missing (null: 0), as Nuklear's style holds one
    [[nodiscard]] inline float text_width(const struct nk_user_font* font, std::string_view text) {
        return font != nullptr ? text_width(*font, text) : 0;
    }

    /// `text`'s width in the current font (the style's), as font_height gives its height (§25.10)
    [[nodiscard]] inline float text_width(context_ref ctx, std::string_view text) {
        return text_width(ctx.native()->style.font, text);
    }

    /// The current font's height: what automatic row heights are based on
    [[nodiscard]] inline float font_height(context_ref ctx) {
        DEBUG_ENFORCE(ctx->style.font != nullptr && "nkx::font_height: no font is set");
        return ctx->style.font->height;
    }

    /**
     * @brief Draws with `font` until the scope ends: `nkx_font_scope(ctx, heading_font) { nkx::label(ctx, "Title"); }`.
     *
     * - Every widget inside uses the font. Rows with an automatic height size themselves to it: Nuklear computes a
     *   panel's minimum row height once, from the font of the moment the window or group begins, so the scope
     *   recomputes it for its font (Nuklear's nk_layout_reset_min_row_height) and restores it at the end. An
     *   nkx_min_row_height inside the scope still applies on top.
     * - The previous font (and minimum row height) come back when the scope ends, on every path.
     * - Scopes nest up to Nuklear's NK_FONT_STACK_SIZE (8); past that the font isn't changed (a debug check
     *   reports it).
     * - As for nkx::set_font, the font must outlive its use.
     */
    class [[nodiscard]] font_scope {
        public:
            font_scope(context_ref ctx, const struct nk_user_font& font)
                : m_ctx(ctx) {
                DEBUG_ENFORCE(font.width != nullptr && "nkx::font_scope: the font has no width callback");
                m_pushed = nk_style_push_font(ctx.native(), &font) != 0;
                DEBUG_ENFORCE(m_pushed && "nkx::font_scope: too many nested font scopes (Nuklear's NK_FONT_STACK_SIZE)");
                nk_context* native = ctx.native();
                if (m_pushed && native->current != nullptr && native->current->layout != nullptr) {
                    m_panel = native->current->layout;
                    m_saved_min_height = m_panel->row.min_height;
                    nk_layout_reset_min_row_height(native);
                }
            }

            ~font_scope() {
                if (!m_pushed) {
                    return;
                }
                if (m_panel != nullptr) {
                    m_panel->row.min_height = m_saved_min_height;
                }
                nk_style_pop_font(m_ctx.native());
            }

            font_scope(const font_scope&) = delete;
            font_scope& operator=(const font_scope&) = delete;

        private:
            context_ref m_ctx;
            bool m_pushed = false;
            struct nk_panel* m_panel = nullptr; ///< the window or group the scope began in, if any
            float m_saved_min_height = 0.0f;
    };
}

/**
 * @brief The widgets inside draw with `font`; the previous font comes back at the closing brace. The body always
 * runs.
 *
 * Form: `nkx_font_scope(ctx, font)`, `font` = any nk_user_font (an nkx::sdlpp::font converts to one). Rows with
 * automatic height inside follow the font's height.
 * @code
 * nkx_font_scope(ctx, *title_font) { nkx_row(ctx, 1) { nkx::label(ctx, "Big title"); } }
 * @endcode
 * @see nkx::font_scope, nkx::set_font
 */
#define nkx_font_scope(...) \
    NKX_SCOPE_ALWAYS(::nkx::font_scope, nkx_font_scope_, __VA_ARGS__)
