/**
 * @file program_manager.cc
 * @brief Program Manager's window manager
 */

#include "progman/program_manager.hh"

#include <sdlpp/core/sdl.hh> // SDL_Log

#include <algorithm>
#include <sstream>

namespace win311::progman {
    using res::sys_color;

    namespace {
        constexpr int icon_size = 32;
        constexpr std::size_t group_icon_index = 7; ///< in PROGMAN.EXE: a window with small icons
        constexpr std::size_t app_icon_index = 0;   ///< Program Manager's own
        constexpr int icon_inset = 2;               ///< from a minimized window's icon position to its icon
        // USER draws a minimized window's title 2 pixels under the icon, centered on its middle column (15 of 32)
        constexpr int min_title_gap = 2;
        constexpr int min_title_center = 15;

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
    program_manager::create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer) {
        auto pm = std::make_unique<program_manager>();
        pm->m_theme = &t;
        pm->m_metrics = wm::metrics::from(t.settings().border_width);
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
            pm->m_groups.push_back(std::move(*window));
        }
        for (auto& g : pm->m_groups) {
            if (g.place().state == wm::show::minimized && !g.place().icon_at) {
                pm->place_icon(g);
            }
        }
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

    irect program_manager::window_rect() const {
        return m_place.state == wm::show::minimized ? irect{} : outer();
    }

    wm::frame_layout program_manager::layout() const {
        return wm::layout_frame(outer(), m_style, m_metrics);
    }

    irect program_manager::client() const { return layout().client; }

    wm::frame_layout program_manager::child_layout(const group_window& g) const {
        const irect c = client();
        return wm::layout_frame(g.place().normal.moved(c.x, c.y), m_child_style, m_metrics);
    }

    irect program_manager::child_icon(const group_window& g) const {
        const irect c = client();
        const wm::ipoint at = g.place().icon_at.value_or(wm::ipoint{});
        return {c.x + at.x + icon_inset, c.y + at.y + icon_inset, icon_size, icon_size};
    }

    irect program_manager::menu_restore_button() const {
        const irect bar = layout().menu_bar;
        return {bar.right() - m_metrics.button, bar.y, m_metrics.button, m_metrics.bar};
    }

    int program_manager::maximized_child() const {
        for (int i = static_cast<int>(m_groups.size()) - 1; i >= 0; --i) {
            if (m_groups[static_cast<std::size_t>(i)].place().state == wm::show::maximized) {
                return i;
            }
        }
        return -1;
    }

    int program_manager::top_child_at(struct nk_vec2 p) const {
        if (const int max = maximized_child(); max >= 0) {
            return client().contains(p) ? max : -1;
        }
        for (int i = static_cast<int>(m_groups.size()) - 1; i >= 0; --i) {
            const group_window& g = m_groups[static_cast<std::size_t>(i)];
            const irect area = g.place().state == wm::show::minimized ? child_icon(g) : child_layout(g).outer;
            if (area.contains(p)) {
                return i;
            }
        }
        return -1;
    }

    // ------------------------------------------------------------------------------------------------ commands

    void program_manager::activate(int index) {
        if (index < 0 || index == static_cast<int>(m_groups.size()) - 1) {
            return;
        }
        std::rotate(m_groups.begin() + index, m_groups.begin() + index + 1, m_groups.end());
    }

    void program_manager::place_icon(group_window& g) {
        // The first free slot from the bottom left, in icon-spacing cells
        const look::theme& t = *m_theme;
        const int sx = t.settings().icon_spacing;
        const int sy = t.settings().icon_vertical_spacing;
        const irect c = client();
        const int columns = std::max(1, c.w / sx);
        for (int slot = 0;; ++slot) {
            const wm::ipoint at{(slot % columns) * sx + (sx - icon_size) / 2, c.h - sy * (1 + slot / columns)};
            const bool taken = std::ranges::any_of(m_groups, [&](const group_window& other) {
                return &other != &g && other.place().state == wm::show::minimized && other.place().icon_at &&
                       other.place().icon_at->x == at.x && other.place().icon_at->y == at.y;
            });
            if (!taken) {
                g.place().icon_at = at;
                return;
            }
        }
    }

