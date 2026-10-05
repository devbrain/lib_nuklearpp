/**
 * @file theme.cc
 * @brief Loading the theme from the installation
 */

#include "look/theme.hh"

#include <cstdint>
#include <vector>

namespace win311::look {
    namespace {
        // The OBM_* IDs, in the order of look::obm
        constexpr std::array<std::uint16_t, static_cast<std::size_t>(obm::count_)> obm_ids{
            32754,               // OBM_CLOSE
            32749, 32746,        // OBM_REDUCE, OBM_REDUCED
            32748, 32745,        // OBM_ZOOM, OBM_ZOOMD
            32747, 32744,        // OBM_RESTORE, OBM_RESTORED
            32753, 32743, 32737, // OBM_UPARROW, D, I
            32752, 32742, 32736, // OBM_DNARROW, D, I
            32750, 32740, 32734, // OBM_LFARROW, D, I
            32751, 32741, 32735, // OBM_RGARROW, D, I
            32739, 32738, 32760, 32759, 32766, // OBM_MNARROW, OBM_COMBO, OBM_CHECK, OBM_CHECKBOXES, OBM_SIZE
        };

        /// The 16 colors of Windows' VGA palette, in palette order
        constexpr std::array<std::array<std::uint8_t, 3>, 16> vga_palette{{
            {0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128}, {0, 128, 128},
            {192, 192, 192}, {128, 128, 128}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {255, 0, 255},
            {0, 255, 255}, {255, 255, 255},
        }};

        [[nodiscard]] std::size_t nearest_vga(const std::uint8_t* p) {
            std::size_t best = 0;
            int best_d = 1 << 30;
            for (std::size_t i = 0; i < vga_palette.size(); ++i) {
                int d = 0;
                for (std::size_t k = 0; k < 3; ++k) {
                    const int e = static_cast<int>(p[k]) - static_cast<int>(vga_palette[i][k]);
                    d += e * e;
                }
                if (d < best_d) {
                    best_d = d;
                    best = i;
                }
            }
            return best;
        }

        nkx::expected<std::unique_ptr<nkx::sdlpp::font>, std::string> load_font(const res::installation& inst,
                                                                               nkx::sdlpp::context& ui,
                                                                               std::string_view face, int points,
                                                                               bool bold = false) {
            const auto where = inst.font(face, points);
            if (!where) {
                return nkx::make_unexpected(where.error());
            }
            auto font = nkx::sdlpp::font::load(ui, where->path, 0.0f, {.index = where->index, .synthetic_bold = bold});
            if (!font) {
                return nkx::make_unexpected(where->path.filename().string() + ": " + font.error());
            }
            return std::move(*font);
        }
    }

    nkx::expected<nkx::sdlpp::texture, std::string> to_texture(::sdlpp::renderer& renderer,
                                                               const res::rgba_image& image) {
        return nkx::sdlpp::texture::from_pixels(renderer, image.width, image.height, image.pixels,
                                                {.scaling = nkx::sdlpp::scale_mode::nearest});
    }

    res::rgba_image vga_inverted(const res::rgba_image& image) {
        res::rgba_image out = image;
        for (std::size_t i = 0; i + 3 < out.pixels.size(); i += 4) {
            const auto& c = vga_palette[15 - nearest_vga(&out.pixels[i])];
            out.pixels[i] = c[0];
            out.pixels[i + 1] = c[1];
            out.pixels[i + 2] = c[2];
        }
        return out;
    }

