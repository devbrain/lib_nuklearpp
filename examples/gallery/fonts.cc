/**
 * @file fonts.cc
 * @brief "Fonts": a font picker, a size, a sample drawn with the chosen font
 */

#include "fonts.hh"

#include <onyx_font/font_factory.hh>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <exception>
#include <system_error>

namespace gallery {
    void fonts_window::add_file(const std::string& prefix, const std::filesystem::path& path) {
        const std::string name = path.filename().string();
        try {
            const onyx_font::container_info info = onyx_font::font_factory::analyze(path);
            if (info.fonts.size() > 1) {
                for (std::size_t i = 0; i < info.fonts.size(); ++i) {
                    const auto& f = info.fonts[i];
                    m_entries.push_back({prefix + name + " (" + f.name + " " + std::to_string(f.pixel_height) +
                                             " px" + (f.weight >= 700 ? " bold" : "") + (f.italic ? " italic" : "") +
                                             ")",
                                         path, std::nullopt, i});
                }
                return;
            }
        } catch (const std::exception&) {
            // listed anyway: loading it will say what's wrong
        }
        m_entries.push_back({prefix + name, path, std::nullopt, 0});
    }

    void fonts_window::scan() {
        m_entries.push_back({"BIOS 8x8", {}, nkx::sdlpp::bios_font::cga_8x8});
        m_entries.push_back({"BIOS 8x14", {}, nkx::sdlpp::bios_font::ega_8x14});
        m_entries.push_back({"BIOS 8x16", {}, nkx::sdlpp::bios_font::vga_8x16});
#ifdef NUKLEARPP_ONYX_FONT_TESTDATA_DIR
        const std::filesystem::path testdata = NUKLEARPP_ONYX_FONT_TESTDATA_DIR;
        for (const char* file : {"winfonts/ARIAL.TTF", "ttf/marlett.ttf", "winfonts/HELVA.FON",
                                 "winfonts/VGAOEM.FON", "winfonts/ROMANP.FNT"}) {
            if (std::error_code ec; std::filesystem::exists(testdata / file, ec)) {
                add_file("onyx_font: ", testdata / file);
            }
        }
#endif
        // System fonts, where each platform keeps them (missing directories are skipped)
        std::vector<std::filesystem::path> found;
        std::vector<std::filesystem::path> roots{"/usr/share/fonts", "/usr/local/share/fonts",
                                                 "C:/Windows/Fonts", "/System/Library/Fonts", "/Library/Fonts"};
        if (const char* home = std::getenv("HOME")) {
            roots.emplace_back(std::filesystem::path(home) / ".fonts");
            roots.emplace_back(std::filesystem::path(home) / ".local/share/fonts");
        }
        for (const auto& root : roots) {
            std::error_code ec;
            for (std::filesystem::recursive_directory_iterator it(
                     root, std::filesystem::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end && found.size() < 60; it.increment(ec)) {
                std::string ext = it->path().extension().string();
                std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (ext == ".ttf" || ext == ".otf" || ext == ".fon" || ext == ".fnt") {
                    found.push_back(it->path());
                }
            }
        }
        std::ranges::sort(found, {}, [](const std::filesystem::path& p) { return p.filename().string(); });
        for (const auto& path : found) {
            add_file("system: ", path);
        }
        for (const auto& e : m_entries) {
            m_labels.push_back(e.label);
        }
    }

    const nkx::sdlpp::font* fonts_window::selected_font(nkx::sdlpp::context& ui, std::string& error) {
        if (m_entries.empty()) {
            error = "no fonts";
            return nullptr;
        }
        const entry& chosen = m_entries[m_selected];
        const auto key = std::pair{m_selected, chosen.bios ? 0 : m_size};
        if (auto it = m_loaded.find(key); it != m_loaded.end()) {
            return it->second.get();
        }
        if (auto it = m_failed.find(key); it != m_failed.end()) {
            error = it->second;
            return nullptr;
        }
        auto made = chosen.bios ? nkx::sdlpp::font::load(ui, *chosen.bios)
                                : nkx::sdlpp::font::load(ui, chosen.path, static_cast<float>(m_size),
                                                         {.index = chosen.index});
        if (!made) {
            m_failed[key] = made.error();
            error = made.error();
            return nullptr;
        }
        return m_loaded.emplace(key, std::move(*made)).first->second.get();
    }

    const nkx::sdlpp::font* fonts_window::whole_ui_font(nkx::sdlpp::context& ui) {
        std::string unused;
        return m_whole_ui ? selected_font(ui, unused) : nullptr;
    }

    void fonts_window::draw(nkx::context_ref ctx, bool& open, nkx::sdlpp::context& ui) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::closable | nkx::window_flags::title;
        nkx_window(ctx, open, "Fonts", nkx::rect(440, 100, 600, 460), flags) {
            nkx_row(ctx, 25, nkx::px(60), nkx::fill) {
                nkx::label(ctx, "Font:");
                nkx::combo(ctx, {.size = {0, 320}}, m_selected, m_labels);
            }
            const bool scalable = !m_entries.empty() && !m_entries[m_selected].bios &&
                                  m_entries[m_selected].path.extension() != ".FON" &&
                                  m_entries[m_selected].path.extension() != ".fon";
            nkx_row(ctx, 25, nkx::px(60), nkx::fill) {
                nkx::label(ctx, "Size:");
                nkx_disabled(ctx, !scalable) { nkx::property(ctx, "#pixels", m_size, 6, 72, 1); }
            }
            nkx_row(ctx, 25, 1) { nkx::checkbox(ctx, m_whole_ui, "Use it for the whole UI"); }
            nkx_row(ctx, 25, 1) { nkx::edit(ctx, m_sample); }

            std::string error;
            const nkx::sdlpp::font* font = selected_font(ui, error);
            if (font == nullptr) {
                nkx_row(ctx, 60, 1) { nkx::label_wrap(ctx, nkx::color(255, 120, 120), "Can't load it: ", error); }
                return;
            }
            nkx_row(ctx, 20, 1) {
                nkx::label(ctx, nkx::color(160, 200, 255), font->is_bitmap() ? "bitmap" : "scalable", " font, ",
                           nkx::fixed(font->height(), 0), " px tall");
            }
            nkx_row(ctx, 6, 1) { nkx::rule(ctx); }
            nkx_font_scope(ctx, *font) {
                nkx_row(ctx, 1) { nkx::label(ctx, m_sample); }
                nkx_row(ctx, 1) { nkx::label(ctx, "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz"); }
                nkx_row(ctx, 1) { nkx::label(ctx, "0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"); }
                // Accented Latin, German sharp s, Cyrillic, as UTF-8
                nkx_row(ctx, 1) { nkx::label(ctx, "\xc3\xa0\xc3\xa9\xc3\xae\xc3\xb6\xc3\xbc \xc3\x9f \xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82"); }
                nkx_row(ctx, 2) {
                    (void)nkx::button(ctx, "A button");
                    nkx::checkbox(ctx, m_whole_ui, "A checkbox");
                }
            }
        }
    }
}
