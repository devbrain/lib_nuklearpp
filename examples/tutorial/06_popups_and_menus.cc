/**
 * @file 06_popups_and_menus.cc
 * @brief Tutorial, chapter 6: a menu bar, popups, context menus, tooltips and a dropdown
 *
 * See docs/tutorial/06-popups-and-menus.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

class popups_app : public examples::app {
    public:
        popups_app()
            : app({.title = "Chapter 6: popups, menus and tooltips", .width = 560, .height = 440}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            constexpr auto flags = nkx::window_flags::title | nkx::window_flags::border |
                                   nkx::window_flags::movable | nkx::window_flags::scalable;
            nkx_window(ctx, "Contacts", nkx::rect(20, 20, 400, 400), flags) {
                menu_bar(ctx);
                contact_list(ctx);
                tag_color(ctx);
                popups(ctx);
            }
        }

    private:
        struct contact {
            std::string name;
            std::string email;
        };

        // The menu bar: first in the window, so it stays at the top while the rest scrolls
        void menu_bar(nkx::context_ref ctx) {
            nkx_menubar(ctx) {
                nkx_row(ctx, 25, nkx::px(45), nkx::px(45), nkx::px(45)) {
                    nkx_menu(ctx, {160, 0}, "File") {
                        nkx_grid(ctx, 25, 1) {
                            if (nkx::menu_item(ctx, "New contact")) {
                                m_contacts.push_back({"New contact " + std::to_string(++m_added), "new@example.com"});
                            }
                            if (nkx::menu_item(ctx, "Clear all...")) {
                                m_confirm_clear = true; // the "..." means: a question follows
                            }
                            if (nkx::menu_item(ctx, "Quit")) {
                                quit();
                            }
                        }
                    }
                    nkx_menu(ctx, {160, 0}, "View") {
                        nkx_row(ctx, 25, 1) {
                            // Any widget works in a menu; a check box doesn't close it by itself
                            if (nkx::checkbox(ctx, m_show_email, "Show e-mail")) {
                                nkx::close_menu(ctx);
                            }
                        }
                    }
                    nkx_menu(ctx, {160, 0}, "Help") {
                        nkx_row(ctx, 25, 1) {
                            if (nkx::menu_item(ctx, "About...")) {
                                m_show_about = true;
                            }
                        }
                    }
                }
            }
        }

        // The list: each row has a tooltip and a right-click menu of its own
        void contact_list(nkx::context_ref ctx) {
            // The list isn't changed inside the loop that walks it: the menus remember what to do, done after it
            std::optional<std::size_t> to_copy;
            std::optional<std::size_t> to_delete;
            for (std::size_t i = 0; i < m_contacts.size(); ++i) {
                const contact& c = m_contacts[i];
                nkx::rect row_bounds;
                nkx_row(ctx, 24, 1) {
                    const auto row = m_show_email ? nkx::selectable(ctx, m_selected, i, c.name, " <", c.email, ">")
                                                  : nkx::selectable(ctx, m_selected, i, c.name);
                    row_bounds = row.bounds;
                    if (row.hovered) {
                        nkx::tooltip(ctx, c.email);
                    }
                }
                nkx_context_menu(ctx, {150, 120}, row_bounds) {
                    nkx_grid(ctx, 25, 1) {
                        if (nkx::menu_item(ctx, "Duplicate")) {
                            to_copy = i;
                        }
                        if (nkx::menu_item(ctx, "Delete")) {
                            to_delete = i;
                        }
                    }
                }
            }
            if (to_copy) {
                m_contacts.push_back(m_contacts[*to_copy]);
            }
            if (to_delete) {
                m_contacts.erase(m_contacts.begin() + static_cast<std::ptrdiff_t>(*to_delete));
            }
        }

        // A dropdown: a header showing a value, and a popup with any widgets to change it
        void tag_color(nkx::context_ref ctx) {
            nkx_row(ctx, 28, nkx::px(80), nkx::px(120), nkx::fill) {
                nkx::label(ctx, "Tag color:");
                nkx_dropdown(ctx, {200, 220}, m_tag_color) {
                    nkx_row(ctx, 150, 1) {
                        nkx::color_picker(ctx, m_tag_color);
                    }
                    nkx_row(ctx, 25, 1) {
                        (void)nkx::menu_item(ctx, "Done"); // a menu item closes a dropdown, as it closes a menu
                    }
                }
                // A tooltip with rows of widgets in it, left of the mouse (its top-right corner at the mouse)
                if (nkx::label(ctx, nkx::align::right, "(?)").hovered) {
                    nkx_tooltip_panel(ctx, {.anchor = nkx::tooltip_anchor::top_right}, 300) {
                        nkx_row(ctx, 20, 1) {
                            nkx::label(ctx, "Right-click a contact for its menu.");
                        }
                        nkx_row(ctx, 20, 1) {
                            nkx::label(ctx, m_tag_color, "Contacts: ", m_contacts.size());
                        }
                    }
                }
            }
        }

        // The popups: shown while their bool is true
        void popups(nkx::context_ref ctx) {
            nkx_popup(ctx, {.flags = nkx::popup_flags::title | nkx::popup_flags::closable}, m_show_about, "About",
                      {40, 60, 300, 120}) {
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Contacts 1.0");
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "A nuklearpp tutorial program.");
                }
            }
            nkx_popup(ctx, {.flags = nkx::popup_flags::title, .fit_height = true}, m_confirm_clear, "Clear all",
                      {40, 60, 300, 200}) {
                nkx_row(ctx, 25, 1) {
                    nkx::label(ctx, "Remove all ", m_contacts.size(), " contacts?");
                }
                nkx_row(ctx, 28, 2) {
                    if (nkx::button(ctx, "Yes")) {
                        m_contacts.clear();
                        m_confirm_clear = false; // closes the popup
                    }
                    if (nkx::button(ctx, "No")) {
                        m_confirm_clear = false;
                    }
                }
            }
        }

        std::vector<contact> m_contacts{{"Ada Lovelace", "ada@engine.org"},
                                        {"Charles Babbage", "charles@engine.org"},
                                        {"Grace Hopper", "grace@navy.mil"},
                                        {"Alan Turing", "alan@bletchley.uk"}};
        std::size_t m_selected = 0;
        int m_added = 0;
        bool m_show_email = false;
        bool m_show_about = false;
        bool m_confirm_clear = false;
        nkx::color m_tag_color{230, 120, 40};
};

SDLPP_MAIN(popups_app)