    void program_manager::minimize_child(int index) {
        group_window& g = m_groups[static_cast<std::size_t>(index)];
        g.place().state = wm::show::minimized;
        if (!g.place().icon_at) {
            place_icon(g);
        }
    }

    void program_manager::maximize_child(int index) {
        m_groups[static_cast<std::size_t>(index)].place().state = wm::show::maximized;
        activate(index);
    }

    void program_manager::restore_child(int index) {
        m_groups[static_cast<std::size_t>(index)].place().state = wm::show::normal;
        activate(index);
    }

    void program_manager::cascade() {
        const int step = m_metrics.bar + m_metrics.frame + 1;
        const irect c = client();
        int n = 0;
        for (auto& g : m_groups) {
            if (g.place().state == wm::show::minimized) {
                continue;
            }
            g.place().state = wm::show::normal;
            g.place().normal = {n * step, n * step, c.w * 3 / 4, c.h * 3 / 4};
            ++n;
        }
    }

    void program_manager::tile() {
        std::vector<group_window*> shown;
        for (auto& g : m_groups) {
            if (g.place().state != wm::show::minimized) {
                g.place().state = wm::show::normal;
                shown.push_back(&g);
            }
        }
        if (shown.empty()) {
            return;
        }
        const irect c = client();
        const int n = static_cast<int>(shown.size());
        int columns = 1;
        while (columns * columns < n) ++columns;
        const int rows = (n + columns - 1) / columns;
        for (int i = 0; i < n; ++i) {
            const int col = i % columns, row = i / columns;
            shown[static_cast<std::size_t>(n - 1 - i)]->place().normal = {col * c.w / columns, row * c.h / rows,
                                                                           c.w / columns, c.h / rows};
        }
    }

    void program_manager::arrange_icons() {
        for (auto& g : m_groups) {
            g.place().icon_at.reset();
        }
        for (auto& g : m_groups) {
            if (g.place().state == wm::show::minimized) {
                place_icon(g);
            }
        }
    }

    // --------------------------------------------------------------------------------------------------- mouse

    void program_manager::layout_groups() {
        for (auto& g : m_groups) {
            if (g.place().state == wm::show::maximized) {
                g.layout(*m_theme, client());
            } else if (g.place().state == wm::show::normal) {
                g.layout(*m_theme, child_layout(g).client);
            }
        }
    }

    void program_manager::update(nkx::context_ref ctx) {
        layout_groups();
        handle_mouse(ctx);
        layout_groups();
    }

    void program_manager::handle_mouse(nkx::context_ref ctx) {
        const auto in = nkx::input(ctx);
        const struct nk_vec2 mouse = in.mouse_position();
        if (m_drag.what == wm::drag::kind::scroll) {
            group_window& g = m_groups[static_cast<std::size_t>(m_drag.window)];
            if (!g.scroll(mouse, false, in.down(nkx::mouse_button::left))) {
                m_drag = {};
            }
            return;
        }
        if (m_drag.active()) {
            if (in.down(nkx::mouse_button::left)) {
                const int min_w = 3 * m_metrics.button + m_metrics.box + 2 * m_metrics.frame;
                const int min_h = m_metrics.bar + 2 * m_metrics.frame + 1;
                m_drag.outline = wm::dragged_rect(m_drag, mouse, min_w, min_h);
                m_drag.moved = m_drag.moved || mouse.x != m_drag.press.x || mouse.y != m_drag.press.y;
                if (m_drag.what == wm::drag::kind::button) {
                    irect button;
                    if (!m_drag_is_child) {
                        button = m_drag.grip == wm::part::minimize ? layout().minimize : layout().maximize;
                    } else if (m_groups[static_cast<std::size_t>(m_drag.window)].place().state == wm::show::maximized) {
                        button = menu_restore_button();
                    } else {
                        const wm::frame_layout cl = child_layout(m_groups[static_cast<std::size_t>(m_drag.window)]);
                        button = m_drag.grip == wm::part::minimize ? cl.minimize : cl.maximize;
                    }
                    m_drag.inside = button.contains(mouse);
                }
            } else {
                finish_drag(mouse);
            }
            return;
        }
        if (const struct nk_vec2 w = in.wheel(); w.x != 0 || w.y != 0) {
            wheel(mouse, w, in.key_down(nkx::key::shift));
        }
        if (in.pressed(nkx::mouse_button::double_click)) {
            press(ctx, mouse, true);
        } else if (in.pressed(nkx::mouse_button::left)) {
            press(ctx, mouse, false);
        }
    }

