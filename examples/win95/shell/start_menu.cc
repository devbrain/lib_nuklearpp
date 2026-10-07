/**
 * @file start_menu.cc
 * @brief The Start menu
 */

#include "shell/start_menu.hh"

#include "shell/menu_look.hh"

#include <algorithm>
#include <functional>

namespace win95::shell {
    namespace {
        constexpr std::uint16_t start_menu_template = 204; // EXPLORER.EXE's
        constexpr std::uint16_t find_template = 229;       // SHELL32.DLL's: Files or Folders, Computer
        constexpr std::uint16_t start_text = 578;          // "Пуск"

        // The template's IDs
        constexpr std::uint16_t programs = 504, favorites = 507, documents = 501, settings = 508, find = 520,
                                log_off = 402, suspend = 409, eject = 410, windows_update = 414, active_desktop = 556,
                                folder_options = 555;

        /// The SHELL32 icon of a template item; -1: none
        [[nodiscard]] int icon_of(std::uint16_t id) {
            using namespace res::shell_icon;
            switch (id) {
                case programs: return res::shell_icon::programs;
                case favorites: return res::shell_icon::favorites;
                case documents: return res::shell_icon::documents;
                case settings: return res::shell_icon::settings;
                case find: return res::shell_icon::find;
                case 503: return help;
                case 401: return run;
                case 506: return shut_down;
                case 505: return control_panel;
                case 510: return printers;
                case 413: return 39;          // the taskbar
                case folder_options: return folder;
                case active_desktop: return 34; // the desktop
                case 4: return 45;              // Find: Files or Folders
                case 5: return 49;              // Find: Computer
                default: return -1;
            }
        }

        /// A file name as menu text: `&` doubled, so it isn't a mnemonic mark
        [[nodiscard]] std::string literal(std::string_view name) {
            std::string out;
            for (const char c : name) {
                out += c;
                if (c == '&') {
                    out += '&';
                }
            }
            return out;
        }
    }

    start_menu::start_menu(const res::installation& inst, const look::theme& t)
        : m_installation(&inst),
          m_theme(&t) {
        auto explorer = inst.module("EXPLORER.EXE");
        if (!explorer) {
            return;
        }
        m_button_text = explorer->string(start_text).value_or("Start");
        auto tmpl = explorer->menu(start_menu_template);
        if (!tmpl || tmpl->empty()) {
            return;
        }
        const std::vector<wincommon::res::menu_item>& top = tmpl->front().children;
        // "(пусто)": the placeholder of the template's empty popups
        for (const auto& it : top) {
            if (it.popup && !it.children.empty() && it.children.front().id != 0 && m_empty.empty() &&
                (it.id == programs || it.id == documents)) {
                m_empty = it.children.front().text;
            }
        }
        if (m_empty.empty()) {
            m_empty = "(Empty)";
        }

        const res::menu_entry start_folder = inst.start_menu();
        // The Programs folder: the registry's, else the Start Menu's "Programs"
        const std::string programs_dir = res::fold_case(
            inst.shell_folder("Programs").value_or(start_folder.file / "Programs").string());
        const auto shell_icon = [&](int index) -> std::optional<res::icon_ref> {
            if (index < 0) {
                return std::nullopt;
            }
            return res::shell32_icon(inst, index);
        };
        // The template's items, as Explorer shows them: without Log Off, Suspend, Eject (for profiles, laptops and
        // docking stations) and Windows Update
        const auto from_template = [&](const std::vector<wincommon::res::menu_item>& items, auto&& self)
            -> std::vector<item> {
            std::vector<item> out;
            for (const auto& it : items) {
                if (it.id == log_off || it.id == suspend || it.id == eject || it.id == windows_update) {
                    continue;
                }
                if (it.separator) {
                    if (!out.empty() && !out.back().separator) {
                        out.push_back({.text = {}, .icon = {}, .command = 0, .separator = true, .submenu = false,
                                       .grayed = false, .children = {}, .entry = {}});
                    }
                    continue;
                }
                item i{.text = it.text, .icon = shell_icon(icon_of(it.id)), .command = it.id, .separator = false,
                       .submenu = it.popup, .grayed = false, .children = {}, .entry = {}};
                if (it.popup) {
                    i.children = self(it.children, self);
                }
                out.push_back(std::move(i));
            }
            while (!out.empty() && out.back().separator) {
                out.pop_back();
            }
            return out;
        };
        m_items = from_template(top, from_template);

        // The submenus Explorer fills
        for (item& i : m_items) {
            if (i.command == programs) {
                const auto at = std::ranges::find_if(start_folder.children, [&](const res::menu_entry& e) {
                    return e.folder && res::fold_case(e.file.string()) == programs_dir;
                });
                i.children = at != start_folder.children.end() ? folder_items(*at) : folder_items({});
            } else if (i.command == favorites || i.command == documents) {
                const auto dir = inst.shell_folder(i.command == favorites ? "Favorites" : "Recent");
                i.children = folder_items(dir ? res::read_menu_folder(*dir, inst.codepage()) : res::menu_entry{});
            } else if (i.command == find) {
                i.children.clear();
                if (auto shell32 = inst.module("SHELL32.DLL")) {
                    if (auto f = shell32->menu(find_template); f && !f->empty()) {
                        for (const auto& it : f->front().children) {
                            i.children.push_back({.text = it.text, .icon = shell_icon(icon_of(it.id)), .command = 0,
                                                  .separator = false, .submenu = false, .grayed = false,
                                                  .children = {}, .entry = {}});
                        }
                    }
                }
                const std::string ext = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FindExtensions\\Static";
                for (const std::string& key : inst.system().subkeys(ext)) {
                    const std::string at = ext + "\\" + key + "\\0";
                    const auto text = inst.system().string(at, "");
                    if (!text) {
                        continue;
                    }
                    const auto icon = inst.system().string(at + "\\DefaultIcon", "");
                    i.children.push_back({.text = *text,
                                          .icon = icon ? res::parse_icon_location(inst, *icon) : std::nullopt,
                                          .command = 0, .separator = false, .submenu = false, .grayed = false,
                                          .children = {}, .entry = {}});
                }
            }
        }
        // The Start Menu folder's own entries go at the top, above a separator
        std::vector<item> own;
        for (const res::menu_entry& e : start_folder.children) {
            if (e.folder && res::fold_case(e.file.string()) == programs_dir) {
                continue;
            }
            const res::menu_entry folder{.name = {}, .file = {}, .folder = true, .children = {e}, .link = {}};
            auto items = folder_items(folder);
            own.insert(own.end(), items.begin(), items.end());
        }
        if (!own.empty()) {
            own.push_back({.text = {}, .icon = {}, .command = 0, .separator = true, .submenu = false, .grayed = false,
                           .children = {}, .entry = {}});
            m_items.insert(m_items.begin(), own.begin(), own.end());
        }
    }

