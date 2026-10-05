/**
 * @file installation.cc
 * @brief A Windows 95 installation
 */

#include "res/installation.hh"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace win95::res {
    namespace {
        [[nodiscard]] std::string upper_ascii(std::string_view s) {
            std::string out(s);
            for (char& c : out) {
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            return out;
        }

        void index_directory(const std::filesystem::path& dir, std::map<std::string, std::filesystem::path>& out) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                if (!e.is_directory(ec)) {
                    out.try_emplace(upper_ascii(e.path().filename().string()), e.path());
                }
            }
        }

        /// The language's code page: Cyrillic ones are 1251
        [[nodiscard]] code_page code_page_of(std::string_view language) {
            const std::string l = upper_ascii(language);
            for (const char* cyrillic : {"RUS", "UKR", "BEL", "BGR", "SRB", "MKD"}) {
                if (l == cyrillic) {
                    return code_page::windows_1251;
                }
            }
            return code_page::windows_1252;
        }

        /// The child of `dir` named `name`, ignoring case
        [[nodiscard]] std::optional<std::filesystem::path> child(const std::filesystem::path& dir, std::string_view name) {
            const std::string want = fold_case(name);
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                if (fold_case(e.path().filename().string()) == want) {
                    return e.path();
                }
            }
            return std::nullopt;
        }
    }

    std::string fold_case(std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            const auto b = static_cast<unsigned char>(s[i]);
            if (b < 0x80) {
                out += static_cast<char>(std::tolower(b));
            } else if (b == 0xD0 && i + 1 < s.size()) {
                // U+0400-U+043F: А-П (D0 90-9F) to а-п (D0 B0-BF); Р-Я (D0 A0-AF) to р-я (D1 80-8F); Ё (D0 81) to ё (D1 91)
                const auto c = static_cast<unsigned char>(s[++i]);
                if (c >= 0x90 && c <= 0x9F) {
                    out += static_cast<char>(0xD0);
                    out += static_cast<char>(c + 0x20);
                } else if (c >= 0xA0 && c <= 0xAF) {
                    out += static_cast<char>(0xD1);
                    out += static_cast<char>(c - 0x20);
                } else if (c == 0x81) {
                    out += static_cast<char>(0xD1);
                    out += static_cast<char>(0x91);
                } else {
                    out += static_cast<char>(0xD0);
                    out += static_cast<char>(c);
                }
            } else {
                out += static_cast<char>(b);
            }
        }
        return out;
    }

    nkx::expected<installation, std::string> installation::open(const std::filesystem::path& dir) {
        installation inst;
        inst.m_dir = dir;
        index_directory(dir, inst.m_files);
        if (const auto system = child(dir, "SYSTEM")) {
            index_directory(*system, inst.m_files);
        }
        for (const char* required : {"WIN.INI", "EXPLORER.EXE", "USER.DAT"}) {
            if (!inst.m_files.contains(required)) {
                return nkx::make_unexpected(dir.string() + " has no " + required + ": not a Windows 95 directory");
            }
        }
        auto win_ini = ini_file::load(inst.m_files["WIN.INI"]);
        if (!win_ini) {
            return nkx::make_unexpected(win_ini.error());
        }
        inst.m_win_ini = std::move(*win_ini);
        inst.m_cp = code_page_of(inst.m_win_ini.get("intl", "sLanguage").value_or(""));
        auto user = registry::load(inst.m_files["USER.DAT"], inst.m_cp);
        if (!user) {
            return nkx::make_unexpected(user.error());
        }
        inst.m_user = std::move(*user);
        if (const auto it = inst.m_files.find("SYSTEM.DAT"); it != inst.m_files.end()) {
            if (auto system = registry::load(it->second, inst.m_cp)) {
                inst.m_system = std::move(*system);
            }
        }
        return inst;
    }

    std::optional<std::filesystem::path> installation::find(std::string_view name) const {
        const auto it = m_files.find(upper_ascii(name));
        return it != m_files.end() ? std::optional(it->second) : std::nullopt;
    }

    nkx::expected<exe_module, std::string> installation::module(std::string_view name) const {
        const std::string key = upper_ascii(name);
        if (const auto it = m_modules.find(key); it != m_modules.end()) {
            return it->second;
        }
        const auto path = find(name);
        if (!path) {
            return nkx::make_unexpected(std::string(name) + " isn't in the installation");
        }
        auto module = exe_module::load(*path, m_cp);
        if (!module) {
            return nkx::make_unexpected(module.error());
        }
        m_modules.emplace(key, *module);
        return *module;
    }

    std::optional<std::filesystem::path> installation::map_dos_path(std::string_view dos_path) const {
        if (dos_path.size() < 2 || dos_path[1] != ':' || std::toupper(static_cast<unsigned char>(dos_path[0])) != 'C') {
            return std::nullopt;
        }
        std::filesystem::path at = drive_root();
        std::string_view rest = dos_path.substr(2);
        while (!rest.empty()) {
            const std::size_t slash = rest.find_first_of("\\/");
            const std::string_view part = rest.substr(0, slash);
            rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
            if (part.empty() || part == ".") {
                continue;
            }
            const auto next = child(at, part);
            if (!next) {
                return std::nullopt;
            }
            at = *next;
        }
        return at;
    }

    std::optional<std::filesystem::path> installation::shell_folder(std::string_view name) const {
        const auto dos = m_user.string("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", name);
        return dos ? map_dos_path(*dos) : std::nullopt;
    }

    menu_entry read_menu_folder(const std::filesystem::path& dir, code_page cp) {
        menu_entry folder{.name = dir.filename().string(), .file = dir, .folder = true, .children = {}, .link = {}};
        std::vector<menu_entry> folders, items;
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string file = e.path().filename().string();
            if (e.is_directory(ec)) {
                folders.push_back(read_menu_folder(e.path(), cp));
                continue;
            }
            const std::string ext = fold_case(e.path().extension().string());
            if (ext != ".lnk" && ext != ".pif" && ext != ".url" && ext != ".exe") {
                continue; // desktop.ini and the like
            }
            menu_entry item{.name = e.path().stem().string(), .file = e.path(), .folder = false, .children = {},
                            .link = {}};
            if (ext == ".lnk") {
                if (auto link = wincommon::res::load_shell_link(e.path(), cp)) {
                    item.link = std::move(*link);
                }
            }
            items.push_back(std::move(item));
        }
        const auto by_name = [](const menu_entry& a, const menu_entry& b) { return fold_case(a.name) < fold_case(b.name); };
        std::ranges::sort(folders, by_name);
        std::ranges::sort(items, by_name);
        folder.children = std::move(folders);
        folder.children.insert(folder.children.end(), std::make_move_iterator(items.begin()),
                               std::make_move_iterator(items.end()));
        return folder;
    }

    menu_entry installation::start_menu() const {
        const auto dir = shell_folder("Start Menu");
        return dir ? read_menu_folder(*dir, m_cp) : menu_entry{.name = {}, .file = {}, .folder = true, .children = {},
                                                               .link = {}};
    }

    std::vector<menu_entry> installation::desktop_entries() const {
        const auto dir = shell_folder("Desktop");
        return dir ? read_menu_folder(*dir, m_cp).children : std::vector<menu_entry>{};
    }
}