    void program_manager::wheel(struct nk_vec2 mouse, struct nk_vec2 delta, bool shift) {
        // The group window under the mouse (not an icon); its frame counts too
        if (m_place.state == wm::show::minimized || !client().contains(mouse)) {
            return;
        }
        const int index = top_child_at(mouse);
        if (index < 0) {
            return;
        }
        group_window& g = m_groups[static_cast<std::size_t>(index)];
        if (g.place().state == wm::show::minimized) {
            return;
        }
        if (delta.y != 0) {
            g.wheel(delta.y, shift);
        }
        if (delta.x != 0) {
            g.wheel(-delta.x, true); // right is positive: scroll toward the end
        }
    }

    void program_manager::press(nkx::context_ref, struct nk_vec2 mouse, bool double_click) {
        // Program Manager minimized: its desktop icon
        if (m_place.state == wm::show::minimized) {
            const irect icon{(m_theme->settings().icon_spacing - icon_size) / 2,
                             look::screen_height - m_theme->settings().icon_vertical_spacing, icon_size, icon_size};
            if (double_click && icon.contains(mouse)) {
                m_place.state = wm::show::normal;
            }
            return;
        }

        const wm::frame_layout l = layout();
        const wm::part where = wm::hit_test(l, m_style, m_metrics, mouse);
        if (where == wm::part::none) {
            return;
        }
        m_drag = {};
        m_drag.press = mouse;
        m_drag.start = outer();
        m_drag.outline = m_drag.start;
        m_drag_is_child = false;

        if (where == wm::part::caption && double_click) {
            m_place.state = m_place.state == wm::show::maximized ? wm::show::normal : wm::show::maximized;
            m_drag = {};
            return;
        }
        if (m_place.state != wm::show::maximized) {
            if (where == wm::part::caption) {
                m_drag.what = wm::drag::kind::move;
                return;
            }
            if (wm::is_border(where)) {
                m_drag.what = wm::drag::kind::size;
                m_drag.grip = where;
                return;
            }
        }
        if (where == wm::part::minimize || where == wm::part::maximize) {
            m_drag.what = wm::drag::kind::button;
            m_drag.grip = where;
            m_drag.inside = true;
            return;
        }
        if (where == wm::part::menu_bar) {
            // A maximized group's restore button sits at the menu bar's right end
            const int max = maximized_child();
            if (max >= 0 && menu_restore_button().contains(mouse)) {
                m_drag.what = wm::drag::kind::button;
                m_drag.grip = wm::part::maximize;
                m_drag.inside = true;
                m_drag.window = max;
                m_drag_is_child = true;
                return;
            }
        }
        if (where != wm::part::client) {
            m_drag = {};
            return;
        }

        // The client area: a group window, a group icon, or the workspace
        const int index = top_child_at(mouse);
        if (index < 0) {
            m_drag = {};
            return;
        }
        activate(index);
        const int top = static_cast<int>(m_groups.size()) - 1;
        group_window& g = m_groups.back();
        m_drag.window = top;
        m_drag_is_child = true;

        if (g.place().state == wm::show::minimized) {
            if (double_click) {
                restore_child(top);
                m_drag = {};
                return;
            }
            m_drag.what = wm::drag::kind::icon;
            m_drag.start = child_icon(g);
            m_drag.outline = m_drag.start;
            return;
        }
        if (g.place().state == wm::show::maximized) {
            if (g.on_scrollbar(mouse)) {
                g.scroll(mouse, true, true);
                m_drag.what = wm::drag::kind::scroll;
                return;
            }
            const int item = g.item_at(*m_theme, mouse);
            if (item >= 0) {
                g.select(item);
                if (double_click) {
                    SDL_Log("launch: %s", g.items()[static_cast<std::size_t>(item)].command.c_str());
                }
            }
            m_drag = {};
            return;
        }

        const wm::frame_layout cl = child_layout(g);
        const wm::part part = wm::hit_test(cl, m_child_style, m_metrics, mouse);
        m_drag.start = cl.outer;
        m_drag.outline = cl.outer;
        if (part == wm::part::caption) {
            if (double_click) {
                maximize_child(top);
                m_drag = {};
                return;
            }
            m_drag.what = wm::drag::kind::move;
        } else if (wm::is_border(part)) {
            m_drag.what = wm::drag::kind::size;
            m_drag.grip = part;
        } else if (part == wm::part::minimize || part == wm::part::maximize) {
            m_drag.what = wm::drag::kind::button;
            m_drag.grip = part;
            m_drag.inside = true;
        } else if (part == wm::part::client && g.on_scrollbar(mouse)) {
            g.scroll(mouse, true, true);
            m_drag.what = wm::drag::kind::scroll;
        } else if (part == wm::part::client) {
            const int item = g.item_at(*m_theme, mouse);
            if (item >= 0) {
                g.select(item);
                if (double_click) {
                    SDL_Log("launch: %s", g.items()[static_cast<std::size_t>(item)].command.c_str());
                }
            }
            m_drag = {};
        } else {
            m_drag = {};
        }
    }

