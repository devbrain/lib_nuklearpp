/**
 * @file 05_text_input.cc
 * @brief Tutorial, chapter 5: text fields over std::string and char buffers, options, results, and a text_editor
 *
 * See docs/tutorial/05-text-input.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <cstddef>
#include <string>
#include <vector>

class text_input_app : public examples::app {
    public:
        text_input_app()
            : app({.title = "Chapter 5: text input", .width = 760, .height = 380}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            // The window built last on the first frame starts on top, with the keyboard: the account form
            notes_window(ctx);
            account_window(ctx);
        }

    private:
        static constexpr auto window_flags = nkx::window_flags::title | nkx::window_flags::border |
                                             nkx::window_flags::movable;

        void account_window(nkx::context_ref ctx) {
            nkx_window(ctx, "Account", nkx::rect(20, 20, 380, 340), window_flags) {
                // A std::string grows as the user types; max_length caps it (in bytes)
                nkx_row(ctx, 28, nkx::px(90), nkx::fill) {
                    nkx::label(ctx, "Name:");
                    const nkx::edit_result name = nkx::edit(ctx, {.max_length = 32, .focus = m_focus_name}, m_name);
                    m_focus_name = false; // a focus request is for one frame only
                    if (name) {
                        m_last_event = "the name changed";
                    }
                    if (name.focus_lost) {
                        m_last_event = "done editing the name";
                    }
                }
                // A fixed char buffer never allocates; the filter lets only digits (and '-') in
                nkx_row(ctx, 28, nkx::px(90), nkx::fill) {
                    nkx::label(ctx, "Port:");
                    if (nkx::edit(ctx, {.filter = nkx::filter::decimal}, m_port)) {
                        m_last_event = "the port changed";
                    }
                }
                // A password field shows stars; m_password holds the real text
                nkx_row(ctx, 28, nkx::px(90), nkx::fill) {
                    nkx::label(ctx, "Password:");
                    nkx::edit(ctx, {.max_length = 64, .password = true}, m_password);
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Password: ", m_password.size(), " characters");
                }
                nkx_row(ctx, 28, 1) {
                    if (nkx::button(ctx, "Focus the name field")) {
                        m_focus_name = true; // the field takes the keyboard next frame
                    }
                }

                // A command line: Enter "commits" instead of inserting a newline
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Command (press Enter):");
                }
                nkx_row(ctx, 28, nkx::fill, nkx::px(70)) {
                    const auto command = nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter},
                                                   m_command);
                    const bool run = nkx::button(ctx, "Run").clicked;
                    if ((run || command.committed) && !m_command.empty()) {
                        m_history.push_back(m_command);
                        m_command.clear();
                        m_last_event = "a command ran";
                    }
                }
                // The last few commands
                const std::size_t shown = m_history.size() < 3 ? m_history.size() : 3;
                for (std::size_t i = m_history.size() - shown; i < m_history.size(); ++i) {
                    nkx_row(ctx, 20, 1) {
                        nkx::label(ctx, "> ", m_history[i]);
                    }
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Last event: ", m_last_event);
                }
            }
        }

        void notes_window(nkx::context_ref ctx) {
            nkx_window(ctx, "Notes", nkx::rect(410, 20, 330, 340), window_flags) {
                // A text_editor keeps an undo history; the buttons work on it from code
                nkx_row(ctx, 28, 3) {
                    if (nkx::button(ctx, "Undo")) {
                        m_notes.undo();
                    }
                    if (nkx::button(ctx, "Redo")) {
                        m_notes.redo();
                    }
                    if (nkx::button(ctx, "Clear")) {
                        m_notes.clear();
                    }
                }
                // edit_box: several lines, with a scrollbar, always inserting
                nkx_row(ctx, 220, 1) {
                    nkx::edit(ctx, {.flags = nkx::edit_box}, m_notes);
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, m_notes.text().size(), " bytes");
                }
            }
        }

        // The application's state: the fields edit these in place
        std::string m_name;
        char m_port[6] = "";      // up to 5 digits and the terminating null
        std::string m_password;
        std::string m_command;
        std::vector<std::string> m_history;
        std::string m_last_event = "none yet";
        bool m_focus_name = true; // the name field starts with the keyboard
        nkx::text_editor m_notes{"Shopping:\n- milk\n- bread\n\nCall Bob about the trip."};
};

SDLPP_MAIN(text_input_app)
