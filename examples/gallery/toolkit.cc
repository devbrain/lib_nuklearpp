/**
 * @file toolkit.cc
 * @brief "Toolkit" window
 */

#include "toolkit.hh"

namespace gallery {
    void toolkit_window::draw(nkx::ui::context& ui, bool& open) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::title |
                               nkx::window_flags::closable | nkx::window_flags::scalable;
        nkx_window(ui, open, "Toolkit", nk_rect(660, 570, 360, 300), flags) {
            nkx_ui_menubar(ui) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New\tCtrl+N")) m_last = "New";
                    if (nkx::ui::menu_item(ui, "&Open...\tCtrl+O")) m_last = "Open";
                    nkx_ui_submenu(ui, "Open &Recent") {
                        if (nkx::ui::menu_item(ui, "&1 notes.txt")) m_last = "notes.txt";
                        if (nkx::ui::menu_item(ui, "&2 todo.md")) m_last = "todo.md";
                        nkx::ui::menu_separator(ui);
                        if (nkx::ui::menu_item(ui, "&Clear List")) m_last = "Clear List";
                    }
                    if (nkx::ui::menu_item(ui, "&Save\tCtrl+S", {.grayed = true})) m_last = "Save";
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit\tAlt+F4")) m_last = "Exit";
                }
                nkx_ui_menu(ui, "&View") {
                    if (nkx::ui::menu_item(ui, "&Word Wrap", {.checked = m_wrap})) m_wrap = !m_wrap;
                    if (nkx::ui::menu_item(ui, "&Status Bar", {.checked = m_status_bar})) m_status_bar = !m_status_bar;
                    nkx::ui::menu_separator(ui);
                    for (const int z : {50, 100, 200}) {
                        if (nkx::ui::menu_item(ui, nkx::ui::id{static_cast<std::uint64_t>(z)},
                                               std::to_string(z) + " %", {.checked = m_zoom == z, .radio = true})) {
                            m_zoom = z;
                        }
                    }
                }
                nkx_ui_menu(ui, "&Help") {
                    if (nkx::ui::menu_item(ui, "&About")) m_last = "About";
                }
            }
            nkx_row(ui, 20, 1) {
                nkx::label(ui, "Last chosen: " + m_last);
            }
            nkx_row(ui, 20, 1) {
                nkx::label(ui, std::string("Wrap ") + (m_wrap ? "on" : "off") + ", status bar " +
                                   (m_status_bar ? "on" : "off") + ", zoom " + std::to_string(m_zoom) + " %");
            }
            nkx_row(ui, 60, 1) {
                const auto area = nkx::label(ui, "Right-click here for a context menu");
                nkx_ui_context_menu(ui, "area", area.bounds) {
                    if (nkx::ui::menu_item(ui, "Cu&t")) m_last = "Cut";
                    if (nkx::ui::menu_item(ui, "&Copy")) m_last = "Copy";
                    if (nkx::ui::menu_item(ui, "&Paste", {.grayed = true})) m_last = "Paste";
                }
            }
            nkx_row(ui, 28, 1) {
                if (const auto b = nkx::button(ui, "Color...")) {
                    nkx::ui::open_popup(ui, "toolkit.colors", b.bounds);
                }
            }
        }
    }

    void toolkit_window::popup(nkx::ui::context& ui) {
        nkx_ui_popup(ui, "toolkit.colors", nk_vec2(220, 250)) {
            nkx_row(ui, 180, 1) {
                (void)nkx::color_picker(ui, m_color);
            }
            nkx_row(ui, 28, 1) {
                if (nkx::button(ui, "OK")) {
                    nkx::ui::close_popup(ui, "toolkit.colors");
                }
            }
        }
    }
}
