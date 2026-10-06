#pragma once

/**
 * @file theme.hh
 * @brief What Windows 95's shell draws with: the system colors, MS Sans Serif (regular and bold), Explorer's
 * bitmaps (the Start button's flag, the Start menu's banner) and the icons, loaded once each
 *
 * These become the Windows 95 engine's resources (see docs/design/engines.md).
 */

#include "res/appearance.hh"
#include "res/installation.hh"
#include "res/shell.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/nuklearpp.hh>

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>

namespace win95::look {
    class theme {
        public:
            [[nodiscard]] static nkx::expected<std::unique_ptr<theme>, std::string> load(const res::installation& inst,
                                                                                     nkx::sdlpp::context& ui);

            [[nodiscard]] const res::appearance& appearance() const noexcept { return m_appearance; }
            [[nodiscard]] int screen_width() const noexcept { return m_appearance.screen_width; }
            [[nodiscard]] int screen_height() const noexcept { return m_appearance.screen_height; }
            [[nodiscard]] struct nk_color color(res::sys_color c) const noexcept;

            /// MS Sans Serif 8: menus, icon titles, the clock
            [[nodiscard]] const nkx::sdlpp::font& font() const noexcept { return *m_font; }
            /// Its bold (GDI's synthetic bold of the face): captions, the Start button
            [[nodiscard]] const nkx::sdlpp::font& bold_font() const noexcept { return *m_bold_font; }

            /// Marlett, the glyphs of Windows 95's frame controls (monochrome, as Windows drew it), sized as
            /// DrawFrameControl sizes it: the face's smaller side. At 10 pixels the caption buttons' ('r' close, '0'
            /// minimize, '1' maximize, '2' restore), at 12 the scroll and combo box arrows ('5', '6', '3', '4'), at 13
            /// the check box's and the radio button's parts. Other sizes get the largest of these that fits
            [[nodiscard]] const nkx::sdlpp::font& marlett(int size) const noexcept {
                return size >= 13 ? *m_marlett_13 : size >= 12 ? *m_marlett_12 : *m_marlett_10;
            }
            /// The size marlett(size) has
            [[nodiscard]] static int marlett_size(int size) noexcept { return size >= 13 ? 13 : size >= 12 ? 12 : 10; }

            /// EXPLORER.EXE's bitmaps: the Windows flag of the Start button (16x16), the Start menu's banner
            [[nodiscard]] const nkx::sdlpp::texture& start_flag() const noexcept { return m_flag; }
            [[nodiscard]] const nkx::sdlpp::texture& banner() const noexcept { return m_banner; }
            /// The banner's color above the picture (its top-left pixel)
            [[nodiscard]] struct nk_color banner_fill() const noexcept { return m_banner_fill; }

            /// Icon `ref` at `size` (32 or 16), loaded on first use; an icon that can't be read is the application's
            [[nodiscard]] const nkx::sdlpp::texture& icon(const res::icon_ref& ref, int size) const;
            /// The same, as Windows draws a selected icon: every other pixel in the highlight color
            [[nodiscard]] const nkx::sdlpp::texture& selected_icon(const res::icon_ref& ref, int size) const;
            /// The shortcut arrow drawn over a shortcut's icon
            [[nodiscard]] const nkx::sdlpp::texture& shortcut_arrow(int size) const;

            /// A screen-size halftone: every other pixel opaque white (to tint), the rest clear; Shut Down shades the
            /// screen with it in black, an active task button fills with it in the highlight color
            [[nodiscard]] const nkx::sdlpp::texture& halftone() const noexcept { return m_halftone; }

            /// The width of `text` in `font`, in pixels
            [[nodiscard]] static int text_width(const nkx::sdlpp::font& font, std::string_view text);

            /// Releases the textures and fonts (before the context goes)
            void release() noexcept;

        private:
            enum class variant : std::uint8_t { plain, selected };
            [[nodiscard]] const nkx::sdlpp::texture& cached(const res::icon_ref& ref, int size, variant v) const;

            const res::installation* m_installation{nullptr};
            ::sdlpp::renderer* m_renderer{nullptr};
            res::appearance m_appearance;
            std::unique_ptr<nkx::sdlpp::font> m_font;
            std::unique_ptr<nkx::sdlpp::font> m_bold_font;
            std::unique_ptr<nkx::sdlpp::font> m_marlett_10;
            std::unique_ptr<nkx::sdlpp::font> m_marlett_12;
            std::unique_ptr<nkx::sdlpp::font> m_marlett_13;
            nkx::sdlpp::texture m_flag;
            nkx::sdlpp::texture m_banner;
            struct nk_color m_banner_fill{128, 128, 128, 255};
            nkx::sdlpp::texture m_missing; ///< a 1x1 clear texture, for icons nothing can be read for
            nkx::sdlpp::texture m_halftone;
            using icon_key = std::tuple<std::string, int, int, variant>;
            mutable std::map<icon_key, nkx::sdlpp::texture> m_icons;
            mutable std::map<icon_key, const nkx::sdlpp::texture*> m_fallbacks; ///< icons that couldn't be read
    };

    /// An RGBA picture as a texture, scaled with nearest pixels
    [[nodiscard]] nkx::expected<nkx::sdlpp::texture, std::string> to_texture(::sdlpp::renderer& renderer,
                                                                             const res::rgba_image& image);
}
