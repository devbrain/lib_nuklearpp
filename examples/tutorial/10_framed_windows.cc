/**
 * @file 10_framed_windows.cc
 * @brief Tutorial, chapter 10: framed windows (options, state, events, the bool& open form, the system menu) and a
 * taskbar made of a bar and window_list()
 *
 * See docs/tutorial/10-framed-windows.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <array>
#include <deque>
#include <iterator>
#include <list>
#include <string>
#include <utility>
#include <vector>

namespace {
    using nkx::ui::caption_buttons;
    constexpr auto all_buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
    constexpr float taskbar_height = 32;

    /// A document window the user opened with "New": its name is its identity, its state its place
    struct document {
        std::string name;
        nkx::ui::window_state state;
    };

    /// The Notes window's system menu: the toolkit's commands, and one item of the application's
    constexpr int clear_notes = 1;
    constexpr std::array<nkx::ui::system_menu_item, 6> notes_menu{{
        {.text = "&Restore", .command = nkx::ui::system_command::restore},
        {.text = "&Move", .command = nkx::ui::system_command::move},
        {.text = "Mi&nimize", .command = nkx::ui::system_command::minimize},
        {.separator = true},
        {.text = "C&lear the Notes", .id = clear_notes},
        {.text = "&Close\tAlt+F4", .command = nkx::ui::system_command::close},
    }};
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 10: framed windows", .width = 800, .height = 560}) {
        }

    protected:
        void build(nkx::context_ref) override {
            nkx::ui::context& ui = toolkit();
            // The desktop less the taskbar: maximized windows fill it, icons line up at its bottom
            const nkx::rect screen = ui.viewport();
            ui.set_work_area(nkx::rect(screen.x, screen.y, screen.w, screen.h - taskbar_height));

            editor(ui);
            notes(ui);
            palette(ui);
            documents(ui);
            taskbar(ui, screen);
        }

    private:
        /// A main window: the application owns its state, and it can do everything a frame can
        void editor(nkx::ui::context& ui) {
            nkx_ui_window(ui, "editor", m_editor,
                          {.title = "Editor", .buttons = all_buttons, .system_box = true, .sizable = true,
                           .min_size = {220, 140}, .minimize = nkx::ui::on_minimize::icon}) {
                nkx_row(ui, 22, 1) {
                    nkx::label(ui, "Drag the caption or a border.");
                }
                nkx_row(ui, 28, 3) {
                    nkx::ui::checkbox(ui, "&Notes", m_notes_open); // shows and hides the Notes window
                    if (nkx::ui::button(ui, "&Palette")) {
                        nkx::ui::restore(nkx::ui::window_state_of(ui, "palette")); // shows it again
                    }
                    if (nkx::ui::button(ui, "N&ew")) {
                        new_document(ui);
                    }
                }
                nkx_row(ui, 22, 1) {
                    nkx::label(ui, "Events:");
                }
                for (const std::string& line : m_log) {
                    nkx_row(ui, 18, 1) {
                        nkx::label(ui, line);
                    }
                }
            }
            report("Editor", m_editor);
            if (m_editor.closed) {
                quit(); // closing the main window ends the program, as on Windows
            }
        }

        /// A window shown while a bool is true: its close button clears the bool
        void notes(nkx::ui::context& ui) {
            nkx_ui_window(ui, "notes", m_notes_open, m_notes,
                          {.title = "Notes", .buttons = caption_buttons::close | caption_buttons::minimize,
                           .system_box = true, .system_menu_items = notes_menu, .sizable = true}) {
                nkx_row(ui, 80, 1) {
                    nkx::label_wrap(ui, m_note);
                }
            }
            if (m_notes.menu_command == clear_notes) {
                m_note = "(cleared)";
            }
            report("Notes", m_notes);
        }

        /// A tool window: a small caption, kept above the others, its state kept by the toolkit under its name
        void palette(nkx::ui::context& ui) {
            nkx::ui::window_state& state = nkx::ui::window_state_of(ui, "palette");
            if (!m_palette_placed) { // the kept state starts at window_state's default place: move it once
                state.bounds = {660, 20, 120, 70};
                m_palette_placed = true;
            }
            nkx_ui_window(ui, "palette", {.title = "Palette", .kind = nkx::ui::frame_kind::tool, .on_top = true}) {
                nkx_row(ui, 24, 1) {
                    nkx::label(ui, "Always on top");
                }
            }
            if (state.closed) {
                state.show = nkx::ui::show_state::hidden; // the toolkit only reports a close
            }
        }

        /// The documents opened with "New": built from a list, closed by removing them from it
        void new_document(nkx::ui::context& ui) {
            // Where Windows would put a new window: one step down and right each time, here in the lower right
            const nkx::rect work = ui.work_area();
            const nkx::point at = nkx::ui::next_cascade_position(ui, nkx::rect(work.x + 300, work.y + 200,
                                                                                work.w - 300, work.h - 200));
            m_documents.push_back({"Document " + std::to_string(++m_document_count),
                                   {.bounds = {at.x, at.y, 260, 150}}});
            nkx::ui::activate_window(ui, m_documents.back().name);
        }

        void documents(nkx::ui::context& ui) {
            for (auto it = m_documents.begin(); it != m_documents.end();) {
                nkx_ui_window(ui, it->name, it->state, {.buttons = all_buttons, .sizable = true}) {
                    nkx_row(ui, 22, 1) {
                        nkx::label(ui, "This is ", it->name, ".");
                    }
                }
                report(it->name, it->state);
                it = it->state.closed ? m_documents.erase(it) : std::next(it); // not built again: gone
            }
        }

        /// A bar at the bottom of the screen, with a button for each main window
        void taskbar(nkx::ui::context& ui, nkx::rect screen) {
            const std::vector<nkx::ui::window_entry> windows = nkx::ui::window_list(ui);
            const nkx::rect bounds(screen.x, screen.y + screen.h - taskbar_height, screen.w, taskbar_height);
            nkx_ui_bar(ui, "taskbar", bounds) {
                nkx_row(ui, 22, static_cast<int>(windows.size()), 130) {
                    for (const nkx::ui::window_entry& w : windows) {
                        // The active window's button is drawn pressed, as on Windows' taskbar
                        nkx::style_scope pressed;
                        pressed.set_if(w.active, nkx::style(ui).button.normal, nkx::style(ui).button.active);
                        if (nkx::button(ui, w.title)) {
                            from_taskbar(ui, w);
                        }
                    }
                }
            }
        }

        /// A taskbar button: restore a minimized window, minimize the active one, activate any other
        void from_taskbar(nkx::ui::context& ui, const nkx::ui::window_entry& w) {
            nkx::ui::window_state* state = state_of(w.name);
            if (state == nullptr) {
                return;
            }
            if (w.show == nkx::ui::show_state::minimized) {
                nkx::ui::restore(*state);
                nkx::ui::activate_window(ui, w.name);
            } else if (w.active) {
                state->show = nkx::ui::show_state::minimized;
            } else {
                nkx::ui::activate_window(ui, w.name);
            }
        }

        nkx::ui::window_state* state_of(const std::string& name) {
            if (name == "editor") {
                return &m_editor;
            }
            if (name == "notes") {
                return &m_notes;
            }
            for (document& d : m_documents) {
                if (d.name == name) {
                    return &d.state;
                }
            }
            return nullptr;
        }

        /// Writes a window's events to the log; they are fields of its state, set while it was built
        void report(const std::string& who, const nkx::ui::window_state& s) {
            constexpr std::array<const char*, 4> shows{"normal", "minimized", "maximized", "hidden"};
            if (s.activated) {
                log(who + " activated");
            }
            if (s.show_changed) {
                log(who + " is now " + shows[static_cast<std::size_t>(s.show)]);
            }
            if (s.closed) {
                log(who + " closed");
            }
            if (s.menu_command) {
                log(who + ": system menu item " + std::to_string(*s.menu_command));
            }
        }

        void log(std::string line) {
            m_log.push_back(std::move(line));
            if (m_log.size() > 5) {
                m_log.pop_front();
            }
        }

        nkx::ui::window_state m_editor{.bounds = {20, 20, 360, 280}};
        bool m_notes_open{true};
        nkx::ui::window_state m_notes{.bounds = {400, 20, 240, 160}};
        std::string m_note{"Click the box at the left of the caption: this window has a system menu of its own."};
        std::list<document> m_documents;
        int m_document_count{0};
        bool m_palette_placed{false};
        std::deque<std::string> m_log;
};

SDLPP_MAIN(chapter_app)
