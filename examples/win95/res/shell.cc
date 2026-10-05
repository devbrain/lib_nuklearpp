/**
 * @file shell.cc
 * @brief What the shell shows
 */

#include "res/shell.hh"

#include <algorithm>
#include <charconv>
#include <system_error>

namespace win95::res {
    namespace {
        constexpr std::string_view classes = "Software\\Classes\\";
        constexpr std::string_view my_computer = "{20D04FE0-3AEA-1069-A2D8-08002B30309D}";
        constexpr std::string_view network = "{208D2C60-3AEA-1069-A2D7-08002B30309D}";
        constexpr std::string_view recycle_bin = "{645FF040-5081-101B-9F08-00AA002F954E}";
        constexpr std::string_view internet = "{FBF23B42-E3F0-101B-8488-00AA003E56F8}";

        /// The file named `name` in `dir`, ignoring case
        [[nodiscard]] std::optional<std::filesystem::path> child_of(const std::filesystem::path& dir,
                                                                    std::string_view name) {
            const std::string want = fold_case(name);
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                if (fold_case(e.path().filename().string()) == want) {
                    return e.path();
                }
            }
            return std::nullopt;
        }

        /// A DOS path or a bare name, as a file of the installation
        [[nodiscard]] std::optional<std::filesystem::path> locate(const installation& inst, std::string_view name,
                                                                  const std::filesystem::path& beside) {
            while (!name.empty() && (name.front() == '"' || name.front() == ' ')) {
                name.remove_prefix(1);
            }
            while (!name.empty() && (name.back() == '"' || name.back() == ' ')) {
                name.remove_suffix(1);
            }
            if (name.empty()) {
                return std::nullopt;
            }
            if (name.find(':') != std::string_view::npos) {
                return inst.map_dos_path(name);
            }
            if (name.find_first_of("\\/") == std::string_view::npos) {
                if (auto found = inst.find(name)) {
                    return found;
                }
            }
            return beside.empty() ? std::nullopt : child_of(beside, name);
        }

        [[nodiscard]] bool policy(const installation& inst, std::string_view name) {
            return inst.user().dword("Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer", name)
                       .value_or(0) != 0;
        }

