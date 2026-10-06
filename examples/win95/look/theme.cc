/**
 * @file theme.cc
 * @brief Loading the theme from the installation
 */

#include "look/theme.hh"

#include <array>
#include <cstdint>
#include <vector>

namespace win95::look {
    namespace {
        // EXPLORER.EXE's bitmaps
        constexpr std::uint16_t flag_bitmap = 143;   // the Start button's Windows flag
        constexpr std::uint16_t banner_bitmap = 161; // the Start menu's "Windows 95" banner

        nkx::expected<std::unique_ptr<nkx::sdlpp::font>, std::string> load_font(const res::installation& inst,
                                                                               nkx::sdlpp::context& ui,
                                                                               const res::logfont& lf, int dpi,
                                                                               bool bold) {
            const auto where = inst.font(lf.face, lf.height, dpi);
            if (!where) {
                return nkx::make_unexpected(where.error());
            }
            // The font's own charset is read as Latin-1: its letters are in the system's code page
            auto font = nkx::sdlpp::font::load(ui, where->path, 0.0f,
                                               {.index = where->index,
                                                .synthetic_bold = bold,
                                                .code_page = &wincommon::res::upper_half(inst.codepage())});
            if (!font) {
                return nkx::make_unexpected(where->path.filename().string() + ": " + font.error());
            }
            return std::move(*font);
        }

