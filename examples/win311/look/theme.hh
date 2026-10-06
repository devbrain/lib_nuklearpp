#pragma once

/**
 * @file theme.hh
 * @brief What Windows 3.1 draws with: the system colors, the display driver's bitmaps (OBM_*), the system and
 * icon-title fonts, and a screen-aligned halftone for drag outlines
 *
 * These become the Windows 3.11 engine's resources (see docs/design/engines.md).
 */

#include "res/installation.hh"
#include "res/system.hh"

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>

#include <array>
#include <memory>
#include <string>
#include <string_view>

namespace win311::look {
    /// The display driver's bitmaps Windows draws its frames and controls with
    enum class obm : std::uint8_t {
        sysmenu,   ///< OBM_CLOSE: two 18x18 system menu boxes, the window's (left) and an MDI child's (right)
        reduce, reduce_pressed,     ///< minimize button, 19x18
        zoom, zoom_pressed,         ///< maximize button
        restore, restore_pressed,   ///< restore button
        up, up_pressed, up_disabled,        ///< scroll arrows, 17x17
        down, down_pressed, down_disabled,
        left, left_pressed, left_disabled,
        right, right_pressed, right_disabled,
        menu_arrow, combo_arrow, check, checkboxes, size_grip,
        count_
    };

    /// The display's logical size: VGA
    inline constexpr int screen_width = 640;
    inline constexpr int screen_height = 480;

    class theme {
        public:
            [[nodiscard]] static nkx::expected<std::unique_ptr<theme>, std::string> load(const res::installation& inst,
                                                                                     nkx::sdlpp::context& ui);

            [[nodiscard]] const res::system_settings& settings() const noexcept { return m_settings; }
            [[nodiscard]] struct nk_color color(res::sys_color c) const noexcept;

            [[nodiscard]] const nkx::sdlpp::texture& bitmap(obm which) const noexcept {
                return m_bitmaps[static_cast<std::size_t>(which)];
            }
            /// A bitmap as Windows' InvertRect leaves it on a 16-color display (each color's palette index i becomes
            /// 15 - i: black and white swap, so do silver and gray), e.g. an open system menu box
            [[nodiscard]] const nkx::sdlpp::texture& inverted(obm which) const noexcept {
                return m_inverted[static_cast<std::size_t>(which)];
            }
            /// OBM_CHECK as a mask (white where the check is): drawn tinted with the text color, as Windows draws a
            /// monochrome bitmap
            [[nodiscard]] const nkx::sdlpp::texture& check_mask() const noexcept { return m_check_mask; }
            /// OBM_COMBO so too: monochrome, its white is the button's face (VGA: COMMDLG's combo boxes)
            [[nodiscard]] const nkx::sdlpp::texture& combo_mask() const noexcept { return m_combo_mask; }

            /// The system font (captions, menus) and the icon-title font
            [[nodiscard]] const nkx::sdlpp::font& system_font() const noexcept { return *m_system_font; }
            [[nodiscard]] const nkx::sdlpp::font& icon_font() const noexcept { return *m_icon_font; }
            /// The dialogs' font: "Helv" 8 (MS Sans Serif 8, through WIN.INI's FontSubstitutes), bold as Windows 3.x draws
            /// dialogs (GDI's synthetic bold); its base units are 7 x 13 at VGA
            [[nodiscard]] const nkx::sdlpp::font& dialog_font() const noexcept { return *m_dialog_font; }

            /// The width of `text` in `font`, in pixels
            [[nodiscard]] static float text_width(const nkx::sdlpp::font& font, std::string_view text);

            /// The halftone (a 1-pixel checkerboard of white dots, to be tinted) for the screen rectangle `r`: drawing
            /// it there lines its dots up with the screen's, as Windows' pattern brush does
            [[nodiscard]] struct nk_image halftone(struct nk_rect r) const;
            /// The screen-size halftone pattern itself (wincommon::look::halftone draws its parts)
            [[nodiscard]] const nkx::sdlpp::texture& halftone_pattern() const noexcept { return m_halftone; }

            /// Releases the textures and fonts (before the context goes)
            void release() noexcept;

        private:
            res::system_settings m_settings;
            std::array<nkx::sdlpp::texture, static_cast<std::size_t>(obm::count_)> m_bitmaps;
            std::array<nkx::sdlpp::texture, static_cast<std::size_t>(obm::count_)> m_inverted;
            nkx::sdlpp::texture m_check_mask;
            nkx::sdlpp::texture m_combo_mask;
            std::unique_ptr<nkx::sdlpp::font> m_system_font;
            std::unique_ptr<nkx::sdlpp::font> m_icon_font;
            std::unique_ptr<nkx::sdlpp::font> m_dialog_font;
            nkx::sdlpp::texture m_halftone;
    };

    /// `image` with each pixel's color inverted as on a 16-color display (see theme::inverted)
    [[nodiscard]] res::rgba_image vga_inverted(const res::rgba_image& image);

    /// An RGBA picture as a texture, scaled with nearest pixels
    [[nodiscard]] nkx::expected<nkx::sdlpp::texture, std::string> to_texture(::sdlpp::renderer& renderer,
                                                                             const res::rgba_image& image);
}
