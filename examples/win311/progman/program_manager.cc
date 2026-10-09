/**
 * @file program_manager.cc
 * @brief Program Manager: its window, menus, dialogs, and its groups in the toolkit's MDI area
 */

#include "progman/program_manager.hh"

#include <nuklearpp/ui/menu.hh>

#include <sdlpp/core/sdl.hh> // SDL_Log

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace win311::progman {
    using res::sys_color;

    namespace {
        constexpr std::size_t group_icon_index = 7; ///< in PROGMAN.EXE: a window with small icons
        constexpr std::size_t app_icon_index = 0;   ///< Program Manager's own
        constexpr int default_icon_index = 1;       ///< for programs without icons (not verified against Windows)
        // Buttons of Program Manager's dialogs
        constexpr std::uint16_t browse_button = 112, change_icon_button = 102, help_button = 126;
        constexpr int icon_inset = 2;               ///< from a minimized window's icon position to its icon
        // USER draws a minimized window's title 2 pixels under the icon, centered on its middle column (15 of 32)

        // System commands (SC_*), as USER.EXE's system menus carry them
        namespace sc {
            constexpr std::uint16_t size = 0xF000, move = 0xF010, minimize = 0xF020, maximize = 0xF030,
                                    next_window = 0xF040, close = 0xF060, restore = 0xF120, task_list = 0xF130;
        }
        // Program Manager's menu items (PROGMAN.EXE's menu), and the groups MDI lists in the Window menu
        namespace pm {
            constexpr std::uint16_t new_object = 101, open = 102, del = 105, properties = 106, run = 107,
                                    exit_windows = 108, about = 403;
            constexpr std::uint16_t move = 103, copy = 104, auto_arrange = 201, minimize_on_use = 202,
                                    save_settings = 204, cascade = 301, tile = 302, arrange_icons = 303;
            constexpr std::uint16_t first_window = 0x7F00; ///< + the group's number
        }

        [[nodiscard]] bool ini_flag(const res::ini_file& ini, std::string_view key, bool fallback) {
            const auto v = ini.get("Settings", key);
            return v ? std::atoi(v->c_str()) != 0 : fallback;
        }

        /// "x1 y1 x2 y2 show" -> placement
        [[nodiscard]] wm::placement parse_window(const std::string& text) {
            std::istringstream in(text);
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0, show = 1;
            wm::placement p;
            if (in >> x1 >> y1 >> x2 >> y2) {
                p.normal = {x1, y1, x2 - x1, y2 - y1};
            } else {
                p.normal = {68, 48, 512, 336};
            }
            if (in >> show) {
                p.state = show == 2 ? wm::show::minimized : show == 3 ? wm::show::maximized : wm::show::normal;
            }
            return p;
        }

        [[nodiscard]] nkx::expected<nkx::sdlpp::texture, std::string> icon_texture(const res::ne_module& m,
                                                                                 std::size_t index,
                                                                                 ::sdlpp::renderer& renderer) {
            const auto picture = m.icon(index);
            if (!picture) {
                return nkx::make_unexpected(picture.error());
            }
            return look::to_texture(renderer, *picture);
        }
    }

    nkx::expected<std::unique_ptr<program_manager>, std::string>
    program_manager::create(const res::installation& inst, const engine& e, ::sdlpp::renderer& renderer) {
        auto pm = std::make_unique<program_manager>();
        const look::theme& t = e.theme();
        pm->m_engine = &e;
        pm->m_theme = &t;
        pm->m_metrics = e.metrics();
        pm->m_place = parse_window(inst.progman_ini().get("Settings", "Window").value_or(""));

        const auto exe = inst.module("PROGMAN.EXE");
        if (!exe) {
            return nkx::make_unexpected(exe.error());
        }
        const auto menus = exe->ids(res::resource_kind::menu);
        if (menus.empty()) {
            return nkx::make_unexpected(std::string("PROGMAN.EXE has no menu"));
        }
        auto menu = exe->menu(menus.front());
        if (!menu) {
            return nkx::make_unexpected(menu.error());
        }
        pm->m_menu = std::move(*menu);
        const auto user = inst.module("USER.EXE");
        if (!user) {
            return nkx::make_unexpected(user.error());
        }
        auto system_menu = user->menu(1);
        auto child_system_menu = user->menu(2);
        if (!system_menu || !child_system_menu) {
            return nkx::make_unexpected("USER.EXE: " + (!system_menu ? system_menu.error() : child_system_menu.error()));
        }
        // Each is one popup (the box's)
        if (system_menu->empty() || child_system_menu->empty()) {
            return nkx::make_unexpected(std::string("USER.EXE: an empty system menu"));
        }
        pm->m_system_menu = std::move(system_menu->front().children);
        pm->m_child_system_menu = std::move(child_system_menu->front().children);

        // The dialogs: SHELL.DLL's About box, Program Manager's Exit Windows (with USER.EXE's information icon)
        pm->m_about = ui::shell_about(inst, "Program Manager", "Microsoft Windows Program Manager", &pm->m_app_icon,
                                      "progman.about");
        // The system icons (OIC_*: 32513 stop, 32514 question, 32515 exclamation, 32516 information) are the display
        // driver's
        if (const auto driver = inst.display_driver()) {
            for (const std::uint16_t id : {ui::icon_hand, ui::icon_question, ui::icon_exclamation, ui::icon_asterisk}) {
                if (auto icon = driver->icon_by_id(id)) {
                    if (auto texture = look::to_texture(renderer, *icon)) {
                        pm->m_system_icons.emplace(id, std::move(*texture));
                    }
                } else {
                    SDL_Log("%s", icon.error().c_str());
                }
            }
        }
        if (auto exit = exe->dialog(4)) {
            pm->m_exit.emplace(std::move(*exit), "progman.exit");
            pm->m_exit->set_icon(99, pm->system_icon(ui::icon_asterisk));
        }
        pm->m_exe = *exe;
        pm->m_inst = &inst;
        pm->m_renderer = &renderer;
        // File > New, Properties (an item's, a group's), Run
        const auto load = [&](std::optional<ui::dialog_box>& slot, std::uint16_t id, const char* name) {
            if (auto d = exe->dialog(id)) {
                slot.emplace(std::move(*d), name);
            } else {
                SDL_Log("%s", d.error().c_str());
            }
        };
        load(pm->m_new, 3, "progman.new");
        load(pm->m_item_props, 7, "progman.item");
        load(pm->m_group_props, 5, "progman.group");
        load(pm->m_run, 9, "progman.run");
        load(pm->m_move, 8, "progman.move");
        load(pm->m_change_icon, 6, "progman.icon");
        if (auto browse = ui::file_open::create(inst, t, renderer)) {
            pm->m_browse = std::move(*browse);
        } else {
            SDL_Log("%s", browse.error().c_str());
        }
        pm->m_auto_arrange = ini_flag(inst.progman_ini(), "AutoArrange", false);
        pm->m_minimize_on_use = ini_flag(inst.progman_ini(), "MinOnRun", false);
        pm->m_save_settings = ini_flag(inst.progman_ini(), "SaveSettings", true);
        auto group_icon = icon_texture(*exe, group_icon_index, renderer);
        auto app_icon = icon_texture(*exe, app_icon_index, renderer);
        if (!group_icon || !app_icon) {
            return nkx::make_unexpected(!group_icon ? group_icon.error() : app_icon.error());
        }
        pm->m_group_icon = std::move(*group_icon);
        pm->m_app_icon = std::move(*app_icon);

        for (const auto& ref : inst.groups()) {
            const auto g = res::load_grp(ref.path);
            if (!g) {
                SDL_Log("%s", g.error().c_str());
                continue;
            }
            auto window = group_window::from(*g, renderer);
            if (!window) {
                return nkx::make_unexpected(window.error());
            }
            window->set_number(static_cast<int>(pm->m_groups.size()) + 1);
            window->set_file(inst.progman_ini().get("Groups", "Group" + std::to_string(ref.number))
                                 .value_or(ref.path.filename().string()));
            pm->m_groups.push_back(std::move(*window));
        }
        // The groups in the MDI area, back to front as the .INI lists them (the last one active); an icon without a
        // place gets the first free slot when the area is first laid out
        // (opened first, their states after: opening one after a maximized one would move maximization along)
        for (const auto& g : pm->m_groups) {
            pm->m_mdi.open(id_of(g));
        }
        for (const auto& g : pm->m_groups) {
            pm->sync_in(g);
        }
        pm->m_next_number = static_cast<int>(pm->m_groups.size()) + 1;
        return pm;
    }

    // ------------------------------------------------------------------------------------------------- geometry

    irect program_manager::outer() const {
        if (m_place.state == wm::show::maximized) {
            const int f = m_metrics.frame;
            return {-f, -f, look::screen_width + 2 * f, look::screen_height + 2 * f};
        }
        return m_place.normal;
    }

    wm::frame_layout program_manager::layout() const {
        return wm::layout_frame(outer(), m_style, m_metrics);
    }

    irect program_manager::client() const { return layout().client; }


    int program_manager::maximized_child() const {
        const nkx::id max = m_mdi.maximized();
        return max.empty() ? -1 : index_of(max);
    }

    int program_manager::index_of(nkx::id child) const {
        for (std::size_t i = 0; i < m_groups.size(); ++i) {
            if (id_of(m_groups[i]) == child) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void program_manager::sync_in(const group_window& g) {
        const wm::placement& p = g.place();
        nkx::ui::window_state& w = m_mdi.window(id_of(g));
        w.bounds = nkx::rect(p.normal.x, p.normal.y, p.normal.w, p.normal.h);
        w.show = p.state == wm::show::minimized   ? nkx::ui::show_state::minimized
                 : p.state == wm::show::maximized ? nkx::ui::show_state::maximized
                                                  : nkx::ui::show_state::normal;
        w.icon_at = p.icon_at ? nkx::optional(nkx::point(p.icon_at->x, p.icon_at->y)) : std::nullopt;
    }

    void program_manager::sync_out() {
        for (group_window& g : m_groups) {
            const nkx::ui::window_state* w = m_mdi.find(id_of(g));
            if (w == nullptr) {
                continue;
            }
            wm::placement& p = g.place();
            const nkx::rect b = w->bounds;
            p.normal = {static_cast<int>(b.x), static_cast<int>(b.y), static_cast<int>(b.w), static_cast<int>(b.h)};
            p.state = w->show == nkx::ui::show_state::minimized   ? wm::show::minimized
                      : w->show == nkx::ui::show_state::maximized ? wm::show::maximized
                                                                  : wm::show::normal;
            p.icon_at = w->icon_at ? std::optional(wm::ipoint{static_cast<int>(w->icon_at->x),
                                                              static_cast<int>(w->icon_at->y)})
                                   : std::nullopt;
        }
        // The area's order: back to front, the active one last
        const auto order = m_mdi.order();
        std::ranges::stable_sort(m_groups, {}, [&](const group_window& g) {
            const auto at = std::ranges::find(order, id_of(g));
            return at - order.begin();
        });
    }

    // ------------------------------------------------------------------------------------------------ commands

    void program_manager::activate(int index) {
        m_mdi.activate(id_of(m_groups[static_cast<std::size_t>(index)]));
        sync_out();
    }

    void program_manager::minimize_child(int index) {
        m_mdi.minimize(id_of(m_groups[static_cast<std::size_t>(index)]));
        sync_out();
    }

    void program_manager::maximize_child(int index) {
        m_mdi.maximize(id_of(m_groups[static_cast<std::size_t>(index)]));
        sync_out();
    }

    void program_manager::restore_child(int index) {
        m_mdi.restore(id_of(m_groups[static_cast<std::size_t>(index)]));
        sync_out();
    }

    // --------------------------------------------------------------------------------------------------- menus

    const nkx::sdlpp::texture* program_manager::system_icon(std::uint16_t id) const {
        const auto it = m_system_icons.find(id);
        return it != m_system_icons.end() ? &it->second : nullptr;
    }

    void program_manager::show_message(const std::string& caption, const std::string& text, std::uint16_t icon,
                                       ui::mb_buttons b) {
        m_message.emplace(ui::make_message_box(*m_theme, "progman.message", caption, text, system_icon(icon), b));
        m_message->open(*m_theme);
    }

    namespace {
        /// `pattern` with its first %s replaced by `value`
        [[nodiscard]] std::string format1(std::string pattern, const std::string& value) {
            if (const std::size_t at = pattern.find("%s"); at != std::string::npos) {
                pattern.replace(at, 2, value);
            }
            return pattern;
        }
    }

    void program_manager::launch(int index, int item) {
        const group_window& g = m_groups[static_cast<std::size_t>(index)];
        const auto& it = g.items()[static_cast<std::size_t>(item)];
        if (m_launcher && m_launcher(it.command)) {
            return;
        }
        m_pending = pending::none;
        show_message("Program Manager",
                     "\"" + it.title + "\" is not available in this playground (it runs no programs).\n\n" + it.command,
                     ui::icon_exclamation, ui::mb_buttons::ok);
    }

    void program_manager::confirm_delete() {
        if (m_groups.empty() || !m_exe) {
            return;
        }
        const group_window& g = m_groups.back();
        const std::string caption = m_exe->string(40).value_or("Delete");
        if (g.place().state != wm::show::minimized && g.selected() >= 0) {
            m_pending = pending::delete_item;
            m_pending_group = g.number();
            m_pending_item = g.selected();
            show_message(caption,
                         format1(m_exe->string(41).value_or("Are you sure you want to delete the item '%s'?"),
                                 g.items()[static_cast<std::size_t>(g.selected())].title),
                         ui::icon_exclamation, ui::mb_buttons::yes_no);
        } else {
            m_pending = pending::delete_group;
            m_pending_group = g.number();
            show_message(caption,
                         format1(m_exe->string(42).value_or("Are you sure you want to delete the group '%s'?"), g.name()),
                         ui::icon_exclamation, ui::mb_buttons::yes_no);
        }
    }

    // ---------------------------------------------------------------------------------- New, Properties, Run

    bool program_manager::any_dialog_open() const {
        if (m_browse && m_browse->is_open()) {
            return true;
        }
        for (const auto* d : {&m_about, &m_exit, &m_new, &m_item_props, &m_group_props, &m_run, &m_move,
                              &m_change_icon}) {
            if (*d && (*d)->is_open()) {
                return true;
            }
        }
        return m_message.has_value();
    }

    wm::ipoint program_manager::owner_origin() const {
        const irect c = m_place.state == wm::show::minimized ? irect{} : client();
        return {c.x, c.y};
    }

    nkx::sdlpp::texture program_manager::icon_for(const std::string& command, std::string& path, int& index) const {
        // The program's first icon, else Program Manager's for programs without one
        std::string file = command.substr(0, command.find(' '));
        file = file.substr(file.find_last_of("\\:") + 1);
        if (m_inst != nullptr && m_renderer != nullptr && !file.empty()) {
            if (const auto module = m_inst->module(file); module && module->icon_count() > 0) {
                if (auto picture = module->icon(0)) {
                    if (auto texture = look::to_texture(*m_renderer, *picture)) {
                        path = file;
                        index = 0;
                        return std::move(*texture);
                    }
                }
            }
        }
        path = "PROGMAN.EXE";
        index = default_icon_index;
        if (m_exe && m_renderer != nullptr) {
            if (auto picture = m_exe->icon(default_icon_index)) {
                if (auto texture = look::to_texture(*m_renderer, *picture)) {
                    return std::move(*texture);
                }
            }
        }
        return {};
    }

    void program_manager::new_object() {
        if (!m_new) {
            return;
        }
        // Program Item when there is a group to put it in, else Program Group
        const bool can_item = !m_groups.empty() && m_groups.back().place().state != wm::show::minimized;
        m_new->set_radio(can_item ? 117 : 116);
        m_new->open(*m_theme, owner_origin());
    }

    void program_manager::open_selected() {
        if (m_groups.empty()) {
            return;
        }
        const group_window& g = m_groups.back();
        const int top = static_cast<int>(m_groups.size()) - 1;
        if (g.place().state == wm::show::minimized) {
            restore_child(top);
        } else if (g.selected() >= 0) {
            launch(top, g.selected());
        }
    }

    void program_manager::properties() {
        if (m_groups.empty()) {
            return;
        }
        const group_window& g = m_groups.back();
        if (g.place().state != wm::show::minimized && g.selected() >= 0 && m_item_props) {
            const auto& it = g.items()[static_cast<std::size_t>(g.selected())];
            edit_item(g.number(), g.selected(), it.title, it.command, it.working_directory, it.shortcut,
                      it.run_minimized, &it.icon);
        } else if (m_group_props) {
            m_props = {.mode = props_mode::edit_group, .group = g.number(), .item = -1};
            m_group_props->set_text(100, g.name());
            m_group_props->set_text(119, g.file());
            m_group_props->open(*m_theme, owner_origin());
        }
    }

    void program_manager::edit_item(int group, int item, const std::string& title, const std::string& command,
                                    const std::string& directory, const std::string& shortcut, bool minimized,
                                    const nkx::sdlpp::texture* icon) {
        m_props = {.mode = item < 0 ? props_mode::new_item : props_mode::edit_item, .group = group, .item = item};
        m_props_icon_chosen = false;
        ui::dialog_box& d = *m_item_props;
        d.set_text(100, title);
        d.set_text(101, command);
        d.set_text(121, directory);
        d.set_text(123, shortcut);
        d.checked(105) = minimized;
        d.set_icon(125, icon);
        d.open(*m_theme, owner_origin());
    }

    std::vector<std::string> program_manager::sorted_group_names() const {
        std::vector<std::string> names;
        for (const group_window& g : m_groups) {
            names.push_back(g.name());
        }
        std::ranges::sort(names); // the combo box is CBS_SORT
        return names;
    }

    void program_manager::move_or_copy(bool copy) {
        if (!m_move || m_groups.empty()) {
            return;
        }
        const group_window& g = m_groups.back();
        if (g.place().state == wm::show::minimized || g.selected() < 0) {
            return;
        }
        m_move_target = {.copy = copy, .group = g.number(), .item = g.selected()};
        ui::dialog_box& d = *m_move;
        d.set_caption(copy ? "Copy Program Item" : "Move Program Item");
        d.set_text(115, copy ? "Copy Program Item:" : "Move Program Item:");
        d.set_text(117, g.items()[static_cast<std::size_t>(g.selected())].title);
        d.set_text(116, g.name());
        const std::vector<std::string> names = sorted_group_names();
        d.selected(118) = static_cast<int>(std::ranges::find(names, g.name()) - names.begin());
        d.set_items(118, names);
        d.open(*m_theme, owner_origin());
    }

    void program_manager::apply_move() {
        ui::dialog_box& d = *m_move;
        d.close();
        const std::vector<std::string> names = sorted_group_names();
        const int chosen = d.selected(118);
        const int from = group_by_number(m_move_target.group);
        if (from < 0 || chosen < 0 || chosen >= static_cast<int>(names.size())) {
            return;
        }
        int to = -1;
        for (std::size_t i = 0; i < m_groups.size(); ++i) {
            if (m_groups[i].name() == names[static_cast<std::size_t>(chosen)]) {
                to = static_cast<int>(i);
            }
        }
        group_window& source = m_groups[static_cast<std::size_t>(from)];
        if (to < 0 || m_move_target.item >= static_cast<int>(source.items().size()) || (to == from && !m_move_target.copy)) {
            return;
        }
        group_window& target = m_groups[static_cast<std::size_t>(to)];
        group_window::item& it = source.items()[static_cast<std::size_t>(m_move_target.item)];
        if (m_move_target.copy) {
            group_window::item twin{.title = it.title, .command = it.command, .icon = {}, .position = {},
                                    .working_directory = it.working_directory, .shortcut = it.shortcut,
                                    .run_minimized = it.run_minimized, .icon_path = it.icon_path,
                                    .icon_index = it.icon_index};
            twin.icon = icon_for(it.command, twin.icon_path, twin.icon_index);
            target.add_item(*m_theme, std::move(twin));
        } else {
            // The item itself goes: its texture moves with it (the frame drawn so far keeps the same SDL texture)
            group_window::item moved = std::move(it);
            source.remove_item(m_move_target.item);
            target.add_item(*m_theme, std::move(moved));
        }
    }

    std::vector<nkx::sdlpp::texture> program_manager::icons_of(const std::string& path) const {
        std::vector<nkx::sdlpp::texture> out;
        const std::string file = path.substr(path.find_last_of("\\:") + 1);
        if (m_inst == nullptr || m_renderer == nullptr || file.empty()) {
            return out;
        }
        if (const auto module = m_inst->module(file)) {
            for (std::size_t i = 0; i < module->icon_count(); ++i) {
                if (auto picture = module->icon(i)) {
                    if (auto texture = look::to_texture(*m_renderer, *picture)) {
                        out.push_back(std::move(*texture));
                    }
                }
            }
        }
        return out;
    }

    void program_manager::load_icon_choices(const std::string& file) {
        for (auto& texture : m_icon_choices) {
            m_retired.push_back(std::move(texture)); // the list drew with them this frame
        }
        m_icon_choices = icons_of(file);
        m_icon_file = file;
        std::vector<const nkx::sdlpp::texture*> shown;
        for (const auto& texture : m_icon_choices) {
            shown.push_back(&texture);
        }
        m_change_icon->set_icons(102, std::move(shown));
        m_change_icon->set_text(100, file);
    }

    void program_manager::open_change_icon() {
        if (!m_change_icon) {
            return;
        }
        // The icon's file, else the program's (the command's file)
        std::string file = m_props_icon_chosen ? m_props_icon_path : std::string{};
        int index = m_props_icon_chosen ? m_props_icon_index : 0;
        if (file.empty() && m_props.mode == props_mode::edit_item) {
            const int g = group_by_number(m_props.group);
            if (g >= 0 && m_props.item >= 0) {
                const auto& it = m_groups[static_cast<std::size_t>(g)].items()[static_cast<std::size_t>(m_props.item)];
                file = it.icon_path;
                index = it.icon_index;
            }
        }
        if (file.empty()) {
            const std::string command = m_item_props->text(101);
            file = command.substr(0, command.find(' '));
        }
        load_icon_choices(file);
        if (m_icon_choices.empty()) {
            load_icon_choices("PROGMAN.EXE"); // a file without icons: Program Manager's own
            index = 0;
        }
        m_change_icon->selected(102) = std::min(index, static_cast<int>(m_icon_choices.size()) - 1);
        m_change_icon->open(*m_theme, owner_origin());
    }

    void program_manager::apply_change_icon() {
        ui::dialog_box& d = *m_change_icon;
        const std::string file = d.text(100);
        if (file != m_icon_file) {
            // Another file named: its icons first (OK again chooses)
            const std::vector<nkx::sdlpp::texture> found = icons_of(file);
            if (found.empty()) {
                show_message("Change Icon", m_exe->string(51).value_or("Cannot find any icons in this file."),
                             ui::icon_exclamation, ui::mb_buttons::ok);
                return;
            }
            load_icon_choices(file);
            d.selected(102) = 0;
            return;
        }
        const int chosen = d.selected(102);
        d.close();
        if (chosen < 0 || chosen >= static_cast<int>(m_icon_choices.size())) {
            return;
        }
        // The properties' icon: a texture of its own (the choices go)
        if (m_props_icon_chosen) {
            m_retired.push_back(std::move(m_props_icon));
        }
        std::vector<nkx::sdlpp::texture> again = icons_of(file);
        if (chosen < static_cast<int>(again.size())) {
            m_props_icon = std::move(again[static_cast<std::size_t>(chosen)]);
            m_props_icon_path = file;
            m_props_icon_index = chosen;
            m_props_icon_chosen = true;
            m_item_props->set_icon(125, &m_props_icon);
        }
        for (auto& texture : m_icon_choices) {
            m_retired.push_back(std::move(texture));
        }
        m_icon_choices.clear();
        m_change_icon->set_icons(102, {});
    }

    void program_manager::browse(browse_for what) {
        if (!m_browse) {
            return;
        }
        m_browse_for = what;
        const std::string filter = m_exe->string(what == browse_for::icon_file ? 130 : 129)
                                       .value_or("All Files (*.*)#*.*#");
        m_browse->open(*m_theme, m_exe->string(127).value_or("Browse"), filter, owner_origin());
    }

    void program_manager::program_dialogs(nkx::ui::context& ui) {
        if (m_move) {
            if (const auto pressed = m_move->run(ui, *m_theme)) {
                if (*pressed == ui::id_ok) {
                    apply_move();
                } else if (*pressed == ui::id_cancel) {
                    m_move->close();
                } else if (*pressed == help_button) {
                    show_message("Program Manager", "Help isn't in this playground yet.", ui::icon_asterisk,
                                 ui::mb_buttons::ok);
                }
            }
        }
        const auto not_yet = [&](const char* what) {
            show_message("Program Manager", std::string(what) + " isn't in this playground yet.",
                         ui::icon_asterisk, ui::mb_buttons::ok);
        };
        if (m_new) {
            if (const auto pressed = m_new->run(ui, *m_theme)) {
                if (*pressed == help_button) {
                    not_yet("Help");
                } else {
                    m_new->close();
                    if (*pressed == ui::id_ok && m_new->radio() == 116 && m_group_props) {
                        m_props = {.mode = props_mode::new_group, .group = 0, .item = -1};
                        m_group_props->set_text(100, "");
                        m_group_props->set_text(119, "");
                        m_group_props->open(*m_theme, owner_origin());
                    } else if (*pressed == ui::id_ok && !m_groups.empty() && m_item_props) {
                        edit_item(m_groups.back().number(), -1, "", "", "", "None", false, nullptr);
                    }
                }
            }
        }
        if (m_item_props) {
            if (const auto pressed = m_item_props->run(ui, *m_theme)) {
                if (*pressed == ui::id_ok) {
                    apply_item();
                } else if (*pressed == ui::id_cancel) {
                    m_item_props->close();
                } else if (*pressed == browse_button) {
                    browse(browse_for::item_command);
                } else if (*pressed == change_icon_button) {
                    open_change_icon();
                } else if (*pressed == help_button) {
                    not_yet("Help");
                }
            }
        }
        // Change Icon is Program Item Properties' child: built after it, on top of it
        if (m_change_icon) {
            if (const auto pressed = m_change_icon->run(ui, *m_theme)) {
                if (*pressed == ui::id_ok) {
                    apply_change_icon();
                } else if (*pressed == ui::id_cancel) {
                    m_change_icon->close();
                    for (auto& texture : m_icon_choices) {
                        m_retired.push_back(std::move(texture));
                    }
                    m_icon_choices.clear();
                    m_change_icon->set_icons(102, {});
                } else if (*pressed == browse_button) {
                    browse(browse_for::icon_file);
                } else if (*pressed == help_button) {
                    show_message("Program Manager", "Help isn't in this playground yet.", ui::icon_asterisk,
                                 ui::mb_buttons::ok);
                }
            }
        }
        if (m_group_props) {
            if (const auto pressed = m_group_props->run(ui, *m_theme)) {
                if (*pressed == ui::id_ok) {
                    apply_group();
                } else if (*pressed == ui::id_cancel) {
                    m_group_props->close();
                } else if (*pressed == help_button) {
                    not_yet("Help");
                }
            }
        }
        if (m_run) {
            if (const auto pressed = m_run->run(ui, *m_theme)) {
                if (*pressed == ui::id_ok) {
                    const std::string command = m_run->text(119);
                    m_run->close();
                    if (!command.empty() && !(m_launcher && m_launcher(command))) {
                        std::string file = command.substr(0, command.find(' '));
                        show_message("Program Manager",
                                     format1(m_exe->string(63).value_or("Cannot find file %s."), file),
                                     ui::icon_exclamation, ui::mb_buttons::ok);
                    }
                } else if (*pressed == ui::id_cancel) {
                    m_run->close();
                } else if (*pressed == browse_button) {
                    browse(browse_for::run_command);
                } else if (*pressed == help_button) {
                    not_yet("Help");
                }
            }
        }
        // Browse is the child of the dialog it was opened from: built after them all, on top
        if (m_browse) {
            if (const auto chosen = m_browse->run(ui, *m_theme); chosen && chosen->ok) {
                switch (m_browse_for) {
                    case browse_for::item_command: m_item_props->set_text(101, chosen->path); break;
                    case browse_for::run_command: m_run->set_text(119, chosen->path); break;
                    case browse_for::icon_file: m_change_icon->set_text(100, chosen->path); break;
                }
            }
        }
    }

    void program_manager::apply_item() {
        ui::dialog_box& d = *m_item_props;
        const std::string command = d.text(101);
        if (command.empty()) {
            return; // nothing to run: the dialog stays
        }
        const int index = group_by_number(m_props.group);
        d.close();
        if (index < 0) {
            return;
        }
        group_window& g = m_groups[static_cast<std::size_t>(index)];
        std::string title = d.text(100);
        if (title.empty()) {
            // The program's name: its file name without the extension, capitalized as Windows shows file names
            std::string file = command.substr(0, command.find(' '));
            file = file.substr(file.find_last_of("\\:") + 1);
            file = file.substr(0, file.find('.'));
            for (std::size_t i = 0; i < file.size(); ++i) {
                const auto ch = static_cast<unsigned char>(file[i]);
                file[i] = static_cast<char>(i == 0 ? std::toupper(ch) : std::tolower(ch));
            }
            title = file;
        }
        if (m_props.mode == props_mode::new_item) {
            group_window::item it{.title = title, .command = command, .icon = {}, .position = {},
                                  .working_directory = d.text(121), .shortcut = d.text(123),
                                  .run_minimized = d.checked(105), .icon_path = {}, .icon_index = 0};
            if (m_props_icon_chosen) {
                it.icon = std::move(m_props_icon);
                it.icon_path = m_props_icon_path;
                it.icon_index = m_props_icon_index;
                m_props_icon_chosen = false;
            } else {
                it.icon = icon_for(command, it.icon_path, it.icon_index);
            }
            g.add_item(*m_theme, std::move(it));
            return;
        }
        if (m_props.item < 0 || m_props.item >= static_cast<int>(g.items().size())) {
            return;
        }
        group_window::item& it = g.items()[static_cast<std::size_t>(m_props.item)];
        if (m_props_icon_chosen) {
            // The icon chosen (Change Icon); the old texture lives to the next frame (this frame's drawing uses it)
            m_retired.push_back(std::move(it.icon));
            it.icon = std::move(m_props_icon);
            it.icon_path = m_props_icon_path;
            it.icon_index = m_props_icon_index;
            m_props_icon_chosen = false;
        } else if (it.command != command) {
            // Another program: its icon
            m_retired.push_back(std::move(it.icon));
            it.icon = icon_for(command, it.icon_path, it.icon_index);
        }
        it.title = title;
        it.command = command;
        it.working_directory = d.text(121);
        it.shortcut = d.text(123);
        it.run_minimized = d.checked(105);
    }

    void program_manager::apply_group() {
        ui::dialog_box& d = *m_group_props;
        const std::string name = d.text(100);
        if (name.empty()) {
            return; // a group needs a name: the dialog stays
        }
        d.close();
        if (m_props.mode == props_mode::edit_group) {
            const int index = group_by_number(m_props.group);
            if (index >= 0) {
                m_groups[static_cast<std::size_t>(index)].rename(name);
            }
            return;
        }
        // A new group: cascaded from the top-left, two thirds of the client area, numbered after the others
        const irect c = client();
        const int step = m_metrics.bar + m_metrics.frame + 1;
        const int k = static_cast<int>(m_groups.size()) % 5;
        wm::placement place;
        place.normal = {k * step, k * step, c.w * 2 / 3, c.h * 2 / 3};
        group_window g = group_window::empty(name, place);
        g.set_number(m_next_number++); // (never one a deleted group had: the area keyed its state by it)
        g.set_file(d.text(119));
        // (while a group is maximized, the new one comes up maximized in its place: the area moves it along)
        sync_in(g);
        m_mdi.open(id_of(g));
        m_groups.push_back(std::move(g));
        sync_out();
    }

    void program_manager::dialogs(nkx::ui::context& ui) {
        // File's keys (not while a dialog is open): Del, Enter, Alt+Enter
        if (!any_dialog_open()) {
            if (nkx::ui::take_key(ui, "Del")) {
                confirm_delete();
            } else if (nkx::ui::take_key(ui, "F7")) {
                move_or_copy(false);
            } else if (nkx::ui::take_key(ui, "F8")) {
                move_or_copy(true);
            } else if (nkx::ui::take_key(ui, "Alt+Enter")) {
                properties();
            } else if (nkx::ui::take_key(ui, nkx::ui::key::enter)) {
                open_selected();
            }
        }
        program_dialogs(ui);
        if (m_message) {
            if (const auto pressed = m_message->run(ui, *m_theme); pressed) {
                // Yes: removed at the next update, before painting (this frame's drawing still uses the icons)
                if (*pressed != ui::id_yes) {
                    m_pending = pending::none;
                }
                m_message.reset();
            }
        }
        if (m_about) {
            if (const auto pressed = m_about->run(ui, *m_theme); pressed) {
                m_about->close(); // OK, or Cancel by Escape or Close
            }
        }
        if (m_exit) {
            if (const auto pressed = m_exit->run(ui, *m_theme); pressed) {
                m_exit->close();
                m_quit = *pressed == ui::id_ok;
            }
        }
    }

    void program_manager::add_icon(wm::desktop& d) const {
        if (m_place.state == wm::show::minimized) {
            d.add({.id = "progman", .title = "Program Manager", .image = &m_app_icon});
        }
    }

    void program_manager::icon_events(const wm::desktop& d) {
        m_desktop_icon = d.rect_of("progman");
        const wm::desktop::events e = d.events_of("progman");
        if (e.restore) {
            m_place.state = wm::show::normal;
        } else if (e.clicked && m_ui != nullptr) {
            nkx::ui::open_menu(*m_ui, icon_title(-1)); // a click opens its system menu
        }
    }

    std::vector<res::menu_item> program_manager::system_menu(int owner) const {
        std::vector<res::menu_item> items = owner < 0 ? m_system_menu : m_child_system_menu;
        const wm::show s = owner < 0 ? m_place.state : m_groups[static_cast<std::size_t>(owner)].place().state;
        for (res::menu_item& item : items) {
            switch (item.id) {
                case sc::restore: item.grayed = s == wm::show::normal; break;
                case sc::move: item.grayed = s == wm::show::maximized; break;
                case sc::size: item.grayed = s != wm::show::normal; break;
                case sc::minimize: item.grayed = s == wm::show::minimized; break;
                case sc::maximize: item.grayed = s == wm::show::maximized; break;
                case sc::close: item.grayed = owner >= 0; break; // groups aren't closed
                default: break;
            }
        }
        return items;
    }

    std::vector<res::menu_item> program_manager::bar_menu(std::size_t index) const {
        std::vector<res::menu_item> items = m_menu[index].children;
        const group_window* active = m_groups.empty() ? nullptr : &m_groups.back();
        const bool item_selected = active != nullptr && active->place().state != wm::show::minimized &&
                                   active->selected() >= 0;
        bool window_menu = false;
        for (res::menu_item& item : items) {
            switch (item.id) {
                case pm::move: case pm::copy: item.grayed = !item_selected; break;
                case pm::auto_arrange: item.checked = m_auto_arrange; break;
                case pm::minimize_on_use: item.checked = m_minimize_on_use; break;
                case pm::save_settings: item.checked = m_save_settings; break;
                case pm::cascade: window_menu = true; break;
                default: break;
            }
        }
        if (window_menu && !m_groups.empty()) {
            // MDI lists the windows after a separator, numbered in creation order, the active one checked
            res::menu_item separator;
            separator.separator = true;
            items.push_back(std::move(separator));
            std::vector<const group_window*> listed;
            for (const auto& g : m_groups) {
                listed.push_back(&g);
            }
            std::ranges::sort(listed, {}, &group_window::number);
            for (const group_window* g : listed) {
                res::menu_item entry;
                entry.text = "&" + std::to_string(g->number()) + " " + g->name();
                entry.id = static_cast<std::uint16_t>(pm::first_window + g->number());
                entry.checked = g == active;
                items.push_back(std::move(entry));
            }
        }
        return items;
    }

    std::string program_manager::box_title(int owner) const {
        return owner < 0 ? std::string("progman.box")
                         : "group." + std::to_string(m_groups[static_cast<std::size_t>(owner)].number()) + ".box";
    }

    std::string program_manager::icon_title(int owner) const {
        return owner < 0 ? std::string("progman.icon")
                         : "group." + std::to_string(m_groups[static_cast<std::size_t>(owner)].number()) + ".icon";
    }

    void program_manager::declare_menus(nkx::ui::context& ui, bool in_window) {
        // Commands run after every menu is declared: they reorder and reshape the groups (so each names its group by
        // its number, not its place: -1 is Program Manager)
        std::vector<std::pair<std::uint16_t, int>> chosen;
        const auto number_of = [&](int owner) {
            return owner < 0 ? -1 : m_groups[static_cast<std::size_t>(owner)].number();
        };
        const auto items = [&](const std::vector<res::menu_item>& list, int owner) {
            for (const res::menu_item& it : list) {
                if (it.separator) {
                    nkx::ui::menu_separator(ui);
                } else if (nkx::ui::menu_item(ui, it.text, {.disabled = it.grayed, .checked = it.checked, .radio = false})) {
                    chosen.emplace_back(it.id, number_of(owner));
                }
            }
        };
        // An icon's menu opens on a click (open_menu), not a press: a press drags the icon
        const auto icon_menu = [&](int owner, irect icon) {
            nkx_ui_menu_at(ui, icon_title(owner), icon,
                           {.below = nkx::point(icon.x - icon_inset,
                                             icon.bottom() + icon_inset),
                            .above_y = static_cast<float>(icon.y - icon_inset),
                            .opens_on_press = false,
                            .system_box = owner >= 0}) { // (a group's: Alt+- opens it)
                items(system_menu(owner), owner);
            }
            if (nkx::ui::menu_double_clicked(ui, icon_title(owner))) {
                chosen.emplace_back(sc::restore, number_of(owner));
            }
        };

        if (m_place.state == wm::show::minimized) {
            if (!in_window) {
                icon_menu(-1, m_desktop_icon);
            }
        } else if (in_window) {
            // Program Manager's titles switch along: its system menu box, a maximized group's, the menu bar
            const wm::frame_layout l = layout();
            const auto bar_title = [&](const std::string& title, irect hot, float below_y, bool system, const auto& body) {
                nkx_ui_menu_at(ui, title, hot,
                               {.group = "progman",
                                .below = nk_vec2(static_cast<float>(hot.x), below_y),
                                .above_y = static_cast<float>(hot.y),
                                .opens_on_press = true,
                                .system_box = system}) {
                    body();
                }
            };
            bar_title(box_title(-1), l.sysmenu, static_cast<float>(l.caption.bottom()), true, [&] { items(system_menu(-1), -1); });
            if (nkx::ui::menu_double_clicked(ui, box_title(-1), "progman")) {
                chosen.emplace_back(sc::close, -1);
            }
            // A maximized group's system menu: its box in the bar (the area lays it out), the bar's group
            const int max = maximized_child();
            if (max >= 0) {
                const nkx::id gid = id_of(m_groups[static_cast<std::size_t>(max)]);
                if (const nkx::rect box = m_mdi.system_box(gid); box.w > 0) {
                    const nkx::ui::child_scope scope(ui, m_mdi, gid);
                    bar_title(box_title(max), box.to<irect>(), static_cast<float>(l.menu_bar.bottom()), true,
                              [&] { items(system_menu(max), max); });
                }
            }
            // The menu bar: the toolkit's, laid out and drawn by Windows 3.1's menu painter; a maximized group's
            // system menu box comes first
            nkx_ui_menubar(ui, nkx::ui::mdi_menubar(m_mdi, {.bounds = irect{l.menu_bar.x, l.menu_bar.y, l.menu_bar.w,
                                                                            l.menu_bar.h + 1},
                                                           .group = "progman"})) {
                for (std::size_t i = 0; i < m_menu.size(); ++i) {
                    nkx_ui_menu(ui, m_menu[i].text) {
                        items(bar_menu(i), -1);
                    }
                }
            }
            // The groups' system menus (USER's), each the group's: a press on a group's box activates it and opens
            // its menu; an icon's opens on a click (the area reports it), a double click restores it
            for (std::size_t i = 0; i < m_groups.size(); ++i) {
                const group_window& g = m_groups[i];
                const nkx::id gid = id_of(g);
                const nkx::rect box = m_mdi.system_box(gid);
                if (box.w <= 0) {
                    continue; // (not laid out yet)
                }
                const int owner = static_cast<int>(i);
                const nkx::ui::child_scope scope(ui, m_mdi, gid);
                if (g.place().state == wm::show::normal) {
                    // (below the caption: the box's bottom)
                    nkx_ui_menu_at(ui, box_title(owner), box,
                                   {.below = nkx::point(box.x, box.y + box.h), .above_y = box.y,
                                    .system_box = true}) {
                        items(system_menu(owner), owner);
                    }
                } else if (g.place().state == wm::show::minimized) {
                    icon_menu(owner, box.to<irect>());
                    if (m_mdi.window(gid).icon_clicked) {
                        nkx::ui::open_menu(ui, icon_title(owner));
                    }
                }
            }
        }
        for (const auto& [id, number] : chosen) {
            const int owner = number < 0 ? -1 : group_by_number(number);
            if (number < 0 || owner >= 0) {
                command(id, owner);
            }
        }
    }

    int program_manager::group_by_number(int number) const {
        for (std::size_t i = 0; i < m_groups.size(); ++i) {
            if (m_groups[i].number() == number) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void program_manager::next_child() {
        // MDI's Next: the active window goes to the back; a maximized one hands its state on (the area's rule)
        m_mdi.next();
        sync_out();
    }

    void program_manager::command(std::uint16_t id, int owner) {
        const bool own = owner < 0;
        switch (id) {
            case sc::restore:
                if (own) {
                    m_place.state = wm::show::normal;
                } else {
                    restore_child(owner);
                }
                return;
            case sc::minimize:
                if (own) {
                    m_place.state = wm::show::minimized;
                } else {
                    minimize_child(owner);
                }
                return;
            case sc::maximize:
                if (own) {
                    m_place.state = wm::show::maximized;
                } else {
                    maximize_child(owner);
                }
                return;
            case sc::move:
            case sc::size:
                if (own && m_ui != nullptr) {
                    if (id == sc::size) {
                        nkx::ui::begin_keyboard_size(*m_ui, window_name);
                    } else {
                        nkx::ui::begin_keyboard_move(*m_ui, window_name);
                    }
                } else if (m_ui != nullptr) {
                    const nkx::id child = id_of(m_groups[static_cast<std::size_t>(owner)]);
                    if (id == sc::size) {
                        nkx::ui::begin_keyboard_size(*m_ui, m_mdi, child);
                    } else {
                        nkx::ui::begin_keyboard_move(*m_ui, m_mdi, child);
                    }
                }
                return;
            case sc::next_window: next_child(); return;
            case sc::close:
                if (own && m_exit) {
                    m_exit->open(*m_theme);
                }
                return;
            case pm::exit_windows:
                if (m_exit) {
                    m_exit->open(*m_theme);
                }
                return;
            case pm::about:
                if (m_about) {
                    m_about->open(*m_theme);
                }
                return;
            case pm::del: confirm_delete(); return;
            case pm::new_object: new_object(); return;
            case pm::move: move_or_copy(false); return;
            case pm::copy: move_or_copy(true); return;
            case pm::open: open_selected(); return;
            case pm::properties: properties(); return;
            case pm::run:
                if (m_run) {
                    m_run->set_text(119, "");
                    m_run->checked(105) = false;
                    m_run->open(*m_theme, owner_origin());
                }
                return;
            // (the area lays them out when it is next built)
            case pm::cascade: m_mdi.cascade(); return;
            case pm::tile: m_mdi.tile(); return;
            case pm::arrange_icons: m_mdi.arrange_icons(); return;
            case pm::auto_arrange: m_auto_arrange = !m_auto_arrange; return;
            case pm::minimize_on_use: m_minimize_on_use = !m_minimize_on_use; return;
            case pm::save_settings: m_save_settings = !m_save_settings; return;
            default: break;
        }
        if (id > pm::first_window && id <= pm::first_window + 9) {
            const int index = group_by_number(id - pm::first_window);
            if (index >= 0) {
                if (m_groups[static_cast<std::size_t>(index)].place().state == wm::show::minimized) {
                    restore_child(index);
                } else {
                    activate(index);
                }
            }
            return;
        }
        // The rest isn't in this playground
        SDL_Log("menu command %u (owner %d): not available yet", static_cast<unsigned>(id), owner);
    }

    // --------------------------------------------------------------------------------------------------- frame

    void program_manager::update(nkx::ui::context& ui) {
        m_ui = &ui;
        m_retired.clear(); // last frame drew with them; this one won't
        // A confirmed deletion (its textures go now, before anything is drawn with them)
        if (m_pending != pending::none && !m_message) {
            const int index = group_by_number(m_pending_group);
            if (index >= 0 && m_pending == pending::delete_item) {
                m_groups[static_cast<std::size_t>(index)].remove_item(m_pending_item);
            } else if (index >= 0 && m_pending == pending::delete_group) {
                m_mdi.forget(id_of(m_groups[static_cast<std::size_t>(index)]));
                m_groups.erase(m_groups.begin() + index);
            }
            m_pending = pending::none;
        }
    }

    // -------------------------------------------------------------------------------------------------- groups

    void program_manager::group_client(nkx::ui::context& ui, int index) {
        // The client area: its items (the toolkit's icon view, laid out at the client area), the mouse as the area
        // gives it to this group (none where another group covers it, all of it while a press it took is held)
        group_window& g = m_groups[static_cast<std::size_t>(index)];
        const look::theme& t = *m_theme;
        const nkx::ui::widget_painter& painter = m_engine->widget_painter();
        const irect client = nkx::content_region(ui).to<irect>();
        g.layout(t, painter, client);
        const auto in = nkx::input(ui);
        const struct nk_vec2 mouse = in.mouse_position();
        if (m_scroll_group == g.number()) {
            // A held scroll bar: a modal coming up cancels it (the thumb keeps its place), as Windows does
            if (nkx::ui::blocked_by_modal(ui, window_name)) {
                g.cancel_scroll();
                m_scroll_group = 0;
            } else if (!g.scroll(mouse, false, in.mouse_down(nkx::mouse_button::left))) {
                m_scroll_group = 0;
            }
        } else if (client.contains(mouse) && !nkx::ui::covered(ui, window_name, mouse)) {
            if (const struct nk_vec2 w = in.wheel(); w.x != 0 || w.y != 0) {
                if (w.y != 0) {
                    g.wheel(w.y, in.key_down(nkx::input_key::shift));
                }
                if (w.x != 0) {
                    g.wheel(-w.x, true); // right is positive: scroll toward the end
                }
            }
            const bool double_click = in.mouse_pressed(nkx::mouse_button::double_click);
            if (double_click || in.mouse_pressed(nkx::mouse_button::left)) {
                if (g.on_scrollbar(mouse)) {
                    g.scroll(mouse, true, true);
                    m_scroll_group = g.number();
                } else if (const int item = g.item_at(mouse); item >= 0) {
                    g.select(item);
                    if (double_click) {
                        launch(index, item);
                    }
                }
            }
        }
        g.layout(t, painter, client);
        g.paint_client(nkx::canvas(ui.ref()), t, painter, m_engine->scrollbar_painter(), m_mdi.active() == id_of(g));
    }

    void program_manager::build_groups(nkx::ui::context& ui) {
        // The workspace at the client area, the groups back to front; a maximized group's system menu box and
        // restore button go in the menu bar (the window look draws them), its system menu joins the bar's titles
        const look::theme& t = *m_theme;
        const wm::frame_layout l = layout();
        const int f = m_metrics.frame;
        nkx_ui_mdi(ui, "groups", m_mdi,
                   {.bounds = nkx::rect(l.client.x, l.client.y, l.client.w, l.client.h),
                    .background = t.color(sys_color::app_workspace),
                    .menu_bar = nkx::rect(l.menu_bar.x, l.menu_bar.y, l.menu_bar.w, l.menu_bar.h),
                    .menu_group = "progman"}) {
            const std::vector<nkx::id> order(m_mdi.order().begin(), m_mdi.order().end());
            for (const nkx::id child : order) {
                const int index = index_of(child);
                if (index < 0) {
                    continue;
                }
                const group_window& g = m_groups[static_cast<std::size_t>(index)];
                const bool maximized = m_mdi.window(child).show == nkx::ui::show_state::maximized;
                nkx_ui_child(ui, child,
                             {.title = g.name(),
                              .buttons = nkx::ui::caption_buttons::minimize | nkx::ui::caption_buttons::maximize,
                              .system_box = true,
                              .icon = m_group_icon.image(),
                              .own_system_menu = true, // USER's #2 (declare_menus)
                              .system_menu_open = maximized ? nkx::ui::is_menu_lit(ui, box_title(index), "progman")
                                                            : nkx::ui::is_menu_open(ui, box_title(index)),
                              .sizable = true,
                              .min_size = nkx::size(3 * m_metrics.button + m_metrics.box + 2 * f, m_metrics.bar + 2 * f + 1),
                              .minimize = nkx::ui::on_minimize::icon,
                              .move = nkx::ui::move_mode::outline,
                              .keep_visible = 0,
                              .padding = nkx::size(0, 0)}) {
                    group_client(ui, index);
                }
            }
        }
        sync_out();
    }

    void program_manager::build_window(nkx::ui::context& ui) {
        // Its placement is the window's state (its .INI's), shown through the toolkit's framed window
        m_window.bounds = m_place.normal;
        m_window.show = m_place.state == wm::show::minimized   ? nkx::ui::show_state::minimized
                        : m_place.state == wm::show::maximized ? nkx::ui::show_state::maximized
                                                               : nkx::ui::show_state::normal;
        const int f = m_metrics.frame;
        const std::string caption = nkx::ui::mdi_title(m_mdi, "Program Manager");
        const nkx::ui::window_options options{
            .title = caption,
            .kind = nkx::ui::frame_kind::window,
            .buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::minimize | nkx::ui::caption_buttons::maximize,
            .system_box = true,
            .own_system_menu = true, // USER's, in the menu bar's group (declare_menus)
            .system_menu_open = nkx::ui::is_menu_lit(ui, box_title(-1), "progman"),
            .movable = true,
            .sizable = true,
            .min_size = nkx::size(3 * m_metrics.button + m_metrics.box + 2 * f,
                                m_metrics.bar + 2 * f + 1),
            .minimize = nkx::ui::on_minimize::report, // an icon on the desktop (wm::desktop)
            .move = nkx::ui::move_mode::outline,
            .keep_visible = 0,
            .maximize_area = nkx::rect(-f, -f,
                                     look::screen_width + 2 * f,
                                     look::screen_height + 2 * f),
        };
        const auto take_place = [&] {
            m_place.normal = {static_cast<int>(m_window.bounds.x), static_cast<int>(m_window.bounds.y),
                              static_cast<int>(m_window.bounds.w), static_cast<int>(m_window.bounds.h)};
            if (m_window.show == nkx::ui::show_state::maximized) {
                m_place.state = wm::show::maximized;
            } else if (m_window.show == nkx::ui::show_state::normal) {
                m_place.state = wm::show::normal;
            }
        };
        nkx_ui_window(ui, window_name, m_window, options) {
            take_place(); // (where its frame put it this frame: the menu bar and the groups go there too)
            // The menu bar first (a maximized group's controls are drawn over it), then the groups
            declare_menus(ui, true); // the menu bar is drawn in the window; its titles switch along with the boxes
            build_groups(ui);
        }
        take_place();
        if (m_window.minimize_requested) {
            m_place.state = wm::show::minimized;
        }
        if (m_window.closed && m_exit) {
            m_exit->open(*m_theme); // Close (Alt+F4) is Exit Windows
        }
    }
}
