/**
 * @file 16_notepad.cc
 * @brief Tutorial, chapter 16: a small notepad built from the earlier chapters' parts: a framed window with a menu
 * bar, a toolbar and a status bar, a text editor with undo and the clipboard, files opened and saved through the
 * file selector, and a "save changes?" question before anything would lose the text
 *
 * See docs/tutorial/16-notepad.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace {
    // The shortcuts, declared once: taken with take_key() and shown by the menu items (chapter 11)
    constexpr nkx::ui::keys new_keys = "Ctrl+N";
    constexpr nkx::ui::keys open_keys = "Ctrl+O";
    constexpr nkx::ui::keys save_keys = "Ctrl+S";
    constexpr nkx::ui::keys save_as_keys = "Ctrl+Shift+S";
    constexpr nkx::ui::keys help_keys = "F1";

    constexpr std::string_view welcome = "Welcome to the notepad of chapter 16.\n"
                                         "\n"
                                         "Type here, then try File > Save, or File > New to see the question\n"
                                         "a changed text brings up.\n";

    /// The byte offset of glyph `index` in UTF-8 `text` (Nuklear's editor counts glyphs, std::string bytes)
    std::size_t byte_offset(std::string_view text, int index) {
        int glyph = 0;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if ((static_cast<unsigned char>(text[i]) & 0xC0u) != 0x80u) {
                if (glyph == index) {
                    return i;
                }
                ++glyph;
            }
        }
        return text.size();
    }

    /// Where the cursor is, as a status bar shows it, and how many lines there are
    struct position {
        int line = 1;
        int column = 1;
        int lines = 1;
    };

    position where(std::string_view text, int cursor) {
        position p;
        int glyph = 0;
        for (const char c : text) {
            if ((static_cast<unsigned char>(c) & 0xC0u) == 0x80u) {
                continue; // (a glyph's continuation byte)
            }
            const bool before = glyph++ < cursor;
            if (c == '\n') {
                ++p.lines;
                if (before) {
                    ++p.line;
                    p.column = 1;
                }
            } else if (before) {
                ++p.column;
            }
        }
        return p;
    }
}

class notepad_app : public examples::app {
    public:
        notepad_app()
            // Escape is a key like any other here, not "quit" (the examples' default)
            : app({.title = "Chapter 16: a notepad", .width = 760, .height = 520, .escape_quits = false}) {
            m_frame.show = nkx::ui::show_state::maximized; // the notepad fills the SDL window
        }

        /// The SDL window's close button: ask first, as File > Exit does (examples::app would quit at once)
        void on_quit_requested() override {
            request(action::exit);
        }

    protected:
        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            // Application-wide shortcuts, taken at the frame's top level (chapter 11); not while a dialog is up
            if (!nkx::ui::any_modal_open(ui)) {
                shortcuts(ui);
            }
            main_window(ui);
            // The modals come after the windows (chapter 13)
            dialogs(ui);
        }

    private:
        /// What a "save changes?" question stands between: the command waits until it is answered
        enum class action { none, new_file, open, exit };

        // ------------------------------------------------------------------------------------- the window

        void main_window(nkx::ui::context& ui) {
            const std::string title = (m_path ? m_path->filename().string() : std::string("Untitled")) +
                                      (m_dirty ? "*" : "") + " - Notepad";
            // A framed window with a menu bar row (chapter 10), maximized to the work area: the whole SDL window
            nkx_ui_window(ui, "notepad", m_frame, {.title = title, .menu_bar = true, .movable = false}) {
                menu_bar(ui);
                toolbar(ui);
                editor(ui);
                status_bar(ui);
            }
            // Its close button and Alt+F4 are only reported (chapter 10)
            if (m_frame.closed) {
                request(action::exit);
            }
        }

        void menu_bar(nkx::ui::context& ui) {
            // The toolkit's menus, with mnemonics and shortcut texts (chapter 11)
            nkx_ui_menubar(ui) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
                        request(action::new_file);
                    }
                    if (nkx::ui::menu_item(ui, "&Open...", {.shortcut = open_keys})) {
                        request(action::open);
                    }
                    if (nkx::ui::menu_item(ui, "&Save", {.shortcut = save_keys})) {
                        (void)save();
                    }
                    if (nkx::ui::menu_item(ui, "Save &As...", {.shortcut = save_as_keys})) {
                        m_saving_as = true;
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit\tAlt+F4")) {
                        request(action::exit);
                    }
                }
                nkx_ui_menu(ui, "&Edit") {
                    // The text field takes Ctrl+Z, Ctrl+X... itself: these items show the keys and do the same
                    const bool selection = has_selection();
                    if (nkx::ui::menu_item(ui, "&Undo\tCtrl+Z")) {
                        edited([&] { m_editor->undo(); });
                    }
                    if (nkx::ui::menu_item(ui, "&Redo\tCtrl+Y")) {
                        edited([&] { m_editor->redo(); });
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "Cu&t\tCtrl+X", {.disabled = !selection})) {
                        cut();
                    }
                    if (nkx::ui::menu_item(ui, "&Copy\tCtrl+C", {.disabled = !selection})) {
                        copy();
                    }
                    if (nkx::ui::menu_item(ui, "&Paste\tCtrl+V", {.disabled = !SDL_HasClipboardText()})) {
                        paste();
                    }
                    if (nkx::ui::menu_item(ui, "De&lete\tDel", {.disabled = !selection})) {
                        edited([&] { m_editor->cut(); }); // (cut() deletes; the clipboard is ours to fill)
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "Select &All\tCtrl+A")) {
                        m_editor->select_all();
                        m_refocus = true;
                    }
                }
                nkx_ui_menu(ui, "&Help") {
                    if (nkx::ui::menu_item(ui, "&About Notepad", {.shortcut = help_keys})) {
                        m_about = true;
                    }
                }
            }
        }

        void toolbar(nkx::ui::context& ui) {
            // Toolbar buttons don't take the focus (chapter 12): the text keeps the keyboard
            nkx_ui_toolbar(ui) {
                if (nkx::ui::tool_button(ui, "New", {.tooltip = "A new document (Ctrl+N)"})) {
                    request(action::new_file);
                }
                if (nkx::ui::tool_button(ui, "Open", {.tooltip = "Open a file (Ctrl+O)"})) {
                    request(action::open);
                }
                if (nkx::ui::tool_button(ui, "Save", {.disabled = !m_dirty, .tooltip = "Save (Ctrl+S)"})) {
                    (void)save();
                }
                nkx::ui::tool_separator(ui);
                if (nkx::ui::tool_button(ui, "Undo", {.tooltip = "Undo (Ctrl+Z)"})) {
                    edited([&] { m_editor->undo(); });
                }
                nkx::ui::tool_separator(ui);
                const bool selection = has_selection();
                if (nkx::ui::tool_button(ui, "Cut", {.disabled = !selection})) {
                    cut();
                }
                if (nkx::ui::tool_button(ui, "Copy", {.disabled = !selection})) {
                    copy();
                }
                if (nkx::ui::tool_button(ui, "Paste", {.disabled = !SDL_HasClipboardText()})) {
                    paste();
                }
            }
        }

        void editor(nkx::ui::context& ui) {
            // The text: a multi-line field over an nkx::text_editor, which keeps an undo history (chapter 5)
            const float height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
            nkx_row(ui, height, 1) {
                // (`focus` gives it the keyboard back after a command from the menus or the toolbar)
                const nkx::edit_result r =
                    nkx::edit(ui, {.flags = nkx::edit_box, .focus = std::exchange(m_refocus, false)}, *m_editor);
                if (r.changed) {
                    m_dirty = true;
                }
            }
        }

        void status_bar(nkx::ui::context& ui) {
            // The window's last row (chapter 12): what happened, where the cursor is, how long the text is
            const position p = where(m_editor->text(), m_editor->native().cursor);
            nkx_ui_status_bar(ui) {
                nkx::ui::status_section(ui, m_status);
                nkx::ui::status_section(ui, "Ln " + std::to_string(p.line) + ", Col " + std::to_string(p.column), 120);
                nkx::ui::status_section(ui, std::to_string(p.lines) + (p.lines == 1 ? " line" : " lines"), 90);
            }
        }

        void shortcuts(nkx::ui::context& ui) {
            if (nkx::ui::take_key(ui, new_keys)) {
                request(action::new_file);
            }
            if (nkx::ui::take_key(ui, open_keys)) {
                request(action::open);
            }
            if (nkx::ui::take_key(ui, save_keys)) {
                (void)save();
            }
            if (nkx::ui::take_key(ui, save_as_keys)) {
                m_saving_as = true;
            }
            if (nkx::ui::take_key(ui, help_keys)) {
                m_about = true;
            }
        }

        // ------------------------------------------------------------------------------------- the dialogs

        void dialogs(nkx::ui::context& ui) {
            // "Save changes?": asked while m_asking; the command waits in m_pending (chapter 13)
            if (m_asking) {
                const std::string text = "Do you want to save the changes to " +
                                         (m_path ? m_path->filename().string() : std::string("Untitled")) + "?";
                if (const auto answer = nkx::ui::message_box(ui, "save changes", text,
                                                             {.title = "Notepad",
                                                              .icon = nkx::ui::message_icon::warning,
                                                              .buttons = nkx::ui::message_buttons::yes_no_cancel})) {
                    m_asking = false;
                    switch (*answer) {
                        case nkx::ui::message_answer::yes:
                            if (save()) {
                                run(std::exchange(m_pending, action::none));
                            } // (else Save As is up: the command runs once it saves)
                            break;
                        case nkx::ui::message_answer::no:
                            run(std::exchange(m_pending, action::none));
                            break;
                        default:
                            m_pending = action::none; // Cancel: nothing happens
                            break;
                    }
                }
            }

            // The file selector, for Open and for Save As (chapter 13)
            const std::vector<nkx::ui::file_filter> filters{{"Text files (*.txt)", "*.txt"}, {"All files", "*"}};
            if (const auto path = nkx::ui::file_selector(ui, "open", m_opening,
                                                         {.title = "Open", .filters = filters})) {
                load(*path);
            }
            if (m_saving_as) {
                if (const auto path = nkx::ui::file_selector(ui, "save as", m_saving_as,
                                                             {.title = "Save As", .filters = filters,
                                                              .must_exist = false})) {
                    if (write(*path)) {
                        run(std::exchange(m_pending, action::none));
                    }
                } else if (!m_saving_as) {
                    m_pending = action::none; // cancelled: so is the command that waited for it
                }
            }

            if (m_about) {
                if (nkx::ui::message_box(ui, "about",
                                         "Notepad\n\nThe last program of the nuklearpp tutorial: a text editor made "
                                         "of a framed window, menus, a toolbar, a status bar and dialogs.",
                                         {.title = "About Notepad", .icon = nkx::ui::message_icon::info})) {
                    m_about = false;
                }
            }

            if (!m_error.empty()) {
                if (nkx::ui::message_box(ui, "error", m_error,
                                         {.title = "Notepad", .icon = nkx::ui::message_icon::error})) {
                    m_error.clear();
                }
            }
        }

        // ------------------------------------------------------------------------------------- the commands

        /// Runs a command that would drop the text, after asking if the text has changes
        void request(action a) {
            if (m_dirty) {
                m_pending = a;
                m_asking = true;
            } else {
                run(a);
            }
        }

        void run(action a) {
            switch (a) {
                case action::new_file:
                    reset("", std::nullopt);
                    m_status = "New document";
                    break;
                case action::open:
                    m_opening = true;
                    break;
                case action::exit:
                    quit();
                    break;
                case action::none:
                    break;
            }
        }

        /// Saves to the file the text came from; without one, opens Save As and returns false
        bool save() {
            if (!m_path) {
                m_saving_as = true;
                return false;
            }
            return write(*m_path);
        }

        bool write(const std::filesystem::path& path) {
            std::ofstream out(path, std::ios::binary);
            const std::string_view text = m_editor->text();
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            if (!out) {
                m_error = "Can't write " + path.string() + ".";
                return false;
            }
            m_path = path;
            m_dirty = false;
            m_status = "Saved " + path.filename().string();
            return true;
        }

        void load(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            if (!in) {
                m_error = "Can't read " + path.string() + ".";
                return;
            }
            reset(text.str(), path);
            m_status = "Opened " + path.filename().string();
        }

        /// A new editor for a new text: its undo history starts empty (the editor isn't copyable, hence the pointer)
        void reset(std::string_view text, std::optional<std::filesystem::path> path) {
            m_editor = std::make_unique<nkx::text_editor>(text);
            m_path = std::move(path);
            m_dirty = false;
            m_refocus = true;
        }

        // ------------------------------------------------------------------------------------- editing

        /// A change made from a menu or the toolbar: the text is changed, and the field gets the keyboard back
        template<typename Change>
        void edited(Change&& change) {
            const std::string before(m_editor->text());
            std::forward<Change>(change)();
            if (m_editor->text() != before) {
                m_dirty = true;
            }
            m_refocus = true;
        }

        [[nodiscard]] bool has_selection() const {
            const nk_text_edit& state = m_editor->native();
            return state.select_start != state.select_end;
        }

        [[nodiscard]] std::string selected_text() const {
            const nk_text_edit& state = m_editor->native();
            const std::string_view text = m_editor->text();
            const std::size_t from = byte_offset(text, std::min(state.select_start, state.select_end));
            const std::size_t to = byte_offset(text, std::max(state.select_start, state.select_end));
            return std::string(text.substr(from, to - from));
        }

        // The clipboard is SDL's (the text field's Ctrl+C, Ctrl+X and Ctrl+V use it too)
        void copy() {
            (void)SDL_SetClipboardText(selected_text().c_str());
            m_refocus = true;
        }

        void cut() {
            copy();
            edited([&] { m_editor->cut(); });
        }

        void paste() {
            if (char* text = SDL_GetClipboardText()) {
                const std::string pasted(text);
                SDL_free(text);
                edited([&] { m_editor->paste(pasted); });
            }
        }

        std::unique_ptr<nkx::text_editor> m_editor = std::make_unique<nkx::text_editor>(welcome);
        std::optional<std::filesystem::path> m_path;  // the file the text came from; none: "Untitled"
        bool m_dirty = false;                          // changed since it was opened or saved
        bool m_refocus = true;                         // give the text field the keyboard in the next frame
        action m_pending = action::none;               // the command waiting for "save changes?"
        bool m_asking = false;
        bool m_opening = false;
        bool m_saving_as = false;
        bool m_about = false;
        std::string m_error;
        std::string m_status = "Ready";
        nkx::ui::window_state m_frame;
};

SDLPP_MAIN(notepad_app)