    std::vector<start_menu::item> start_menu::folder_items(const res::menu_entry& folder) const {
        std::vector<item> out;
        for (const res::menu_entry& e : folder.children) {
            item i{.text = literal(e.name),
                   .icon = res::entry_icon(*m_installation, e, res::shell_icon::program_group),
                   .command = e.folder ? std::uint16_t{0} : static_cast<std::uint16_t>(start_command::open_item),
                   .separator = false,
                   .submenu = e.folder,
                   .grayed = false,
                   .children = {},
                   .entry = e.folder ? std::nullopt : std::optional(e)};
            if (e.folder) {
                i.children = folder_items(e);
            }
            out.push_back(std::move(i));
        }
        if (out.empty()) {
            out.push_back({.text = m_empty, .icon = {}, .command = 0, .separator = false, .submenu = false,
                           .grayed = true, .children = {}, .entry = {}});
        }
        return out;
    }

    void start_menu::build_items(nkx::ui::context& ui, const std::vector<item>& items, int icon_size,
                                 start_choice& choice) const {
        for (const item& i : items) {
            if (i.separator) {
                nkx::ui::menu_separator(ui);
                continue;
            }
            std::optional<struct nk_image> icon;
            if (i.icon) {
                icon = m_theme->icon(*i.icon, icon_size).image();
            }
            if (i.submenu) {
                nkx_ui_submenu(ui, i.text, {.disabled = false, .checked = false, .radio = false, .icon = icon,
                                            .popup = menu_look::submenu_style()}) {
                    build_items(ui, i.children, 16, choice);
                }
                continue;
            }
            // A file's item is known by its file: "README.TXT" and "README.LNK" are both "README"
            const nkx::ui::menu_item_options options{.disabled = i.grayed, .checked = false, .radio = false, .icon = icon,
                                                     .popup = {}};
            const bool chosen = i.entry ? nkx::ui::menu_item(ui, nkx::ui::id{std::hash<std::string>{}(i.entry->file.string())},
                                                             i.text, options)
                                        : nkx::ui::menu_item(ui, i.text, options);
            if (chosen) {
                choice.command = static_cast<start_command>(i.command);
                choice.entry = i.entry;
            }
        }
    }

    start_choice start_menu::build(nkx::ui::context& ui, look::irect button) const {
        start_choice choice;
        nkx_ui_menu_at(ui, title, button.nk(),
                       {.group = {}, .below = nk_vec2(static_cast<float>(button.x), static_cast<float>(button.bottom())),
                        .above_y = static_cast<float>(button.y), .opens_on_press = true, .system_box = false,
                        .popup = menu_look::start_menu_style()}) {
            build_items(ui, m_items, 32, choice);
        }
        return choice;
    }
}