    void program_manager::finish_drag(struct nk_vec2) {
        const wm::drag d = m_drag;
        m_drag = {};
        if (!m_drag_is_child) {
            if (d.what == wm::drag::kind::move || d.what == wm::drag::kind::size) {
                m_place.normal = d.outline;
            } else if (d.what == wm::drag::kind::button && d.inside) {
                if (d.grip == wm::part::minimize) {
                    m_place.state = wm::show::minimized;
                } else {
                    m_place.state = m_place.state == wm::show::maximized ? wm::show::normal : wm::show::maximized;
                }
            }
            return;
        }
        if (d.window < 0 || d.window >= static_cast<int>(m_groups.size())) {
            return;
        }
        group_window& g = m_groups[static_cast<std::size_t>(d.window)];
        const irect c = client();
        switch (d.what) {
            case wm::drag::kind::move:
            case wm::drag::kind::size:
                g.place().normal = d.outline.moved(-c.x, -c.y);
                break;
            case wm::drag::kind::icon:
                g.place().icon_at = wm::ipoint{d.outline.x - c.x - icon_inset, d.outline.y - c.y - icon_inset};
                break;
            case wm::drag::kind::button:
                if (d.inside) {
                    if (d.grip == wm::part::minimize) {
                        minimize_child(d.window);
                    } else if (g.place().state == wm::show::maximized) {
                        restore_child(d.window);
                    } else {
                        maximize_child(d.window);
                    }
                }
                break;
            case wm::drag::kind::scroll:
            case wm::drag::kind::none:
                break;
        }
    }

    namespace {
        [[nodiscard]] look::cursor_shape shape_for(wm::part p) {
            switch (p) {
                case wm::part::left: case wm::part::right: return look::cursor_shape::size_we;
                case wm::part::top: case wm::part::bottom: return look::cursor_shape::size_ns;
                case wm::part::top_left: case wm::part::bottom_right: return look::cursor_shape::size_nwse;
                case wm::part::top_right: case wm::part::bottom_left: return look::cursor_shape::size_nesw;
                default: return look::cursor_shape::arrow;
            }
        }
    }

    look::cursor_shape program_manager::cursor_at(struct nk_vec2 mouse) const {
        if (m_drag.what == wm::drag::kind::size) {
            return shape_for(m_drag.grip);
        }
        if (m_drag.active() || m_place.state != wm::show::normal) {
            return look::cursor_shape::arrow;
        }
        const wm::part own = wm::hit_test(layout(), m_style, m_metrics, mouse);
        if (own != wm::part::client) {
            return shape_for(own);
        }
        const int index = top_child_at(mouse);
        if (index < 0) {
            return look::cursor_shape::arrow;
        }
        const group_window& g = m_groups[static_cast<std::size_t>(index)];
        if (g.place().state != wm::show::normal) {
            return look::cursor_shape::arrow;
        }
        return shape_for(wm::hit_test(child_layout(g), m_child_style, m_metrics, mouse));
    }

    // ------------------------------------------------------------------------------------------------ painting