        /// `image` as Windows draws a selected icon: its opaque pixels where (x + y) is even in `color`
        [[nodiscard]] res::rgba_image blended(res::rgba_image image, struct nk_color color) {
            for (int y = 0; y < image.height; ++y) {
                for (int x = (y % 2); x < image.width; x += 2) {
                    std::uint8_t* p = image.pixels.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                                                             static_cast<std::size_t>(x)) * 4u;
                    if (p[3] != 0) {
                        p[0] = color.r;
                        p[1] = color.g;
                        p[2] = color.b;
                        p[3] = 255;
                    }
                }
            }
            return image;
        }
    }

    nkx::expected<nkx::sdlpp::texture, std::string> to_texture(::sdlpp::renderer& renderer,
                                                               const res::rgba_image& image) {
        return nkx::sdlpp::texture::from_pixels(renderer, image.width, image.height, image.pixels,
                                                {.scaling = nkx::sdlpp::scale_mode::nearest});
    }

    nkx::expected<std::unique_ptr<theme>, std::string> theme::load(const res::installation& inst,
                                                                   nkx::sdlpp::context& ui) {
        auto t = std::make_unique<theme>();
        t->m_installation = &inst;
        t->m_renderer = &ui.renderer();
        t->m_appearance = res::read_appearance(inst);
        const res::appearance& a = t->m_appearance;

        auto regular = load_font(inst, ui, a.menu_font, a.dpi, a.menu_font.weight >= 700);
        if (!regular) {
            return nkx::make_unexpected(regular.error());
        }
        t->m_font = std::move(*regular);
        auto bold = load_font(inst, ui, a.caption_font, a.dpi, true);
        if (!bold) {
            return nkx::make_unexpected(bold.error());
        }
        t->m_bold_font = std::move(*bold);

        // Marlett, in the Fonts folder
        const auto fonts = inst.shell_folder("Fonts").value_or(inst.windows_dir() / "FONTS");
        std::optional<std::filesystem::path> marlett;
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(fonts, ec)) {
            if (res::fold_case(e.path().filename().string()) == "marlett.ttf") {
                marlett = e.path();
            }
        }
        if (!marlett) {
            return nkx::make_unexpected("no MARLETT.TTF in " + fonts.string());
        }
        for (const auto& [size, out] : {std::pair{10, &t->m_marlett_10}, std::pair{12, &t->m_marlett_12},
                                        std::pair{13, &t->m_marlett_13}}) {
            auto glyphs = nkx::sdlpp::font::load(ui, *marlett, static_cast<float>(size),
                                                 {.atlas_size = 256, .precache = "012rabijklmn6", .monochrome = true});
            if (!glyphs) {
                return nkx::make_unexpected("MARLETT.TTF: " + glyphs.error());
            }
            *out = std::move(*glyphs);
        }

        auto explorer = inst.module("EXPLORER.EXE");
        if (!explorer) {
            return nkx::make_unexpected(explorer.error());
        }
        for (const auto& [id, out] : {std::pair{flag_bitmap, &t->m_flag}, std::pair{banner_bitmap, &t->m_banner}}) {
            const auto picture = explorer->bitmap(id);
            if (!picture) {
                return nkx::make_unexpected("EXPLORER.EXE bitmap " + std::to_string(id) + ": " + picture.error());
            }
            if (id == banner_bitmap && !picture->empty()) {
                const std::uint8_t* p = picture->pixels.data();
                t->m_banner_fill = nk_rgb(p[0], p[1], p[2]);
            }
            auto texture = to_texture(ui.renderer(), *picture);
            if (!texture) {
                return nkx::make_unexpected(texture.error());
            }
            *out = std::move(*texture);
        }
        const std::array<std::uint8_t, 4> clear{0, 0, 0, 0};
        auto missing = nkx::sdlpp::texture::from_pixels(ui.renderer(), 1, 1, clear);
        if (!missing) {
            return nkx::make_unexpected(missing.error());
        }
        t->m_missing = std::move(*missing);
        const int sw = a.screen_width, sh = a.screen_height;
        std::vector<std::uint8_t> dots(static_cast<std::size_t>(sw) * static_cast<std::size_t>(sh) * 4u, 0);
        for (int y = 0; y < sh; ++y) {
            for (int x = y % 2; x < sw; x += 2) {
                const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(sw) +
                                        static_cast<std::size_t>(x)) * 4u;
                dots[at] = dots[at + 1] = dots[at + 2] = dots[at + 3] = 255;
            }
        }
        auto halftone = nkx::sdlpp::texture::from_pixels(ui.renderer(), sw, sh, dots,
                                                         {.scaling = nkx::sdlpp::scale_mode::nearest});
        if (!halftone) {
            return nkx::make_unexpected(halftone.error());
        }
        t->m_halftone = std::move(*halftone);
        return t;
    }

    struct nk_color theme::color(res::sys_color c) const noexcept {
        const res::rgb v = m_appearance.color(c);
        return nk_rgb(v.r, v.g, v.b);
    }

    const nkx::sdlpp::texture& theme::cached(const res::icon_ref& ref, int size, variant v) const {
        const auto key = std::make_tuple(ref.file.string(), ref.index, size, v);
        if (const auto it = m_icons.find(key); it != m_icons.end()) {
            return it->second;
        }
        if (const auto it = m_fallbacks.find(key); it != m_fallbacks.end()) {
            return *it->second;
        }
        nkx::expected<res::rgba_image, std::string> picture = nkx::make_unexpected(std::string("no module"));
        if (auto module = m_installation->module_at(ref.file)) {
            picture = ref.index < 0 ? module->icon_by_id(static_cast<std::uint16_t>(-ref.index), size)
                                    : module->icon(static_cast<std::size_t>(ref.index), size);
        }
        nkx::sdlpp::texture texture;
        if (picture) {
            auto made = to_texture(*m_renderer,
                                   v == variant::selected ? blended(*picture, color(res::sys_color::highlight)) : *picture);
            if (made) {
                texture = std::move(*made);
            }
        }
        if (!texture) {
            // Unreadable (a module without icons, or not there): the application's icon, if this isn't it; remembered
            // under this icon's key, so it isn't read again every frame
            const res::icon_ref fallback = res::shell32_icon(*m_installation, res::shell_icon::application);
            const nkx::sdlpp::texture& instead = ref == fallback ? m_missing : cached(fallback, size, v);
            return *m_fallbacks.emplace(key, &instead).first->second;
        }
        return m_icons.emplace(key, std::move(texture)).first->second;
    }

    const nkx::sdlpp::texture& theme::icon(const res::icon_ref& ref, int size) const {
        return cached(ref, size, variant::plain);
    }

    const nkx::sdlpp::texture& theme::selected_icon(const res::icon_ref& ref, int size) const {
        return cached(ref, size, variant::selected);
    }

    const nkx::sdlpp::texture& theme::shortcut_arrow(int size) const {
        return cached(res::shell32_icon(*m_installation, res::shell_icon::shortcut_arrow), size, variant::plain);
    }

    int theme::text_width(const nkx::sdlpp::font& font, std::string_view text) {
        const struct nk_user_font& f = font.native();
        return static_cast<int>(f.width(f.userdata, f.height, text.data(), static_cast<int>(text.size())));
    }

    void theme::release() noexcept {
        m_fallbacks.clear();
        m_icons.clear();
        m_flag = nkx::sdlpp::texture{};
        m_banner = nkx::sdlpp::texture{};
        m_missing = nkx::sdlpp::texture{};
        m_halftone = nkx::sdlpp::texture{};
        m_font.reset();
        m_bold_font.reset();
        m_marlett_10.reset();
        m_marlett_12.reset();
        m_marlett_13.reset();
    }
}
