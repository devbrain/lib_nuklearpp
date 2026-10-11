/**
 * @file 13_dialogs.cc
 * @brief Tutorial, chapter 13: modals, dialogs with OK and Cancel, Enter and Escape, a "Save changes?" message box
 * and the file selector
 *
 * See docs/tutorial/13-dialogs.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {
    constexpr nkx::ui::keys new_keys = "Ctrl+N";
    constexpr nkx::ui::keys open_keys = "Ctrl+O";
    constexpr nkx::ui::keys find_keys = "Ctrl+F";

    /// What to do once the "Save changes?" question is answered
    enum class then_do { nothing, new_document, open_document, quit };
}

class chapter_app : public examples::app {
    public:
        // Escape belongs to the dialogs here: it never quits the program
        chapter_app()
            : app({.title = "Chapter 13: dialogs", .width = 720, .height = 480, .escape_quits = false}) {
        }

    protected:
        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            document_window(ui);
            // Modals belong at the frame's top level, after the windows
            save_changes_box(ui);
            open_dialog(ui);
            rename_dialog(ui);
            find_dialog(ui);
            about_box(ui);
        }

    private:
        void document_window(nkx::ui::context& ui) {
            nkx_ui_window(ui, "document", m_document,
                          {.title = m_title, .buttons = nkx::ui::caption_buttons::close, .menu_bar = true,
                           .sizable = true}) {
                menu_bar(ui);
                // The window's shortcuts; while a dialog is open, this window takes no keys at all
                if (nkx::ui::has_keyboard(ui)) {
                    if (nkx::ui::take_key(ui, new_keys)) {
                        ask_then(then_do::new_document);
                    }
                    if (nkx::ui::take_key(ui, open_keys)) {
                        ask_then(then_do::open_document);
                    }
                    if (nkx::ui::take_key(ui, find_keys)) {
                        m_find_open = true;
                    }
                }
                nkx_row(ui, nkx::remaining_height(ui) - 30, 1) {
                    if (nkx::ui::edit(ui, "text", m_text, {.flags = nkx::edit_box}).changed) {
                        m_dirty = true;
                    }
                }
                nkx_row(ui, 20, 1) {
                    nkx::label(ui, m_dirty ? "Modified. " : "", m_status);
                }
            }
            // The close button asks first, as Exit does
            if (m_document.closed) {
                ask_then(then_do::quit);
            }
        }

        void menu_bar(nkx::ui::context& ui) {
            nkx_ui_menubar(ui) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
                        ask_then(then_do::new_document);
                    }
                    // "..." after an item: it opens a dialog, as on Windows
                    if (nkx::ui::menu_item(ui, "&Open...", {.shortcut = open_keys})) {
                        ask_then(then_do::open_document);
                    }
                    if (nkx::ui::menu_item(ui, "&Save", {.disabled = !m_dirty})) {
                        m_dirty = false;
                        m_status = "Saved (pretend).";
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit")) {
                        ask_then(then_do::quit);
                    }
                }
                nkx_ui_menu(ui, "&Edit") {
                    if (nkx::ui::menu_item(ui, "&Rename...")) {
                        m_new_title = m_title; // the dialog edits a copy: Cancel leaves the title alone
                        m_rename_open = true;
                    }
                    if (nkx::ui::menu_item(ui, "&Find...", {.shortcut = find_keys})) {
                        m_find_open = true;
                    }
                }
                nkx_ui_menu(ui, "&Help") {
                    if (nkx::ui::menu_item(ui, "&About...")) {
                        nkx::ui::open_modal(ui, "About"); // the name form: the toolkit keeps the open flag
                    }
                }
            }
        }

        /// Runs `action` now, or after asking about unsaved changes
        void ask_then(then_do action) {
            if (m_dirty) {
                m_after_asking = action;
            } else {
                run(action);
            }
        }

        void run(then_do action) {
            switch (action) {
                case then_do::new_document:
                    m_text.clear();
                    m_title = "Untitled";
                    m_dirty = false;
                    m_status = "New document.";
                    break;
                case then_do::open_document: m_open_shown = true; break;
                case then_do::quit: quit(); break;
                case then_do::nothing: break;
            }
        }

        void save_changes_box(nkx::ui::context& ui) {
            if (m_after_asking == then_do::nothing) {
                return; // not asking: don't call it at all
            }
            // Called every frame while asking; it returns the answer in the frame a button is pressed
            if (const auto answer = nkx::ui::message_box(ui, "save changes", "Save the changes to \"" + m_title + "\"?",
                                                         {.title = "Chapter 13",
                                                          .icon = nkx::ui::message_icon::question,
                                                          .buttons = nkx::ui::message_buttons::yes_no_cancel})) {
                const then_do action = m_after_asking;
                m_after_asking = then_do::nothing;
                if (*answer == nkx::ui::message_answer::cancel) {
                    m_status = "Cancelled.";
                    return;
                }
                if (*answer == nkx::ui::message_answer::yes) {
                    m_status = "Saved (pretend).";
                }
                m_dirty = false;
                run(action);
            }
        }

        void open_dialog(nkx::ui::context& ui) {
            // A whole dialog: a directory list, a name field, file types, OK and Cancel. It reopens where it was.
            if (const auto path = nkx::ui::file_selector(ui, "open", m_open_shown,
                                                         {.title = "Open",
                                                          .filters = {{"Text files", "*.txt;*.md"},
                                                                      {"All files", "*"}}})) {
                std::ifstream in(*path, std::ios::binary);
                m_text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
                m_title = path->filename().string();
                m_dirty = false;
                m_status = "Opened " + path->string();
            }
        }

        void rename_dialog(nkx::ui::context& ui) {
            // A dialog shown while m_rename_open is true; it starts with the focus in the title field
            nkx_ui_dialog(ui, "Rename", m_rename_open, {.client_size = {300, 80}, .initial_focus = "title"}) {
                nkx_row(ui, 26, nkx::px(50), nkx::fill) {
                    nkx::ui::label(ui, "&Title:");
                    nkx::ui::edit(ui, "title", m_new_title);
                }
                nkx_row(ui, 10, 1) {} // a little room above the buttons
                // OK is grayed (and Enter does nothing) while the title is empty; Escape is Cancel
                if (const auto pressed = nkx::ui::dialog_buttons(ui, {{"OK", m_new_title.empty()}, {"Cancel"}})) {
                    if (*pressed == 0) {
                        m_title = m_new_title;
                        m_status = "Renamed.";
                    }
                    m_rename_open = false; // the application closes the dialog when it has its answer
                }
            }
        }

        void find_dialog(nkx::ui::context& ui) {
            // A dialog with buttons of its own: Enter finds the next match and leaves the dialog open
            nkx_ui_dialog(ui, "Find", m_find_open, {.size = {360, 110}, .initial_focus = "what"}) {
                nkx_row(ui, 26, nkx::px(80), nkx::fill, nkx::px(90)) {
                    nkx::ui::label(ui, "Fi&nd what:");
                    nkx::ui::edit(ui, "what", m_find_what);
                    // The default button: Enter presses it, unless another button has the focus
                    if (nkx::ui::button(ui, "Find &Next", {.is_default = true})) {
                        find_next();
                    }
                }
                nkx_row(ui, 26, nkx::px(80), nkx::fill, nkx::px(90)) {
                    nkx::label(ui, "");
                    nkx::label(ui, m_found);
                    if (nkx::ui::button(ui, "Close") || nkx::ui::dialog_escape(ui)) {
                        m_find_open = false;
                    }
                }
            }
        }

        void about_box(nkx::ui::context& ui) {
            // A plain modal, in the name form (open_modal() opened it); Escape and its close button close it
            nkx_ui_modal(ui, "About", {.size = {300, 150}, .title = "About Chapter 13"}) {
                nkx_row(ui, 60, 1) {
                    nkx::label_wrap(ui, "A tutorial program: modals, dialogs, message boxes and a file selector.");
                }
                nkx_row(ui, 28, nkx::fill, nkx::px(80), nkx::fill) {
                    nkx::label(ui, "");
                    if (nkx::ui::button(ui, "OK")) {
                        nkx::ui::close_modal(ui, "About");
                    }
                    nkx::label(ui, "");
                }
            }
        }

        void find_next() {
            if (m_find_what.empty()) {
                return;
            }
            std::size_t at = m_text.find(m_find_what, m_find_from);
            if (at == std::string::npos) {
                at = m_text.find(m_find_what); // wrap around
            }
            m_found = at == std::string::npos ? "Not found." : "Found at " + std::to_string(at) + ".";
            m_find_from = at == std::string::npos ? 0 : at + 1;
        }

        nkx::ui::window_state m_document{.bounds = {20, 20, 680, 440}};
        std::string m_title = "Untitled";
        std::string m_text = "Edit this text, then choose File > New:\nthe program asks whether to save it.\n";
        std::string m_status = "Ready.";
        bool m_dirty = false;
        then_do m_after_asking = then_do::nothing;
        bool m_open_shown = false;
        bool m_rename_open = false;
        std::string m_new_title;
        bool m_find_open = false;
        std::string m_find_what;
        std::string m_found;
        std::size_t m_find_from = 0;
};

SDLPP_MAIN(chapter_app)
