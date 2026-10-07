/**
 * @file folder_window.cc
 * @brief Folder windows
 */

#include "shell/folder_window.hh"

#include <nuklearpp/input.hh>

#include <algorithm>
#include <array>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr std::uint16_t frame_menu = 263;     // SHDOCVW.DLL's folder frame menu
        constexpr std::uint16_t about_command = 41218; // its Help > About
        constexpr std::uint16_t close_command = 40993; // its File > Close
        constexpr int status_h = 20;
        constexpr int icon_size = 32;

        /// `format` ("Диск 3,5 (%1!c!:)") with the drive letter
        [[nodiscard]] std::string drive_name(std::string format, char letter) {
            if (const std::size_t at = format.find("%1!c!"); at != std::string::npos) {
                format.replace(at, 5, std::string(1, letter));
            }
            return format;
        }

        /// A menu template's items, recursively; the command chosen, if any
        void build_items(nkx::ui::context& ui, const std::vector<wincommon::res::menu_item>& items,
                         std::optional<std::uint16_t>& chosen) {
            for (const auto& it : items) {
                if (it.separator) {
                    nkx::ui::menu_separator(ui);
                } else if (it.popup) {
                    nkx_ui_submenu(ui, it.text, {.disabled = it.grayed}) {
                        build_items(ui, it.children, chosen);
                    }
                } else if (nkx::ui::menu_item(ui, it.text, {.disabled = it.grayed, .checked = it.checked})) {
                    chosen = it.id;
                }
            }
        }
    }

    folder_window::folder_window(std::string name, std::string title, res::icon_ref icon,
                                 std::vector<folder_object> objects)
        : m_name(std::move(name)),
          m_title(std::move(title)),
          m_icon(std::move(icon)),
          m_objects(std::move(objects)) {
        m_state.bounds = nk_rect(60, 40, 420, 300);
    }

    folder_window folder_window::my_computer(const res::installation& inst, std::string name) {
        const auto shell32 = inst.module("SHELL32.DLL");
        const auto text = [&](std::uint16_t id, std::string fallback) {
            return shell32 ? shell32->string(id).value_or(fallback) : fallback;
        };
        const res::class_info info = res::clsid_info(inst, "{20D04FE0-3AEA-1069-A2D8-08002B30309D}");
        std::vector<folder_object> objects;
        objects.push_back({.name = drive_name(text(9220, "3.5 Floppy (%1!c!:)"), 'A'),
                           .icon = res::shell32_icon(inst, 6), .shortcut = false, .path = {}});
        objects.push_back({.name = "(C:)", .icon = res::shell32_icon(inst, 8), .shortcut = false,
                           .path = inst.drive_root()});
        objects.push_back({.name = text(4161, "Control Panel"), .icon = res::shell32_icon(inst, res::shell_icon::control_panel),
                           .shortcut = false, .path = {}});
        objects.push_back({.name = text(9301, "Printers"), .icon = res::shell32_icon(inst, res::shell_icon::printers),
                           .shortcut = false, .path = {}});
        return folder_window(std::move(name), text(9216, "My Computer"),
                             info.icon.value_or(res::shell32_icon(inst, res::shell_icon::my_computer)), std::move(objects));
    }

    folder_window folder_window::directory(const res::installation& inst, std::string name,
                                           const std::filesystem::path& dir) {
        // Extensions of registered types are hidden (Explorer\\Advanced HideFileExt)
        const bool hide = inst.user().dword("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
                                            "HideFileExt").value_or(1) != 0;
        std::vector<folder_object> objects;
        for (const res::menu_entry& e : res::read_folder(dir, inst.codepage(), false)) {
            const std::string ext = res::fold_case(e.file.extension().string());
            std::string shown = e.name;
            const bool shortcut = !e.folder && res::is_shortcut_type(inst, ext);
            if (!e.folder && !ext.empty() && (shortcut || (hide && inst.system().has_key("Software\\Classes\\" + ext)))) {
                shown = e.file.stem().string();
            }
            objects.push_back({.name = shown, .icon = res::entry_icon(inst, e), .shortcut = shortcut, .path = e.file});
        }
        const bool root = dir == inst.drive_root();
        folder_window w(std::move(name), root ? "(C:)" : dir.filename().string(),
                        root ? res::shell32_icon(inst, 8) : res::shell32_icon(inst, res::shell_icon::folder),
                        std::move(objects));
        w.m_path = dir;
        return w;
    }

    std::optional<std::size_t> folder_window::objects_view(nkx::ui::context& ui, const look::theme& t, irect view) {
        // White in a sunken edge; the objects in rows from the top left, IconSpacing x IconVerticalSpacing apart, a
        // scroll bar at the right when they don't fit: the toolkit's icon view, painted by look::widget_look
        const nkx::canvas c(ui.ref());
        look::fill(c, view, t.color(sys_color::window));
        look::draw_edge(c, t, view, look::edge::sunken);
        const res::appearance& a = t.appearance();
        std::vector<std::array<struct nk_image, 3>> images; // the icons, plain and selected, and the arrow
        images.reserve(m_objects.size());
        std::vector<nkx::ui::icon_item> items;
        items.reserve(m_objects.size());
        for (const folder_object& o : m_objects) {
            images.push_back({t.icon(o.icon, icon_size).image(), t.selected_icon(o.icon, icon_size).image(),
                              t.shortcut_arrow(icon_size).image()});
            items.push_back({.title = o.name,
                             .icon = &images.back()[0],
                             .selected_icon = &images.back()[1],
                             .overlay = o.shortcut ? &images.back()[2] : nullptr,
                             .position = {}});
        }
        // The view is the window's only control: it has the keyboard while the window is active
        const std::string name = m_name + ".icons";
        if (nkx::ui::is_active(ui, m_name)) {
            nkx::ui::set_focus(ui, nkx::ui::focus_id(ui, name));
        }
        const int fh = static_cast<int>(t.font().native().height);
        const nkx::ui::icon_view_events ev = nkx::ui::icon_view(
            ui, name, m_view, items, view.inset(2).nk(),
            {.arrangement = nkx::ui::icon_arrangement::rows,
             .cell = nk_vec2(static_cast<float>(a.icon_spacing), static_cast<float>(a.icon_vertical_spacing)),
             .icon_size = icon_size,
             .title_gap = 4,
             .scroll_line = static_cast<float>(fh + 3)});
        return ev.activated >= 0 ? std::optional(static_cast<std::size_t>(ev.activated)) : std::nullopt;
    }

    folder_events folder_window::build(nkx::ui::context& ui, const look::theme& t, const res::installation& inst) {
        folder_events ev;
        nk_context* ctx = ui.native();
        if (m_state.show != nkx::ui::show_state::hidden) {
            m_shown_as = m_state.show;
        }
        const struct nk_image icon = t.icon(m_icon, 16).image();
        const struct nk_rect work = nk_rect(0, 0, static_cast<float>(t.screen_width()),
                                            static_cast<float>(t.appearance().taskbar_y));
        nkx_ui_window(ui, m_name, m_state,
                      {.title = m_title,
                       .kind = nkx::ui::frame_kind::window,
                       .buttons = nkx::ui::caption::close | nkx::ui::caption::minimize | nkx::ui::caption::maximize,
                       .system_box = true,
                       .icon = icon,
                       .sizable = true,
                       .min_size = nk_vec2(160, 100),
                       .minimize = nkx::ui::on_minimize::hide,
                       .move = nkx::ui::move_mode::outline,
                       .maximize_area = work}) {
            const struct nk_rect region = nk_window_get_content_region(ctx);
            const irect client = irect::of(region);
            const nkx::canvas c(ui.ref());
            const nkx::sdlpp::font& font = t.font();
            const int fh = static_cast<int>(font.native().height);
            const int bar_h = t.appearance().menu_height + 1;

            if (!m_resources_read) {
                m_resources_read = true;
                if (auto shdocvw = inst.module("SHDOCVW.DLL")) {
                    if (auto menu = shdocvw->menu(frame_menu)) {
                        m_menu = std::move(*menu);
                    }
                }
                if (auto shell32 = inst.module("SHELL32.DLL")) {
                    m_count_format = shell32->string(6467).value_or(m_count_format);
                }
            }

            // The menu bar: SHDOCVW's folder frame menu, as the toolkit's menu bar (laid out by Windows 95's painter)
            const irect bar{client.x, client.y, client.w, bar_h};
            std::optional<std::uint16_t> chosen;
            nkx_ui_menubar(ui, {.bounds = bar.nk(), .group = m_name + ".menu"}) {
                for (const auto& title : m_menu) {
                    nkx_ui_menu(ui, title.text) {
                        build_items(ui, title.children, chosen);
                    }
                }
            }
            if (chosen == about_command) {
                ev.about = true;
            }
            if (chosen == close_command) {
                ev.closed = true;
            }

            // The objects, and the status bar under them
            const irect status{client.x, client.bottom() - status_h, client.w, status_h};
            const irect view{client.x, bar.bottom(), client.w, status.y - bar.bottom()};
            if (const auto opened = objects_view(ui, t, view)) {
                const folder_object& o = m_objects[*opened];
                std::error_code ec;
                if (o.path && std::filesystem::is_directory(*o.path, ec)) {
                    ev.open = *o.path;
                }
            }
            const irect pane{status.x + 2, status.y + 2, status.w - 4, status.h - 2};
            look::thin_sunken(c, t, pane);
            std::string count = m_count_format;
            if (const std::size_t at = count.find("%s"); at != std::string::npos) {
                count.replace(at, 2, std::to_string(m_objects.size()));
            }
            look::text(c, font, count, pane.x + 3, pane.y + (pane.h - fh) / 2, t.color(sys_color::button_text));
            nk_layout_space_begin(ctx, NK_STATIC, region.h, 0);
            nk_layout_space_end(ctx);
        }
        ev.closed = ev.closed || m_state.closed;
        return ev;
    }
}
