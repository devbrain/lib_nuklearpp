/**
 * @file 11_menus_and_keyboard.cc
 * @brief Tutorial, chapter 11: the toolkit's menus, mnemonics, shortcuts, the keyboard focus and Tab
 *
 * See docs/tutorial/11-menus-and-keyboard.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <cctype>
#include <string>

namespace {
    // Each shortcut is declared once: take_key() takes it, and the menu item shows it
    constexpr nkx::ui::keys new_keys = "Ctrl+N";
    constexpr nkx::ui::keys name_keys = "F2";
    constexpr nkx::ui::keys upper_keys = "Ctrl+U";

    // The View > Case radio group's values
    enum : int { as_typed, upper_case, lower_case };

    std::string with_case(std::string text, int how) {
        for (char& c : text) {
            const auto u = static_cast<unsigned char>(c);
            if (how == upper_case) {
                c = static_cast<char>(std::toupper(u));
            } else if (how == lower_case) {
                c = static_cast<char>(std::tolower(u));
            }
        }
        return text;
    }
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 11: menus and the keyboard", .width = 720, .height = 480}) {
        }

    protected:
        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            // An application-wide shortcut: taken at the frame's top level, outside every window, it works
            // whichever window has the keyboard
            if (nkx::ui::take_key(ui, new_keys)) {
                new_card();
            }
            // (Notes first: the window built last comes up active, and the card should have the keyboard)
            notes_window(ui);
            card_window(ui);
        }

    private:
        void card_window(nkx::ui::context& ui) {
            nkx_ui_window(ui, "card", m_card, {.title = "Greeting card", .menu_bar = true, .sizable = true}) {
                menu_bar(ui);

                // This window's own shortcuts: only while it has the keyboard (not while Notes is active)
                if (nkx::ui::has_keyboard(ui)) {
                    if (nkx::ui::take_key(ui, name_keys)) {
                        go_to_name(ui);
                    }
                    if (nkx::ui::take_key(ui, upper_keys)) {
                        m_case = upper_case; // as the View > Case > Upper Case item does
                        m_last = "Upper Case (Ctrl+U)";
                    }
                }

                // Focusable controls, in Tab order: the order they are built in. "&Name:" puts the mnemonic on
                // the label; Alt+N focuses the field after it.
                nkx_row(ui, 26, nkx::px(80), nkx::fill) {
                    nkx::ui::label(ui, "&Name:");
                    nkx::ui::edit(ui, "name", m_name);
                }
                nkx_row(ui, 26, nkx::px(80), nkx::fill) {
                    nkx::ui::label(ui, "&Message:");
                    nkx::ui::edit(ui, "message", m_message);
                }
                nkx_row(ui, 28, 3) {
                    nkx::ui::checkbox(ui, "&Signed", m_signed);
                    if (nkx::ui::button(ui, "&Clear")) {
                        new_card();
                    }
                    if (nkx::ui::button(ui, "&Go to Name")) {
                        go_to_name(ui);
                    }
                }

                // The preview, with a context menu: a right click on it opens the menu
                nkx_row(ui, 60, 1) {
                    const std::string text = "Dear " + m_name + ", " + m_message + (m_signed ? " -- Me" : "");
                    const auto preview = nkx::label_wrap(ui, with_case(text, m_case));
                    nkx_ui_context_menu(ui, "preview", preview.bounds) {
                        case_items(ui);
                        nkx::ui::menu_separator(ui);
                        if (nkx::ui::menu_item(ui, "C&lear")) {
                            new_card();
                        }
                    }
                }

                nkx_row(ui, 20, 1) {
                    nkx::label(ui, "Last command: ", m_last);
                }
                nkx_row(ui, 20, 1) {
                    const char* focus = nkx::ui::has_focus(ui, "name")      ? "the name field"
                                        : nkx::ui::has_focus(ui, "message") ? "the message field"
                                                                            : "something else";
                    nkx::label(ui, "Focus: ", focus, nkx::ui::has_keyboard(ui) ? " (keyboard here)" : "");
                }
            }
        }

        void menu_bar(nkx::ui::context& ui) {
            // In a window with `.menu_bar = true`, the bar goes in the frame's row under the caption
            nkx_ui_menubar(ui) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
                        new_card();
                    }
                    nkx_ui_submenu(ui, "&Recent") {
                        if (nkx::ui::menu_item(ui, "&1 Birthday")) {
                            m_message = "happy birthday!";
                            m_last = "Recent: Birthday";
                        }
                        if (nkx::ui::menu_item(ui, "&2 Thank you")) {
                            m_message = "thank you for everything.";
                            m_last = "Recent: Thank you";
                        }
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit")) {
                        quit();
                    }
                }
                nkx_ui_menu(ui, "&Edit") {
                    if (nkx::ui::menu_item(ui, "Go to &Name", {.shortcut = name_keys})) {
                        go_to_name(ui);
                    }
                    // Grayed while there is nothing to clear
                    if (nkx::ui::menu_item(ui, "Clear &Message", {.disabled = m_message.empty()})) {
                        m_message.clear();
                        m_last = "Clear Message";
                    }
                }
                nkx_ui_menu(ui, "&View") {
                    // A check item flips the bool; the check box above shows the same variable
                    nkx::ui::menu_check(ui, "&Signed", m_signed);
                    nkx_ui_submenu(ui, "&Case") {
                        case_items(ui);
                    }
                    nkx::ui::menu_separator(ui);
                    nkx::ui::menu_check(ui, "N&otes Window", m_notes_open);
                }
            }
        }

        /// The Case radio items, used by the View menu and the context menu alike
        void case_items(nkx::ui::context& ui) {
            nkx::ui::menu_radio(ui, "&As Typed", m_case, as_typed);
            nkx::ui::menu_radio(ui, "&Upper Case", m_case, upper_case, {.shortcut = upper_keys});
            nkx::ui::menu_radio(ui, "&Lower Case", m_case, lower_case);
        }

        void notes_window(nkx::ui::context& ui) {
            // A second window, to see the keyboard move between windows: click it, and F2 no longer works in the
            // card (Ctrl+N still does: it is application-wide)
            nkx_ui_window(ui, "notes", m_notes_open, m_notes, {.title = "Notes"}) {
                nkx_row(ui, 26, 1) {
                    nkx::ui::edit(ui, "note", m_note);
                }
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, nkx::ui::has_keyboard(ui) ? "Keyboard: here" : "Keyboard: elsewhere");
                }
            }
        }

        void go_to_name(nkx::ui::context& ui) {
            nkx::ui::set_focus(ui, "name"); // from the next frame on
            m_last = "Go to Name";
        }

        void new_card() {
            m_name.clear();
            m_message.clear();
            m_last = "New";
        }

        nkx::ui::window_state m_card{.bounds = {20, 20, 440, 300}};
        nkx::ui::window_state m_notes{.bounds = {480, 40, 220, 120}};
        bool m_notes_open = true;
        std::string m_name = "Ada";
        std::string m_message = "see you on Friday.";
        std::string m_note;
        std::string m_last = "(none)";
        bool m_signed = true;
        int m_case = as_typed;
};

SDLPP_MAIN(chapter_app)