    void program_manager::paint(nkx::context_ref ctx) const {
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const wm::frame_layout l = layout();
        const int max = maximized_child();
        const std::string title = max >= 0 ? "Program Manager - [" + m_groups[static_cast<std::size_t>(max)].name() + "]"
                                           : std::string("Program Manager");
        const bool pressing_own = m_drag.what == wm::drag::kind::button && !m_drag_is_child && m_drag.inside;
        wm::paint_frame(c, t, l, m_style, m_metrics,
                        {.title = title, .active = true, .maximized = m_place.state == wm::show::maximized,
                         .pressed = pressing_own ? m_drag.grip : wm::part::none});

        // Menu titles (a maximized group puts its system menu box first and its restore button last)
        int x = l.menu_bar.x;
        if (max >= 0) {
            look::bitmap_part(c, t, look::obm::sysmenu, {m_metrics.box, 0, m_metrics.box, m_metrics.bar}, x,
                              l.menu_bar.y);
            x += m_metrics.box;
            const bool down = m_drag.what == wm::drag::kind::button && m_drag_is_child && m_drag.inside &&
                              m_drag.window == max;
            const irect restore = menu_restore_button();
            look::bitmap(c, t, down ? look::obm::restore_pressed : look::obm::restore, restore.x, restore.y);
        }
        // Each item is its text width in average characters (rounded), plus one character on each side
        const nkx::sdlpp::font& font = t.system_font();
        const int unit = look::average_char_width(font);
        for (const res::menu_item& item : m_menu) {
            look::text(c, font, item.text, x + unit, l.menu_bar.y, t.color(sys_color::menu_text));
            x += ((look::text_width(font, item.text) + unit / 2) / unit + 2) * unit;
        }

        // The client area: the workspace, then the groups back to front
        const irect client_area = l.client;
        look::fill(c, client_area, t.color(sys_color::app_workspace));
        {
            const auto clip = c.clip(client_area.nk());
            for (std::size_t i = 0; i < m_groups.size(); ++i) {
                const group_window& g = m_groups[i];
                const bool active = i + 1 == m_groups.size();
                if (g.place().state == wm::show::minimized) {
                    const irect icon = child_icon(g);
                    c.image(icon.nk(), m_group_icon.image());
                    look::icon_title(c, t, g.name(), icon.x + min_title_center, icon.bottom() + min_title_gap,
                                     title_width(t), t.settings().icon_title_wrap, active,
                                     t.color(sys_color::window_text));
                } else if (g.place().state == wm::show::maximized) {
                    g.paint_client(c, t, active);
                } else {
                    const wm::frame_layout cl = child_layout(g);
                    const bool pressing = m_drag.what == wm::drag::kind::button && m_drag_is_child && m_drag.inside &&
                                          m_drag.window == static_cast<int>(i);
                    wm::paint_frame(c, t, cl, m_child_style, m_metrics,
                                    {.title = g.name(), .active = active, .maximized = false,
                                     .pressed = pressing ? m_drag.grip : wm::part::none});
                    g.paint_client(c, t, active);
                }
            }
            if (m_drag_is_child && m_drag.moved &&
                (m_drag.what == wm::drag::kind::move || m_drag.what == wm::drag::kind::size)) {
                look::halftone_frame(c, t, m_drag.outline, m_metrics.frame);
            }
        }
        if (!m_drag_is_child && m_drag.moved &&
            (m_drag.what == wm::drag::kind::move || m_drag.what == wm::drag::kind::size)) {
            const auto clip = c.clip(nk_rect(0, 0, look::screen_width, look::screen_height));
            look::halftone_frame(c, t, m_drag.outline, m_metrics.frame);
        }
    }

    void program_manager::paint_desktop(nkx::context_ref ctx) const {
        if (m_place.state != wm::show::minimized) {
            return;
        }
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const irect icon{(t.settings().icon_spacing - icon_size) / 2,
                         look::screen_height - t.settings().icon_vertical_spacing, icon_size, icon_size};
        c.image(icon.nk(), m_app_icon.image());
        look::icon_title(c, t, "Program Manager", icon.x + min_title_center, icon.bottom() + min_title_gap,
                         title_width(t), t.settings().icon_title_wrap, true, t.color(sys_color::window_text));
    }
}