        /// The Recycle Bin holds files: RECYCLED has more than its desktop.ini and INFO files
        [[nodiscard]] bool recycle_bin_full(const installation& inst) {
            const auto dir = child_of(inst.drive_root(), "RECYCLED");
            if (!dir) {
                return false;
            }
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(*dir, ec)) {
                const std::string name = fold_case(e.path().filename().string());
                if (name != "desktop.ini" && !name.starts_with("info")) {
                    return true;
                }
            }
            return false;
        }
    }

    icon_ref shell32_icon(const installation& inst, int index) {
        return {inst.find("SHELL32.DLL").value_or(inst.windows_dir() / "SYSTEM" / "SHELL32.DLL"), index};
    }

    std::optional<icon_ref> parse_icon_location(const installation& inst, std::string_view location,
                                                const std::filesystem::path& beside) {
        int index = 0;
        std::string_view file = location;
        if (const std::size_t comma = location.rfind(','); comma != std::string_view::npos) {
            std::string_view digits = location.substr(comma + 1);
            while (!digits.empty() && digits.front() == ' ') {
                digits.remove_prefix(1);
            }
            const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), index);
            if (ec == std::errc{}) {
                file = location.substr(0, comma);
            } else {
                index = 0;
            }
        }
        const auto path = locate(inst, file, beside);
        if (!path) {
            return std::nullopt;
        }
        return icon_ref{*path, index};
    }

    std::optional<icon_ref> type_icon(const installation& inst, std::string_view extension,
                                      const std::filesystem::path& file) {
        const auto type = inst.system().string(std::string(classes) + std::string(extension), "");
        if (!type || type->empty()) {
            return std::nullopt;
        }
        const auto icon = inst.system().string(std::string(classes) + *type + "\\DefaultIcon", "");
        if (!icon) {
            return std::nullopt;
        }
        if (icon->find("%1") != std::string::npos) {
            return file.empty() ? std::nullopt : std::optional(icon_ref{file, 0});
        }
        return parse_icon_location(inst, *icon);
    }

    bool is_shortcut_type(const installation& inst, std::string_view extension) {
        const auto type = inst.system().string(std::string(classes) + std::string(extension), "");
        if (!type || type->empty()) {
            return false;
        }
        const auto values = inst.system().values(std::string(classes) + *type);
        return std::ranges::any_of(values, [](const registry::value& v) {
            return wincommon::res::equal_ignoring_case(v.name, "IsShortcut");
        });
    }

    class_info clsid_info(const installation& inst, std::string_view clsid, std::string_view icon_value) {
        const std::string key = std::string(classes) + "CLSID\\" + std::string(clsid);
        class_info info;
        info.name = inst.system().string(key, "").value_or("");
        const auto icon = inst.system().string(key + "\\DefaultIcon", icon_value);
        if (icon) {
            info.icon = parse_icon_location(inst, *icon);
        }
        return info;
    }

    icon_ref entry_icon(const installation& inst, const menu_entry& e, int folder_icon) {
        if (e.folder) {
            // desktop.ini: an icon of its own, or a shell object's class (a briefcase)
            if (const auto ini_path = child_of(e.file, "desktop.ini")) {
                if (const auto ini = ini_file::load(*ini_path)) {
                    if (const auto file = ini->get(".ShellClassInfo", "IconFile")) {
                        const int index = std::atoi(ini->get(".ShellClassInfo", "IconIndex").value_or("0").c_str());
                        if (const auto path = locate(inst, *file, e.file)) {
                            return {*path, index};
                        }
                    }
                    if (const auto clsid = ini->get(".ShellClassInfo", "CLSID")) {
                        if (auto icon = clsid_info(inst, *clsid).icon) {
                            return *icon;
                        }
                    }
                }
            }
            return shell32_icon(inst, folder_icon);
        }
        const std::string ext = fold_case(e.file.extension().string());
        if (e.link) {
            const auto target = e.link->target.empty() ? std::nullopt : inst.map_dos_path(e.link->target);
            const std::filesystem::path beside = target ? target->parent_path() : std::filesystem::path{};
            if (!e.link->icon_location.empty()) {
                if (auto icon = parse_icon_location(inst, e.link->icon_location + "," +
                                                              std::to_string(e.link->icon_index), beside)) {
                    return *icon;
                }
            }
            if (target) {
                std::error_code ec;
                if (std::filesystem::is_directory(*target, ec)) {
                    return shell32_icon(inst, shell_icon::folder);
                }
                const std::string target_ext = fold_case(target->extension().string());
                if (target_ext == ".exe" || target_ext == ".ico") {
                    return {*target, 0};
                }
                if (auto icon = type_icon(inst, target_ext, *target)) {
                    return *icon;
                }
                return shell32_icon(inst, shell_icon::document);
            }
            return shell32_icon(inst, shell_icon::application);
        }
        if (ext == ".pif") {
            if (const auto pifmgr = inst.find("PIFMGR.DLL")) {
                return {*pifmgr, 0};
            }
            return shell32_icon(inst, shell_icon::application);
        }
        if (ext == ".exe") {
            return {e.file, 0};
        }
        if (auto icon = type_icon(inst, ext, e.file)) {
            return *icon;
        }
        return shell32_icon(inst, shell_icon::document);
    }

    std::vector<desktop_object> desktop_objects(const installation& inst) {
        std::vector<desktop_object> out;
        const auto shell32 = inst.module("SHELL32.DLL");
        const auto string_of = [&](std::uint16_t id) {
            return shell32 ? shell32->string(id).value_or("") : std::string();
        };
        const auto object = [&](std::string_view clsid, std::string name, int fallback_icon,
                                std::string_view icon_value = {}) {
            const class_info info = clsid_info(inst, clsid, icon_value);
            if (name.empty()) {
                name = info.name;
            }
            return desktop_object{.name = std::move(name),
                                  .icon = info.icon.value_or(shell32_icon(inst, fallback_icon)),
                                  .shortcut = false,
                                  .clsid = std::string(clsid),
                                  .entry = {}};
        };

        // My Computer and Network Neighborhood: named by SHELL32's strings
        out.push_back(object(my_computer, string_of(9216), shell_icon::my_computer));
        if (!policy(inst, "NoNetHood")) {
            out.push_back(object(network, string_of(9217), shell_icon::network));
        }

        // The desktop's other shell objects, by name
        std::vector<desktop_object> others;
        for (const std::string& clsid :
             inst.system().subkeys("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Desktop\\NameSpace")) {
            if (wincommon::res::equal_ignoring_case(clsid, recycle_bin)) {
                others.push_back(object(clsid, string_of(8964), shell_icon::recycle_empty,
                                        recycle_bin_full(inst) ? "Full" : "Empty"));
            } else {
                others.push_back(object(clsid, {}, shell_icon::folder));
            }
        }
        if (!policy(inst, "NoInternetIcon") && inst.system().has_key(std::string(classes) + "CLSID\\" +
                                                                    std::string(internet))) {
            others.push_back(object(internet, {}, shell_icon::document));
        }
        std::erase_if(others, [](const desktop_object& o) { return o.name.empty(); });
        std::ranges::sort(others, [](const desktop_object& a, const desktop_object& b) {
            return fold_case(a.name) < fold_case(b.name);
        });
        out.insert(out.end(), others.begin(), others.end());

        // The Desktop folder's files and folders
        for (menu_entry& e : inst.desktop_entries()) {
            const std::string ext = fold_case(e.file.extension().string());
            desktop_object o{.name = e.name,
                             .icon = entry_icon(inst, e),
                             .shortcut = !e.folder && is_shortcut_type(inst, ext),
                             .clsid = {},
                             .entry = std::move(e)};
            out.push_back(std::move(o));
        }
        return out;
    }
}
