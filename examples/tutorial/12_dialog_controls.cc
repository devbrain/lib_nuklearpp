/**
 * @file 12_dialog_controls.cc
 * @brief Tutorial, chapter 12: the toolkit's controls and containers: labels, buttons, check boxes, radio buttons,
 * text fields, combo boxes, a list, tabs, a toolbar, a status bar and a splitter
 *
 * See docs/tutorial/12-dialog-controls.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <algorithm>
#include <string>
#include <vector>

namespace {
    enum class channel { email, phone };

    struct contact {
        std::string name{};
        std::string city{};
        int group = 0; // an index into the Group combo box's items
        channel prefers = channel::email;
        bool favorite = false;
    };
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 12: dialog controls", .width = 760, .height = 500}) {
        }

    protected:
        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            nkx_ui_window(ui, "contacts", m_window, {.title = "Contacts", .sizable = true}) {
                toolbar(ui);
                // The tab bar keeps its current tab under its name; the page below shows that tab's content
                const int tab = nkx::ui::tab_bar(ui, "tabs", {"&Contacts", "&Settings"});
                // The page takes what is left above the status bar
                const float page_height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
                nkx_ui_tab_page(ui, "page", {.height = page_height}) {
                    if (tab == 0) {
                        contacts_page(ui);
                    } else {
                        settings_page(ui);
                    }
                }
                // The status bar is the window's last widget: it sits at the bottom
                nkx_ui_status_bar(ui) {
                    const contact* c = selected();
                    nkx::ui::status_section(ui, c != nullptr ? "Selected: " + c->name : std::string("No selection"));
                    nkx::ui::status_section(ui, std::to_string(m_contacts.size()) + " contacts", 110);
                    nkx::ui::status_section(ui, m_locked ? "Locked" : "Editable", 80);
                }
            }
        }

    private:
        void toolbar(nkx::ui::context& ui) {
            nkx_ui_toolbar(ui) {
                if (nkx::ui::tool_button(ui, "New", {.tooltip = "Add a contact"})) {
                    m_contacts.push_back({.name = "New contact"});
                    m_list.select_only(static_cast<int>(m_contacts.size()) - 1);
                    nkx::ui::tab_state_of(ui, "tabs") = 0; // show the Contacts tab
                    nkx::ui::set_focus(ui, "name");
                }
                if (nkx::ui::tool_button(ui, "Delete", {.disabled = selected() == nullptr || m_locked})) {
                    m_contacts.erase(m_contacts.begin() + m_list.selection.front());
                    m_list.selection.clear();
                }
                nkx::ui::tool_separator(ui);
                // A toggle: drawn pressed while it is on
                if (nkx::ui::tool_button(ui, "Lock", {.checked = m_locked, .tooltip = "Lock the details"})) {
                    m_locked = !m_locked;
                }
            }
        }

        void contacts_page(nkx::ui::context& ui) {
            // Two panes side by side; drag the gap between them
            nkx_ui_splitter(ui, "split", {.initial = 0.45f, .scrollbars = false}) {
                nkx_ui_pane(ui) {
                    contact_list(ui);
                }
                nkx_ui_pane(ui) {
                    contact_details(ui);
                }
            }
        }

        void contact_list(nkx::ui::context& ui) {
            // The list sorts nothing itself: a header click sets sort_changed, and the application sorts
            if (m_list.sort_changed) {
                const bool by_city = m_list.sort_column == 1;
                std::ranges::stable_sort(m_contacts, [&](const contact& a, const contact& b) {
                    const std::string& x = by_city ? a.city : a.name;
                    const std::string& y = by_city ? b.city : b.name;
                    return m_list.sort_ascending ? x < y : y < x;
                });
                m_list.selection.clear();
            }
            nkx_ui_list(ui, "list", m_list, static_cast<int>(m_contacts.size()),
                        {.columns = {{"Name", 0}, {"City", 90}, {"Fav", 30}}}) {
                for (const int i : nkx::ui::visible_rows(ui)) { // only the rows that show
                    const contact& c = m_contacts[static_cast<std::size_t>(i)];
                    if (nkx::ui::list_row(ui, i, {c.name, c.city, c.favorite ? "*" : ""}).activated) {
                        nkx::ui::set_focus(ui, "name"); // a double click or Enter: edit it
                    }
                }
            }
        }

        void contact_details(nkx::ui::context& ui) {
            contact* c = selected();
            if (c == nullptr) {
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, "Select a contact.");
                }
                return;
            }
            // Every control inside is grayed and takes no input while the toolbar's Lock is on
            nkx_disabled(ui, m_locked) {
                nkx_row(ui, 26, nkx::px(70), nkx::fill) {
                    nkx::ui::label(ui, "&Name:");
                    nkx::ui::edit(ui, "name", c->name);
                }
                nkx_row(ui, 26, nkx::px(70), nkx::fill) {
                    nkx::ui::label(ui, "C&ity:");
                    // Type a city, or drop the list down and choose one
                    nkx::ui::edit_combo(ui, "city", c->city, {"Berlin", "Lisbon", "Paris", "Rome", "Tokyo"});
                }
                nkx_row(ui, 26, nkx::px(70), nkx::fill) {
                    nkx::ui::label(ui, "&Group:");
                    // Only chooses: the items are fixed
                    nkx::ui::combo_box(ui, "group", c->group, {"Family", "Friends", "Work"});
                }
                nkx_row(ui, 24, nkx::px(70), nkx::fill, nkx::fill) {
                    nkx::label(ui, "Prefers:");
                    // A radio group over an enum: each button sets c->prefers to its value
                    nkx::ui::radio(ui, "&Email", c->prefers, channel::email);
                    nkx::ui::radio(ui, "&Phone", c->prefers, channel::phone);
                }
                nkx_row(ui, 24, nkx::px(70), nkx::fill) {
                    nkx::label(ui, "");
                    nkx::ui::checkbox(ui, "&Favorite", c->favorite);
                }
            }
        }

        void settings_page(nkx::ui::context& ui) {
            nkx_row(ui, 26, nkx::px(100), nkx::fill) {
                nkx::ui::label(ui, "&User name:");
                nkx::ui::edit(ui, "user", m_user);
            }
            nkx_row(ui, 26, nkx::px(100), nkx::fill) {
                nkx::ui::label(ui, "Pass&word:");
                nkx::ui::edit(ui, "password", m_password, {.password = true}); // shown as stars
            }
            nkx_row(ui, 24, 1) {
                nkx::ui::checkbox(ui, "&Remember me", m_remember);
            }
            nkx_row(ui, 26, nkx::px(100), nkx::fill) {
                nkx::ui::label(ui, "Sync &folder:");
                // Disabled by its own option: grayed, read-only, skipped by Tab
                nkx::ui::edit(ui, "folder", m_folder, {.disabled = !m_remember});
            }
            nkx_row(ui, 28, nkx::px(100), nkx::px(100)) {
                // The label changes with each press ("Apply 1", "Apply 2"...): a fixed identity keeps the focus on it.
                // The default button: Enter in the fields above presses it
                const nkx::ui::button_options apply{.is_default = true, .disabled = m_user.empty(),
                                                   .identity = "apply"};
                if (nkx::ui::button(ui, apply, "&Apply ", m_applies + 1)) {
                    ++m_applies;
                    m_applied = "Applied for " + m_user;
                }
                if (nkx::ui::button(ui, "Cl&ear")) {
                    m_user.clear();
                    m_password.clear();
                    m_applied.clear();
                }
            }
            nkx_row(ui, 20, 1) {
                nkx::label(ui, m_applied);
            }
        }

        /// The selected contact, or null
        contact* selected() {
            if (m_list.selection.empty() ||
                m_list.selection.front() >= static_cast<int>(m_contacts.size())) {
                return nullptr;
            }
            return &m_contacts[static_cast<std::size_t>(m_list.selection.front())];
        }

        nkx::ui::window_state m_window{.bounds = {10, 10, 740, 480}};
        nkx::ui::list_state m_list; // the list's selection and sorting, kept by us
        std::vector<contact> m_contacts = {
            {.name = "Ada Lovelace", .city = "London", .group = 2, .prefers = channel::email, .favorite = true},
            {.name = "Alan Turing", .city = "Manchester", .group = 2},
            {.name = "Grace Hopper", .city = "New York", .group = 1, .prefers = channel::phone},
            {.name = "Edsger Dijkstra", .city = "Rotterdam", .group = 1},
            {.name = "Margaret Hamilton", .city = "Paoli", .group = 0, .favorite = true},
        };
        bool m_locked = false;
        std::string m_user = "ada";
        std::string m_password = "secret";
        bool m_remember = true;
        std::string m_folder = "~/contacts";
        std::string m_applied;
        int m_applies = 0;
};

SDLPP_MAIN(chapter_app)