    nkx::expected<std::unique_ptr<theme>, std::string> theme::load(const res::installation& inst,
                                                                   nkx::sdlpp::context& ui) {
        auto t = std::make_unique<theme>();
        auto settings = res::load_system_settings(inst);
        if (!settings) {
            return nkx::make_unexpected(settings.error());
        }
        t->m_settings = std::move(*settings);

        const auto driver = inst.display_driver();
        if (!driver) {
            return nkx::make_unexpected(driver.error());
        }
        for (std::size_t i = 0; i < obm_ids.size(); ++i) {
            const auto picture = driver->bitmap(obm_ids[i]);
            if (!picture) {
                return nkx::make_unexpected("display driver bitmap " + std::to_string(obm_ids[i]) + ": " + picture.error());
            }
            auto texture = to_texture(ui.renderer(), *picture);
            if (!texture) {
                return nkx::make_unexpected(texture.error());
            }
            t->m_bitmaps[i] = std::move(*texture);
            auto inverted = to_texture(ui.renderer(), vga_inverted(*picture));
            if (!inverted) {
                return nkx::make_unexpected(inverted.error());
            }
            t->m_inverted[i] = std::move(*inverted);
            if (static_cast<obm>(i) == obm::check || static_cast<obm>(i) == obm::combo_arrow) {
                res::rgba_image mask = *picture;
                for (std::size_t p = 0; p + 3 < mask.pixels.size(); p += 4) {
                    const bool ink = mask.pixels[p] < 128;
                    mask.pixels[p] = mask.pixels[p + 1] = mask.pixels[p + 2] = 255;
                    mask.pixels[p + 3] = ink ? 255 : 0;
                }
                auto m = to_texture(ui.renderer(), mask);
                if (!m) {
                    return nkx::make_unexpected(m.error());
                }
                (static_cast<obm>(i) == obm::check ? t->m_check_mask : t->m_combo_mask) = std::move(*m);
            }
        }

        auto system = load_font(inst, ui, "System", 10);
        if (!system) {
            return nkx::make_unexpected(system.error());
        }
        t->m_system_font = std::move(*system);
        auto icon = load_font(inst, ui, t->m_settings.icon_title_face, t->m_settings.icon_title_size);
        if (!icon) {
            return nkx::make_unexpected(icon.error());
        }
        t->m_icon_font = std::move(*icon);
        // Windows 3.x draws dialogs' text bold: GDI's synthetic bold of the regular face
        auto dialog = load_font(inst, ui, "Helv", 8, true);
        if (!dialog) {
            return nkx::make_unexpected(dialog.error());
        }
        t->m_dialog_font = std::move(*dialog);

        // A 1-pixel checkerboard over the whole screen: white where (x + y) is even, clear elsewhere
        std::vector<std::uint8_t> dots(static_cast<std::size_t>(screen_width * screen_height) * 4u, 0);
        for (int y = 0; y < screen_height; ++y) {
            for (int x = (y % 2); x < screen_width; x += 2) {
                const std::size_t at = static_cast<std::size_t>(y * screen_width + x) * 4u;
                dots[at] = dots[at + 1] = dots[at + 2] = dots[at + 3] = 255;
            }
        }
        auto halftone = nkx::sdlpp::texture::from_pixels(ui.renderer(), screen_width, screen_height, dots,
                                                         {.scaling = nkx::sdlpp::scale_mode::nearest});
        if (!halftone) {
            return nkx::make_unexpected(halftone.error());
        }
        t->m_halftone = std::move(*halftone);
        return t;
    }

    struct nk_color theme::color(res::sys_color c) const noexcept {
        const res::rgb& v = m_settings.color(c);
        return nk_rgb(v.r, v.g, v.b);
    }

    float theme::text_width(const nkx::sdlpp::font& font, std::string_view text) {
        const struct nk_user_font& f = font.native();
        return f.width(f.userdata, f.height, text.data(), static_cast<int>(text.size()));
    }

    struct nk_image theme::halftone(struct nk_rect r) const {
        return m_halftone.sub_image(r);
    }

    void theme::release() noexcept {
        for (auto& b : m_bitmaps) {
            b = nkx::sdlpp::texture{};
        }
        for (auto& b : m_inverted) {
            b = nkx::sdlpp::texture{};
        }
        m_check_mask = nkx::sdlpp::texture{};
        m_halftone = nkx::sdlpp::texture{};
        m_system_font.reset();
        m_icon_font.reset();
        m_dialog_font.reset();
    }
}
