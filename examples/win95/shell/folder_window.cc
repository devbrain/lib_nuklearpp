/**
 * @file folder_window.cc
 * @brief Folder windows
 */

#include "shell/folder_window.hh"

#include "shell/desktop.hh"

#include <nuklearpp/input.hh>

#include <algorithm>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr std::uint16_t frame_menu = 263;     // SHDOCVW.DLL's folder frame menu
        constexpr std::uint16_t about_command = 41218; // its Help > About
        constexpr std::uint16_t close_command = 40993; // its File > Close
        constexpr int title_pad = 6;                  // a menu bar title's text from its sides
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
                    nkx_ui_submenu(ui, it.text, {.grayed = it.grayed}) {
                        build_items(ui, it.children, chosen);
                    }
                } else if (nkx::ui::menu_item(ui, it.text, {.grayed = it.grayed, .checked = it.checked})) {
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

    bool folder_window::objects_view(nkx::ui::context& ui, const look::theme& t, irect view) {
        const nkx::canvas c(ui.ref());
        look::fill(c, view, t.color(sys_color::window));
        look::draw_edge(c, t, view, look::edge::sunken);
        irect inner = view.inset(2);
        const res::appearance& a = t.appearance();
        const nkx::sdlpp::font& font = t.font();
        const int fh = static_cast<int>(font.native().height);
        if (m_lines.size() != m_objects.size()) {
            m_lines.clear();
            for (const folder_object& o : m_objects) {
                m_lines.push_back(wrap_title(font, o.name, a.icon_spacing - 4));
            }
        }
        // The rows the icons take; more than the view shows: a scroll bar along its right
        int columns = std::max(1, inner.w / a.icon_spacing);
        const auto content_h = [&](int cols) {
            const int rows = (static_cast<int>(m_objects.size()) + cols - 1) / cols;
            return rows * a.icon_vertical_spacing;
        };
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        int scroll = 0;
        if (content_h(columns) > inner.h) {
            const irect bar{inner.right() - look::scrollbar_look::thickness, inner.y, look::scrollbar_look::thickness, inner.h};
            inner.w -= look::scrollbar_look::thickness;
            columns = std::max(1, inner.w / a.icon_spacing);
            m_bar.set_range(0, content_h(columns) - inner.h, inner.h, fh + 3);
            const bool on_top = !nkx::ui::covered(ui, m_name, p);
            (void)m_bar.update(bar.nk(), look::scroll_metrics, p, on_top && in.pressed(nkx::mouse_button::left),
                               in.down(nkx::mouse_button::left));
            if (on_top && inner.contains(p)) {
                m_bar.set_position(m_bar.position() - static_cast<int>(in.wheel().y * 3 * static_cast<float>(fh)));
            }
            nkx::ui::paint_scrollbar(ui, c, m_bar, bar.nk());
            scroll = m_bar.position();
        } else {
            m_bar.set_range(0, 0, 1, 1);
        }
        const auto clip = c.clip(inner.nk());
        const auto icon_at = [&](std::size_t i) {
            const int col = static_cast<int>(i) % columns, row = static_cast<int>(i) / columns;
            return irect{inner.x + col * a.icon_spacing + (a.icon_spacing - icon_size) / 2,
                         inner.y + row * a.icon_vertical_spacing + 2 - scroll, icon_size, icon_size};
        };
        const auto title_at = [&](std::size_t i) {
            const irect icon = icon_at(i);
            int w = 0;
            for (const std::string& line : m_lines[i]) {
                w = std::max(w, look::text_width(font, line));
            }
            w += 6;
            return irect{icon.x + icon.w / 2 - w / 2, icon.bottom() + 4, w, fh * static_cast<int>(m_lines[i].size())};
        };

        // The mouse: a press selects (on the bare view, nothing); a double click opens
        bool opened = false;
        const bool press = in.pressed(nkx::mouse_button::left);
        const bool twice = in.pressed(nkx::mouse_button::double_click);
        if ((press || twice) && inner.contains(p) && !nkx::ui::covered(ui, m_name, p)) {
            m_selected.reset();
            for (std::size_t i = 0; i < m_objects.size(); ++i) {
                if (icon_at(i).contains(p) || title_at(i).contains(p)) {
                    m_selected = i;
                    opened = twice;
                }
            }
        }

        const bool active = nkx::ui::is_active(ui, m_name);
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            const folder_object& o = m_objects[i];
            const bool selected = m_selected == i;
            const irect icon = icon_at(i);
            c.image(icon.nk(), (selected && active ? t.selected_icon(o.icon, icon_size) : t.icon(o.icon, icon_size)).image());
            if (o.shortcut) {
                c.image(icon.nk(), t.shortcut_arrow(icon_size).image());
            }
            const irect title = title_at(i);
            if (selected) {
                look::fill(c, title, t.color(active ? sys_color::highlight : sys_color::button_face));
            }
            int y = title.y;
            for (const std::string& line : m_lines[i]) {
                const int w = look::text_width(font, line);
                c.text({.font = &font.native()},
                       nk_rect(static_cast<float>(icon.x + icon.w / 2 - w / 2), static_cast<float>(y),
                               static_cast<float>(w + 1), static_cast<float>(fh)),
                       t.color(selected && active ? sys_color::highlight_text : sys_color::window_text), line);
                y += fh;
            }
            if (selected && active) {
                look::focus_rect(c, title, look::inverse_of(t.color(sys_color::highlight)));
            }
        }
        return opened;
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

            // The menu bar: SHDOCVW's folder frame menu
            const irect bar{client.x, client.y, client.w, bar_h};
            look::fill(c, bar, t.color(sys_color::menu));
            std::optional<std::uint16_t> chosen;
            {
                {
                    int x = bar.x + 1;
                    const std::string group = m_name + ".menu";
                    for (const auto& title : m_menu) {
                        const int w = look::text_width(font, title.text) + 2 * title_pad;
                        const irect hot{x, bar.y, w, bar_h - 1};
                        x += w;
                        const bool lit = nkx::ui::is_menu_lit(ui, title.text, group);
                        if (lit) {
                            look::fill(c, hot, t.color(sys_color::highlight));
                        }
                        look::text(c, font, title.text, hot.x + title_pad, hot.y + (hot.h - fh) / 2,
                                   t.color(lit ? sys_color::highlight_text : sys_color::menu_text));
                        nkx_ui_menu_at(ui, title.text, hot.nk(),
                                       {.group = group,
                                        .below = nk_vec2(static_cast<float>(hot.x), static_cast<float>(bar.bottom())),
                                        .above_y = static_cast<float>(hot.y)}) {
                            build_items(ui, title.children, chosen);
                        }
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
            if (objects_view(ui, t, view) && m_selected) {
                const folder_object& o = m_objects[*m_selected];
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
