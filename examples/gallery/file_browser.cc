/**
 * @file file_browser.cc
 * @brief "File Browser": a path toolbar, special places, the directory's contents, a status bar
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
        [[nodiscard]] std::string lower(std::string s) {
            std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        /// file_browser.c's file groups: the icon for a file name, by its extension
        [[nodiscard]] const nkx::sdlpp::texture& file_icon(const media& m, const std::string& name) {
            const std::string ext = lower(std::filesystem::path(name).extension().string());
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

        [[nodiscard]] std::string human_size(std::uintmax_t bytes) {
            if (bytes < 1024) return std::to_string(bytes) + " B";
            if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
            return std::to_string(bytes / (1024 * 1024)) + " MB";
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
        m_entries.clear();
        m_selected.clear();
        std::error_code error;
        std::filesystem::directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, error);
        for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
            std::error_code e;
            entry en;
            en.name = it->path().filename().string();
            en.directory = it->is_directory(e);
            en.size = en.directory ? 0 : it->file_size(e);
            if (e) {
                en.size = 0;
            }
            const std::string ext = it->path().extension().string();
            en.type = en.directory ? "Folder" : ext.empty() ? "File" : lower(ext.substr(1));
            m_entries.push_back(std::move(en));
        }
        m_status = error ? "Can't read " + path.string() + ": " + error.message() : std::string{};
        sort(m_sorted_by, m_sorted_ascending);
    }

    void file_browser_window::sort(int column, bool ascending) {
        m_sorted_by = column;
        m_sorted_ascending = ascending;
        std::ranges::stable_sort(m_entries, [&](const entry& a, const entry& b) {
            if (a.directory != b.directory) {
                return a.directory; // folders first, whichever way
            }
            int order = 0;
            if (column == 1) {
                order = a.size < b.size ? -1 : b.size < a.size ? 1 : 0;
            } else if (column == 2) {
                order = lower(a.type).compare(lower(b.type));
            }
            if (order == 0) {
                order = lower(a.name).compare(lower(b.name));
            }
            return ascending ? order < 0 : order > 0;
        });
    }

    void file_browser_window::draw(nkx::ui::context& ui, bool& open, const media& m) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::no_scrollbar | nkx::window_flags::closable |
                               nkx::window_flags::minimizable | nkx::window_flags::title;
        auto win = nkx::window(ui, open, "File Browser", nkx::rect(640, 100, 600, 400), flags);
        if (!win || media_missing(ui, m)) {
            return;
        }
        std::optional<std::filesystem::path> go; // a directory to open, after this frame's drawing

        // The path as a toolbar: one button per directory, Up first
        nkx_ui_toolbar(ui, {.height = 26}) {
            if (nkx::ui::tool_button(ui, "Up", {.disabled = !m_directory.has_relative_path(), .tooltip = "The parent folder"})) {
                go = m_directory.parent_path();
            }
            nkx::ui::tool_separator(ui);
            std::filesystem::path prefix;
            for (const std::filesystem::path& part : m_directory) {
                prefix /= part;
                if (nkx::ui::tool_button(ui, part.string())) {
                    go = prefix;
                }
            }
        }

        const float body = nkx::remaining_height(ui) - 36 - nkx::ui::status_bar_height(ui); // the buttons' row, the bar
        nkx_ui_splitter(ui, "files.split", {.direction = nkx::ui::split::horizontal, .height = body, .initial = 0.3f,
                                            .min_pane = 80}) {
            nkx_ui_pane(ui) {
                nkx_grid(ui, 40, 1) {
                    if (nkx::button(ui, m.home.image(), "home")) go = m_home;
                    if (nkx::button(ui, m.desktop.image(), "desktop")) go = m_desktop;
                    if (nkx::button(ui, m.computer.image(), "computer")) go = m_directory.root_path();
                }
            }
            nkx_ui_pane(ui) {
                auto& list = nkx::ui::list_state_of(ui, "files.list");
                if (list.sort_changed) { // (a header click, last frame: a new directory is sorted as last asked)
                    sort(list.sort_column, list.sort_ascending);
                    list.selection.clear();
                }
                nkx_ui_list(ui, "files.list", static_cast<int>(m_entries.size()),
                            {.row_height = 22, .columns = {{"Name", 0}, {"Size", 80}, {"Type", 70}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        const entry& e = m_entries[static_cast<std::size_t>(i)];
                        const struct nk_image icon = e.directory ? m.dir.image() : file_icon(m, e.name).image();
                        const std::string size = e.directory ? std::string{} : human_size(e.size);
                        const auto row = nkx::ui::list_row(ui, i, {e.name, size, e.type}, {.icon = icon});
                        if (row.clicked && !e.directory) {
                            m_selected = m_directory / e.name;
                        }
                        if (row.activated) {
                            if (e.directory) {
                                go = m_directory / e.name;
                            } else {
                                m_status = "Open: " + (m_directory / e.name).string(); // file_browser.c leaves this to you
                            }
                        }
                    }
                }
            }
        }

        nkx_row(ui, 28, nkx::fill, nkx::px(90), nkx::px(90)) {
            nkx::label(ui, m_selected.filename().string());
            if (nkx::button(ui, "Cancel")) {
                open = false;
            }
            if (nkx::button(ui, "Open") && !m_selected.empty()) {
                m_status = "Open: " + m_selected.string();
            }
        }
        nkx_ui_status_bar(ui) {
            nkx::ui::status_section(ui, m_status.empty() ? m_directory.string() : m_status);
            nkx::ui::status_section(ui, std::to_string(m_entries.size()) + " items", 90);
        }
        if (go) {
            open_directory(*go);
        }
    }
}
