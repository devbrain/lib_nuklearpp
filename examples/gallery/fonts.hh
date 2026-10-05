#pragma once

/**
 * @file fonts.hh
 * @brief "Fonts": the sdlpp backend's fonts (nkx::sdlpp::font): onyx_font's BIOS fonts, its test fonts and the
 * system's fonts, for a sample or for the whole UI
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gallery {
    class fonts_window {
        public:
            /// Lists the fonts (BIOS, onyx_font's test data, system font directories)
            void scan();

            void draw(nkx::context_ref ctx, bool& open, nkx::sdlpp::context& ui);

            /// The font chosen for the whole UI, or null for the built-in one
            [[nodiscard]] const nkx::sdlpp::font* whole_ui_font(nkx::sdlpp::context& ui);

            /// Drops the loaded fonts (before the context goes)
            void release() { m_loaded.clear(); }

        private:
            struct entry {
                std::string label;
                std::filesystem::path path;                ///< empty for a BIOS font
                std::optional<nkx::sdlpp::bios_font> bios;
                std::size_t index{0};                      ///< the font within a container (.FON files hold several)
            };

            /// A font file: one entry per font it holds (a .FON file usually has several sizes)
            void add_file(const std::string& prefix, const std::filesystem::path& path);

            /// The selected font at the chosen size, loaded once (null with `error` set when it can't be)
            [[nodiscard]] const nkx::sdlpp::font* selected_font(nkx::sdlpp::context& ui, std::string& error);

            std::vector<entry> m_entries;
            std::vector<std::string> m_labels; ///< the picker's items
            std::size_t m_selected{0};
            int m_size{18};                    ///< for scalable fonts
            bool m_whole_ui{false};
            std::string m_sample{"The quick brown fox jumps over the lazy dog"};
            std::map<std::pair<std::size_t, int>, std::unique_ptr<nkx::sdlpp::font>> m_loaded;
            std::map<std::pair<std::size_t, int>, std::string> m_failed;
    };
}
