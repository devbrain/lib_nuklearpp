/**
 * @file file_open.cc
 * @brief COMMDLG's File Open over the installation
 */

#include "ui/file_open.hh"

#include "ui/message_box.hh"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace win311::ui {
    namespace {
        // COMMDLG's File Open controls
        constexpr std::uint16_t file_name = 1152, files = 1120, current_dir = 1088, dirs = 1121, types = 1136,
                                drives = 1137, read_only = 1040, help = 1038;
        // Its strings
        constexpr std::uint16_t cannot_find_file = 391, path_does_not_exist = 392;
        // #576's glyphs
        constexpr std::size_t open_folder = 0, current_folder = 1, closed_folder = 2;
        // A tree level's indent in the directories list (VGA, measured on COMMDLG)
        constexpr int level_indent = 4;

        [[nodiscard]] std::string lower(std::string s) {
            for (char& c : s) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return s;
        }

        [[nodiscard]] std::string upper(std::string s) {
            for (char& c : s) {
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            return s;
        }

        /// DOS wildcards: '*' any run, '?' one character
        [[nodiscard]] bool wildcard(std::string_view p, std::string_view s) {
            if (p.empty()) {
                return s.empty();
            }
            if (p[0] == '*') {
                for (std::size_t i = 0; i <= s.size(); ++i) {
                    if (wildcard(p.substr(1), s.substr(i))) {
                        return true;
                    }
                }
                return false;
            }
            return !s.empty() && (p[0] == '?' || p[0] == s[0]) && wildcard(p.substr(1), s.substr(1));
        }

        /// The sub-image (x, 0, w, h) of `img`, its pure blue transparent (COMMDLG's mask color)
        [[nodiscard]] res::rgba_image glyph(const res::rgba_image& img, int x, int w) {
            res::rgba_image out;
            out.width = w;
            out.height = img.height;
            out.pixels.resize(static_cast<std::size_t>(w * img.height) * 4u);
            for (int yy = 0; yy < img.height; ++yy) {
                for (int xx = 0; xx < w; ++xx) {
                    const std::uint8_t* from = img.pixels.data() +
                                               (static_cast<std::size_t>(yy * img.width + x + xx)) * 4u;
                    std::uint8_t* to = out.pixels.data() + (static_cast<std::size_t>(yy * w + xx)) * 4u;
                    const bool blue = from[0] == 0 && from[1] == 0 && from[2] == 255;
                    to[0] = from[0];
                    to[1] = from[1];
                    to[2] = from[2];
                    to[3] = blue ? 0 : from[3];
                }
            }
            return out;
        }
    }

    file_open::file_open(res::dialog_template tmpl, const res::installation& inst)
        : m_inst(&inst),
          m_dialog(std::move(tmpl), "commdlg.open") {
    }

    nkx::expected<std::unique_ptr<file_open>, std::string>
    file_open::create(const res::installation& inst, const look::theme&, ::sdlpp::renderer& renderer) {
        auto commdlg = inst.module("COMMDLG.DLL");
        if (!commdlg) {
            return nkx::make_unexpected(commdlg.error());
        }
        auto tmpl = commdlg->dialog(1536);
        if (!tmpl) {
            return nkx::make_unexpected(tmpl.error());
        }
        std::unique_ptr<file_open> f(new file_open(std::move(*tmpl), inst));
        if (const auto strip = commdlg->bitmap(576)) {
            for (std::size_t i = 0; i < f->m_glyphs.size(); ++i) {
                if (auto texture = look::to_texture(renderer, glyph(*strip, static_cast<int>(i) * 16, 16))) {
                    f->m_glyphs[i] = std::move(*texture);
                }
            }
        }
        if (const auto driver = inst.display_driver()) {
            if (auto icon = driver->icon_by_id(icon_exclamation)) {
                if (auto texture = look::to_texture(renderer, *icon)) {
                    f->m_exclamation = std::move(*texture);
                }
            }
        }
        f->m_commdlg = std::move(*commdlg);
        f->m_dialog.set_hidden(read_only, true); // OFN_HIDEREADONLY, as Program Manager asks
        return f;
    }

    bool file_open::matches(const std::string& patterns, const std::string& name) {
        const std::string n = lower(name);
        std::size_t from = 0;
        while (from <= patterns.size()) {
            const std::size_t semi = patterns.find(';', from);
            std::string p = lower(patterns.substr(from, semi == std::string::npos ? std::string::npos : semi - from));
            if (p == "*.*") {
                p = "*"; // DOS: *.* is every file, with an extension or not
            }
            if (!p.empty() && wildcard(p, n)) {
                return true;
            }
            if (semi == std::string::npos) {
                break;
            }
            from = semi + 1;
        }
        return false;
    }

    std::optional<std::filesystem::path> file_open::host_dir() const {
        if (m_parts.empty()) {
            return std::nullopt;
        }
        std::filesystem::path p = m_inst->windows_dir();
        for (std::size_t i = 1; i < m_parts.size(); ++i) {
            // A subdirectory, found ignoring case
            std::optional<std::filesystem::path> found;
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(p, ec)) {
                if (e.is_directory(ec) && lower(e.path().filename().string()) == m_parts[i]) {
                    found = e.path();
                    break;
                }
            }
            if (!found) {
                return std::nullopt;
            }
            p = *found;
        }
        return p;
    }

    std::string file_open::dos_dir() const {
        std::string out = "c:\\";
        for (std::size_t i = 0; i < m_parts.size(); ++i) {
            out += (i > 0 ? "\\" : "") + m_parts[i];
        }
        return out;
    }

    void file_open::refresh() {
        m_files.clear();
        m_dirs.clear();
        if (const auto dir = host_dir()) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(*dir, ec)) {
                const std::string name = lower(e.path().filename().string());
                if (e.is_directory(ec)) {
                    m_dirs.push_back(name);
                } else if (matches(m_pattern, name)) {
                    m_files.push_back(name);
                }
            }
        } else {
            m_dirs.push_back("windows"); // C:'s root: the installation only
        }
        std::ranges::sort(m_files);
        std::ranges::sort(m_dirs);
        std::vector<list_row> file_rows;
        for (const std::string& f : m_files) {
            file_rows.push_back({.text = f, .icon = nullptr, .indent = 0});
        }
        m_dialog.set_rows(files, std::move(file_rows));
        m_dialog.selected(files) = -1;
        m_file_selected = -1;
        // The tree: C:\, the path's directories open (the listed one "current"), its subdirectories closed
        std::vector<list_row> dir_rows;
        dir_rows.push_back({.text = "c:\\", .icon = &m_glyphs[m_parts.empty() ? current_folder : open_folder],
                            .indent = 0});
        for (std::size_t i = 0; i < m_parts.size(); ++i) {
            dir_rows.push_back({.text = m_parts[i],
                                .icon = &m_glyphs[i + 1 == m_parts.size() ? current_folder : open_folder],
                                .indent = static_cast<int>(i + 1) * level_indent});
        }
        for (const std::string& d : m_dirs) {
            dir_rows.push_back({.text = d, .icon = &m_glyphs[closed_folder],
                                .indent = static_cast<int>(m_parts.size() + 1) * level_indent});
        }
        m_dialog.set_rows(dirs, std::move(dir_rows));
        m_dialog.selected(dirs) = static_cast<int>(m_parts.size());
        m_dialog.set_text(current_dir, dos_dir());
    }

    void file_open::open(const look::theme& t, const std::string& caption, const std::string& filter,
                         std::optional<wm::ipoint> owner_client) {
        // "label#patterns#label#patterns#"
        m_types.clear();
        std::size_t from = 0;
        while (from < filter.size()) {
            const std::size_t a = filter.find('#', from);
            if (a == std::string::npos) {
                break;
            }
            const std::size_t b = filter.find('#', a + 1);
            m_types.emplace_back(filter.substr(from, a - from),
                                 filter.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1));
            if (b == std::string::npos) {
                break;
            }
            from = b + 1;
        }
        if (m_types.empty()) {
            m_types.emplace_back("All Files (*.*)", "*.*");
        }
        std::vector<std::string> labels;
        for (const auto& [label, patterns] : m_types) {
            labels.push_back(label);
        }
        m_dialog.set_items(types, std::move(labels));
        m_dialog.selected(types) = 0;
        m_type_selected = 0;
        m_dialog.set_items(drives, {"c:"});
        m_dialog.selected(drives) = 0;
        m_pattern = m_types.front().second;
        m_parts = {"windows"};
        m_dialog.set_caption(caption);
        m_dialog.set_text(file_name, m_pattern);
        refresh();
        m_dialog.open(t, owner_client);
    }

    void file_open::error(const look::theme& t, std::uint16_t id, const std::string& name) {
        std::string text = m_commdlg ? m_commdlg->string(id).value_or("%s") : std::string("%s");
        if (const std::size_t at = text.find("%s"); at != std::string::npos) {
            text.replace(at, 2, name);
        }
        m_message.emplace(make_message_box(t, "commdlg.message", "Open", text, &m_exclamation, mb_buttons::ok));
        m_message->open(t);
    }

    std::optional<file_open::result> file_open::take(const std::string& typed, const look::theme& t) {
        std::string name = lower(typed);
        while (!name.empty() && name.back() == ' ') {
            name.pop_back();
        }
        if (name.empty()) {
            return std::nullopt;
        }
        if (name.find_first_of("*?") != std::string::npos) {
            m_pattern = name; // a pattern: the files it matches
            refresh();
            return std::nullopt;
        }
        if (name == "..") {
            if (!m_parts.empty()) {
                m_parts.pop_back();
            }
            m_dialog.set_text(file_name, m_pattern);
            refresh();
            return std::nullopt;
        }
        if (std::ranges::find(m_dirs, name) != m_dirs.end()) {
            m_parts.push_back(name);
            m_dialog.set_text(file_name, m_pattern);
            refresh();
            return std::nullopt;
        }
        bool found = std::ranges::find(m_files, name) != m_files.end();
        if (const auto dir = host_dir(); !found && dir) {
            // A file the pattern hides: found ignoring case
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(*dir, ec)) {
                found = found || (!e.is_directory(ec) && lower(e.path().filename().string()) == name);
            }
        }
        if (found) {
            return result{.ok = true, .path = upper(dos_dir() + "\\" + name)};
        }
        // Not here: COMMDLG says so (a path is beyond this playground's one directory tree)
        error(t, name.find('\\') != std::string::npos ? path_does_not_exist : cannot_find_file, typed);
        return std::nullopt;
    }

    std::optional<file_open::result> file_open::run(nkx::ui::context& ui, const look::theme& t) {
        std::optional<result> out;
        if (const auto pressed = m_dialog.run(ui, t)) {
            if (*pressed == id_ok) {
                out = take(m_dialog.text(file_name), t);
            } else if (*pressed == id_cancel) {
                out = result{.ok = false, .path = {}};
            } else if (*pressed == files) {
                const int i = m_dialog.selected(files);
                if (i >= 0 && i < static_cast<int>(m_files.size())) {
                    out = take(m_files[static_cast<std::size_t>(i)], t);
                }
            } else if (*pressed == dirs) {
                // A directory row: C:\ (0), one of the path's, or a subdirectory
                const int i = m_dialog.selected(dirs);
                const int depth = static_cast<int>(m_parts.size());
                if (i >= 0 && i <= depth) {
                    m_parts.resize(static_cast<std::size_t>(i));
                } else if (i > depth && i - depth - 1 < static_cast<int>(m_dirs.size())) {
                    m_parts.push_back(m_dirs[static_cast<std::size_t>(i - depth - 1)]);
                }
                m_dialog.set_text(file_name, m_pattern);
                refresh();
            } else if (*pressed == help) {
                // No help in the playground
            }
        }
        if (m_dialog.is_open()) {
            // A file chosen in the list goes to File Name; another type lists its files
            if (const int i = m_dialog.selected(files); i != m_file_selected) {
                m_file_selected = i;
                if (i >= 0 && i < static_cast<int>(m_files.size())) {
                    m_dialog.set_text(file_name, m_files[static_cast<std::size_t>(i)]);
                }
            }
            if (const int i = m_dialog.selected(types); i != m_type_selected && i >= 0 &&
                                                         i < static_cast<int>(m_types.size())) {
                m_type_selected = i;
                m_pattern = m_types[static_cast<std::size_t>(i)].second;
                m_dialog.set_text(file_name, m_pattern);
                refresh();
            }
        }
        if (m_message) {
            if (m_message->run(ui, t)) {
                m_message.reset();
            }
        }
        if (out) {
            m_dialog.close();
        }
        return out;
    }
}
