/**
 * @file toolkit.cc
 * @brief "Toolkit" window
 */

#include "toolkit.hh"

#include <algorithm>

namespace gallery {
    void toolkit_window::draw(nkx::ui::context& ui, bool& open) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::title |
                               nkx::window_flags::closable | nkx::window_flags::scalable;
        // The shortcuts, declared once: taken here (a closed menu's items aren't built), shown by the items
        constexpr nkx::ui::keys new_keys = "Ctrl+N", open_keys = "Ctrl+O", save_keys = "Ctrl+S";
        if (nkx::ui::take_key(ui, new_keys)) m_last = "New (Ctrl+N)";
        if (nkx::ui::take_key(ui, open_keys)) m_opening = true;
        nkx_window(ui, open, "Toolkit", nk_rect(660, 440, 560, 440), flags) {
            nkx_ui_menubar(ui) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) m_last = "New";
                    if (nkx::ui::menu_item(ui, "&Open...", {.shortcut = open_keys})) m_opening = true;
                    nkx_ui_submenu(ui, "Open &Recent") {
                        if (nkx::ui::menu_item(ui, "&1 notes.txt")) m_last = "notes.txt";
                        if (nkx::ui::menu_item(ui, "&2 todo.md")) m_last = "todo.md";
                        nkx::ui::menu_separator(ui);
                        if (nkx::ui::menu_item(ui, "&Clear List")) m_last = "Clear List";
                    }
                    if (nkx::ui::menu_item(ui, "&Save", {.disabled = true, .shortcut = save_keys})) m_last = "Save";
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit\tAlt+F4")) m_last = "Exit";
                }
                nkx_ui_menu(ui, "&View") {
                    nkx::ui::menu_check(ui, "&Word Wrap", m_wrap);
                    nkx::ui::menu_check(ui, "&Status Bar", m_status_bar);
                    nkx::ui::menu_separator(ui);
                    for (const int z : {50, 100, 200}) {
                        nkx::ui::menu_radio(ui, std::to_string(z) + " %", m_zoom, z, {.identity = z});
                    }
                }
                nkx_ui_menu(ui, "&Help") {
                    if (nkx::ui::menu_item(ui, "&About")) m_last = "About";
                }
            }
            nkx_ui_toolbar(ui) {
                if (nkx::ui::tool_button(ui, "New", {.tooltip = "A new file"})) m_last = "New (toolbar)";
                if (nkx::ui::tool_button(ui, "Open", {.tooltip = "Open a file"})) m_opening = true;
                if (nkx::ui::tool_button(ui, "Save", {.disabled = true})) m_last = "Save (toolbar)";
                nkx::ui::tool_separator(ui);
                if (nkx::ui::tool_button(ui, "Wrap", {.checked = m_wrap, .tooltip = "Word wrap"})) m_wrap = !m_wrap;
            }
            const int tab = nkx::ui::tab_bar(ui, "toolkit.tabs",
                                             {"&Menus", "&List", "&Splitter", "T&ree", "&Properties", "&Windows"});
            const float page_h = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
            nkx_ui_tab_page(ui, "toolkit.page", {.height = page_h}) {
                switch (tab) {
                    case 0: menus_page(ui); break;
                    case 1: list_page(ui); break;
                    case 2: splitter_page(ui); break;
                    case 3: tree_page(ui); break;
                    case 4: properties_page(ui); break;
                    default: windows_page(ui); break;
                }
            }
            nkx_ui_status_bar(ui) {
                nkx::ui::status_section(ui, m_last);
                const auto& files = nkx::ui::list_state_of(ui, "toolkit.files");
                nkx::ui::status_section(ui, std::to_string(files.selection.size()) + " selected", 100);
                nkx::ui::status_section(ui, "Zoom " + std::to_string(m_zoom) + " %", 90);
            }
        }
    }

    void toolkit_window::menus_page(nkx::ui::context& ui) {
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
                if (nkx::ui::menu_item(ui, "&Paste", {.disabled = true})) m_last = "Paste";
            }
        }
        nkx_row(ui, 28, 3) {
            if (const auto b = nkx::button(ui, "Color...")) {
                nkx::ui::open_popup(ui, "toolkit.colors", b.bounds);
            }
            if (nkx::button(ui, "Message...")) {
                m_asking = true;
            }
            if (nkx::button(ui, "Rename...")) {
                m_edited = m_name;
                m_dialog = true;
            }
        }
    }

    void toolkit_window::list_page(nkx::ui::context& ui) {
        auto& files = nkx::ui::list_state_of(ui, "toolkit.files");
        if (m_rows.empty()) {
            for (int i = 0; i < 200; ++i) {
                m_rows.push_back({"file" + std::to_string(i) + (i % 3 == 0 ? ".txt" : i % 3 == 1 ? ".md" : ".png"),
                                  (i * 7919) % 100000, i % 3 == 0 ? "Text" : i % 3 == 1 ? "Markdown" : "Image"});
            }
        }
        // The list sorts nothing itself: the application sorts by the header clicked
        if (files.sort_changed) { // (a header click, last frame)
            const int by = files.sort_column;
            std::ranges::stable_sort(m_rows, [&](const row& a, const row& b) {
                const bool less = by == 1 ? a.size < b.size : by == 2 ? a.type < b.type : a.name < b.name;
                const bool more = by == 1 ? b.size < a.size : by == 2 ? b.type < a.type : b.name < a.name;
                return files.sort_ascending ? less : more;
            });
            files.selection.clear();
        }
        nkx_ui_list(ui, "toolkit.files", static_cast<int>(m_rows.size()),
                    {.columns = {{"Name", 0}, {"Size", 80}, {"Type", 90}}, .multi = true}) {
            for (const int i : nkx::ui::visible_rows(ui)) {
                const row& r = m_rows[static_cast<std::size_t>(i)];
                const std::string size = std::to_string(r.size);
                if (nkx::ui::list_row(ui, i, {r.name, size, r.type}).activated) {
                    m_last = "Opened " + r.name;
                }
            }
        }
    }

    void toolkit_window::tree_page(nkx::ui::context& ui) {
        // A tree over a small model: nested node scopes, built only where expanded; the keys work when it has the
        // focus (Tab to it)
        nkx_ui_tree(ui, "toolkit.tree", m_tree) {
            nkx_ui_tree_node(ui, "Project", {.icon = {}, .leaf = false, .initially_expanded = true}) {
                nkx_ui_tree_node(ui, "src", {.icon = {}, .leaf = false, .initially_expanded = true}) {
                    // With identities of the model's (its indices, 0 too): the state's selection and activation are them
                    for (std::size_t i = 0; i < m_sources.size(); ++i) {
                        nkx_ui_tree_node(ui, m_sources[i], {.leaf = true, .identity = i}) {}
                    }
                }
                nkx_ui_tree_node(ui, "assets") {
                    nkx_ui_tree_node(ui, "textures") {
                        for (int i = 1; i <= 12; ++i) {
                            nkx_ui_tree_node(ui, "texture_" + std::to_string(i) + ".png", {.leaf = true}) {}
                        }
                    }
                    nkx_ui_tree_node(ui, "sounds") {
                        nkx_ui_tree_node(ui, "rain.wav", {.leaf = true}) {}
                    }
                }
                nkx_ui_tree_node(ui, "README.md", {.leaf = true}) {}
            }
        }
        if (!m_tree.activated.empty()) {
            const std::uint64_t k = m_tree.activated.value;
            m_last = k < m_sources.size() ? "Activated " + m_sources[k] : "Activated a node";
        }
    }

    void toolkit_window::properties_page(nkx::ui::context& ui) {
        // The application's own variables, edited in place: a row tells when its value changed
        nkx_ui_property_grid(ui, "toolkit.properties") {
            nkx_ui_property_section(ui, "Document") {
                if (nkx::ui::property_row(ui, "Name", m_name)) m_last = "Renamed to " + m_name;
                nkx::ui::property_row(ui, "Kind", m_kind, m_kinds);
                nkx::ui::property_row(ui, "Word wrap", m_wrap);
            }
            nkx_ui_property_section(ui, "View") {
                nkx::ui::property_row(ui, "Zoom (%)", m_zoom, {10, 400, 10});
                nkx::ui::property_row(ui, "Line spacing", m_spacing, {0.5f, 3.0f, 0.1f});
            }
            nkx_ui_property_section(ui, "About") {
                (void)nkx::ui::property_text(ui, "Toolkit", "nkx::ui");
            }
        }
    }

    void toolkit_window::splitter_page(nkx::ui::context& ui) {
        nkx_ui_splitter(ui, "toolkit.split", {.direction = nkx::ui::split::horizontal, .initial = 0.35f}) {
            nkx_ui_pane(ui) {
                for (const char* name : {"Inbox", "Drafts", "Sent", "Archive", "Trash"}) {
                    nkx_row(ui, 20, 1) {
                        nkx::label(ui, name);
                    }
                }
            }
            nkx_ui_pane(ui) {
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, "Drag the gap between the panes.");
                }
                nkx_row(ui, 100, 1) {
                    nkx::label_wrap(ui, "The split is kept by the toolkit under the splitter's name, for as long as the "
                                        "window lives; pass a splitter_state to keep it yourself.");
                }
            }
        }
    }

    void toolkit_window::windows_page(nkx::ui::context& ui) {
        nkx_row(ui, 36, 1) {
            nkx::label_wrap(ui, "The toolkit's framed windows (nkx_ui_window), a bar (nkx_ui_bar) and an MDI area "
                                "(nkx_ui_mdi, nkx_ui_child)");
        }
        nkx_row(ui, 24, 3) {
            nkx::ui::checkbox(ui, "&Notes", m_notes_open);
            nkx::ui::checkbox(ui, "&Documents", m_documents_open);
            nkx::ui::checkbox(ui, "&Bar", m_bar_open);
        }
        nkx_row(ui, 28, 2) {
            if (nkx::button(ui, "Arrange Icons")) {
                nkx::ui::arrange_window_icons(ui); // (the windows minimized to the desktop)
            }
            if (nkx::button(ui, "New Document") && m_documents_open) {
                const std::string name = "Document " + std::to_string(m_next_document++);
                m_documents_names.push_back(name);
                m_mdi.open(nkx::id(name)); // (no state: the next cascade position)
            }
        }
        nkx_row(ui, 20, 1) {
            const std::string_view active = nkx::ui::active_window(ui);
            nkx::label(ui, "Active framed window: ", active.empty() ? std::string_view("(none)") : active);
        }
    }

    void toolkit_window::windows(nkx::ui::context& ui) {
        using nkx::ui::caption_buttons;
        constexpr auto buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
        // A window with a menu bar row, minimized to an icon on the desktop
        if (m_notes_open) {
            nkx_ui_window(ui, "toolkit.notes", m_notes,
                          {.title = "Notes", .buttons = buttons, .system_box = true, .menu_bar = true, .sizable = true,
                           .minimize = nkx::ui::on_minimize::icon}) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&View") {
                        nkx::ui::menu_check(ui, "&Word Wrap", m_wrap);
                    }
                }
                nkx_row(ui, 60, 1) {
                    nkx::label_wrap(ui, "A framed window: its menu bar is the frame's row (window_options::menu_bar). "
                                        "Minimized, it is an icon on the desktop.");
                }
            }
            m_notes_open = !m_notes.closed;
        }
        // An MDI area in a window with a menu bar row: a maximized child's controls go in the bar
        if (m_documents_open) {
            const std::string title = nkx::ui::mdi_title(m_mdi, "Documents");
            nkx_ui_window(ui, "toolkit.documents", m_documents,
                          {.title = title, .buttons = buttons, .system_box = true, .menu_bar = true, .sizable = true,
                           .minimize = nkx::ui::on_minimize::icon}) {
                nkx_ui_menubar(ui, nkx::ui::mdi_menubar(m_mdi, {})) {
                    nkx_ui_menu(ui, "&Window") {
                        if (nkx::ui::menu_item(ui, "&Cascade")) m_mdi.cascade();
                        if (nkx::ui::menu_item(ui, "&Tile")) m_mdi.tile();
                        if (nkx::ui::menu_item(ui, "&Arrange Icons")) m_mdi.arrange_icons();
                    }
                }
                nkx_ui_mdi(ui, "toolkit.documents.area", m_mdi, {.background = nk_rgb(128, 128, 128)}) {
                    const std::vector<nkx::id> order(m_mdi.order().begin(), m_mdi.order().end());
                    for (const std::string& name : m_documents_names) {
                        if (std::ranges::find(order, nkx::id(name)) == order.end() && m_mdi.find(nkx::id(name)) == nullptr) {
                            m_mdi.open(nkx::id(name)); // (first shown)
                        }
                    }
                    for (const nkx::id child : order) {
                        const auto it = std::ranges::find_if(m_documents_names,
                                                             [&](const std::string& n) { return nkx::id(n) == child; });
                        if (it == m_documents_names.end()) {
                            continue;
                        }
                        nkx_ui_child(ui, child, {.title = *it, .buttons = buttons, .system_box = true, .sizable = true,
                                                 .minimize = nkx::ui::on_minimize::icon}) {
                            nkx_row(ui, 20, 1) {
                                nkx::label(ui, *it);
                            }
                        }
                        if (m_mdi.window(child).closed) {
                            m_mdi.forget(child);
                            m_documents_names.erase(it);
                        }
                    }
                }
            }
            m_documents_open = !m_documents.closed;
        }
        // A bar: above the windows, taking no activation from them
        if (m_bar_open) {
            const nkx::rect vp = ui.viewport();
            nkx_ui_bar(ui, "toolkit.bar", nkx::rect(vp.x + vp.w - 260, vp.y + 4, 250, 32)) {
                nkx_row(ui, 24, 3) {
                    if (nkx::button(ui, "Notes")) m_notes_open = true;
                    if (nkx::button(ui, "Documents")) m_documents_open = true;
                    if (nkx::button(ui, "Hide")) m_bar_open = false;
                }
            }
        }
    }

    void toolkit_window::top_level(nkx::ui::context& ui) {
        windows(ui);
        if (m_asking) {
            if (const auto a = nkx::ui::message_box(ui, "toolkit.save", "Save the changes to \"" + m_name + "\" before closing?",
                                                    {.title = "Toolkit", .icon = nkx::ui::message_icon::question,
                                                     .buttons = nkx::ui::message_buttons::yes_no_cancel})) {
                m_last = *a == nkx::ui::message_answer::yes ? "Yes" : *a == nkx::ui::message_answer::no ? "No" : "Cancel";
                m_asking = false;
            }
        }
        // The toolkit's file selector: it reopens where it was last
        if (const auto path = nkx::ui::file_selector(ui, "toolkit.open", m_opening,
                                                     {.title = "Open",
                                                      .filters = {{"Text files", "*.txt;*.md"},
                                                                  {"Images", "*.png;*.jpg;*.bmp"},
                                                                  {"All files", "*"}}})) {
            m_last = "Opened " + path->filename().string();
        }
        nkx_ui_dialog(ui, "Rename", m_dialog, {.size = {320, 190}}) {
            // Focusable controls: the dialog starts on the field; Tab moves on, Alt+N comes back
            nkx_row(ui, 20, 1) {
                nkx::ui::label(ui, "&New name:");
            }
            nkx_row(ui, 28, 1) {
                nkx::ui::edit(ui, "name", m_edited);
            }
            // A drop-down list: a click, Alt+Down or F4 drops it down above every window
            nkx_row(ui, 28, 1) {
                nkx::ui::combo_box(ui, "kind", m_kind, m_kinds, {.visible_rows = 4});
            }
            switch (nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1}).value_or(-1)) {
                case 0:
                    m_name = m_edited;
                    m_last = "Renamed to " + m_name;
                    m_dialog = false;
                    break;
                case 1:
                    m_dialog = false;
                    break;
                default: break;
            }
        }
        nkx_ui_popup(ui, "toolkit.colors", {220, 250}) {
            nkx_row(ui, 180, 1) {
                nkx::color_picker(ui, m_color);
            }
            nkx_row(ui, 28, 1) {
                if (nkx::button(ui, "OK")) {
                    nkx::ui::close_popup(ui, "toolkit.colors");
                }
            }
        }
    }
}
