/**
 * @file file_browser.cc
 * @brief "File Browser": a path bar, special places, the directory's contents
 */

#include "file_browser.hh"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <optional>
#include <system_error>

namespace gallery {
    namespace {
        /// file_browser.c's file groups: the icon for a file name, by its extension
        [[nodiscard]] const nkx::sdlpp::texture& file_icon(const media& m, const std::string& name) {
            std::string ext = std::filesystem::path(name).extension().string();
            std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            static constexpr std::array<const char*, 5> text{".txt", ".c", ".cpp", ".h", ".hpp"};
            static constexpr std::array<const char*, 3> music{".mp3", ".wav", ".ogg"};
            static constexpr std::array<const char*, 6> image{".bmp", ".png", ".jpg", ".pcx", ".tga", ".gif"};
            const auto in = [&ext](const auto& list) { return std::ranges::find(list, ext) != list.end(); };
            if (in(text)) return m.text_file;
            if (in(music)) return m.music_file;
            if (ext == ".ttf") return m.font_file;
            if (in(image)) return m.img_file;
            return m.default_file; // file_browser.c defines a movie group but maps no extension to it
        }
    }

    file_browser_window::file_browser_window() {
        const char* env = std::getenv("HOME");
        if (env == nullptr) {
            env = std::getenv("USERPROFILE");
        }
        m_home = env != nullptr ? std::filesystem::path(env) : std::filesystem::current_path();
        m_desktop = m_home / "Desktop";
        open_directory(m_home);
    }

    void file_browser_window::open_directory(const std::filesystem::path& path) {
        m_directory = path;
        m_directories.clear();
        m_files.clear();
        std::error_code error;
        std::filesystem::directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, error);
        for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
            std::error_code type_error;
            (it->is_directory(type_error) ? m_directories : m_files).push_back(it->path().filename().string());
        }
        m_status = error ? "Can't read " + path.string() + ": " + error.message() : std::string{};
        const auto by_name = [](const std::string& a, const std::string& b) {
            return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
                return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
            });
        };
        std::ranges::sort(m_directories, by_name);
        std::ranges::sort(m_files, by_name);
    }

    void file_browser_window::draw(nkx::context_ref ctx, bool& open, const media& m) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::no_scrollbar | nkx::window_flags::closable |
                               nkx::window_flags::minimizable | nkx::window_flags::title;
        auto win = nkx::window(ctx, open, "File Browser", nk_rect(640, 100, 600, 400), flags);
        if (!win || media_missing(ctx, m)) {
            return;
        }
        std::optional<std::filesystem::path> go; // a directory to open, after this frame's drawing

        // The path as buttons, one per directory, in the menubar
        nkx_menubar(ctx) {
            nkx_style_override(nkx::style(ctx).window.spacing.x, 0.0f) {
                nkx_grid(ctx, 25, 6) {
                    std::filesystem::path prefix;
                    for (const std::filesystem::path& part : m_directory) {
                        prefix /= part;
                        if (nkx::button(ctx, part.string())) {
                            go = prefix;
                        }
                    }
                }
            }
        }

        nkx_row(ctx, win.content_region().h - 40, nkx::ratio(0.25f), nkx::fill) {
            nkx_group(ctx, "Special", nkx::group_flags::no_scrollbar) {
                nkx_grid(ctx, 40, 1) {
                    if (nkx::button(ctx, m.home.image(), "home")) go = m_home;
                    if (nkx::button(ctx, m.desktop.image(), "desktop")) go = m_desktop;
                    if (nkx::button(ctx, m.computer.image(), "computer")) go = m_directory.root_path();
                }
            }
            nkx_group(ctx, "Content", nkx::group_flags::border) {
                nkx_grid(ctx, 30, nkx::ratio(0.08f), nkx::fill) {
                    for (const std::string& name : m_directories) {
                        if (nkx::button(ctx, m.dir.image())) {
                            go = m_directory / name;
                        }
                        nkx::label(ctx, name);
                    }
                    for (const std::string& name : m_files) {
                        if (nkx::button(ctx, file_icon(m, name).image())) {
                            m_selected = m_directory / name;
                        }
                        nkx::label(ctx, name);
                    }
                }
            }
        }

        nkx_row(ctx, 30, nkx::ratio(0.6f), nkx::ratio(0.2f), nkx::ratio(0.2f)) {
            if (!m_status.empty()) {
                nkx::label(ctx, m_status);
            } else {
                nkx::label(ctx, m_selected.filename().string());
            }
            if (nkx::button(ctx, "Cancel")) {
                open = false;
            }
            if (nkx::button(ctx, "Open") && !m_selected.empty()) {
                m_status = "Open: " + m_selected.string(); // file_browser.c leaves this to you
            }
        }
        if (go) {
            open_directory(*go);
        }
    }
}
