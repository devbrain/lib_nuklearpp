/**
 * @file 09_toolkit.cc
 * @brief Tutorial, chapter 9: the toolkit's context and frame, and the same form built with the wrapper's widgets and
 * with the toolkit's focusable controls
 *
 * See docs/tutorial/09-toolkit.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <string>

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 9: why a toolkit", .width = 720, .height = 400}) {
        }

    protected:
        // examples::app has already begun the toolkit's frame (nkx_ui_frame) around this call
        void build(nkx::context_ref ctx) override {
            nkx::ui::context& ui = toolkit(); // the toolkit's context; it converts to an nkx::context_ref too
            wrapper_form(ctx);
            toolkit_form(ui);
        }

    private:
        /// The form with Part I's widgets: they know the mouse, but nothing of focus, Tab or Alt+letter
        void wrapper_form(nkx::context_ref ctx) {
            using nkx::window_flags;
            nkx_window(ctx, "Wrapper", nkx::rect(20, 20, 320, 250),
                       window_flags::title | window_flags::border | window_flags::movable) {
                nkx_row(ctx, 26, nkx::px(60), nkx::fill) {
                    nkx::label(ctx, "Name:");
                    nkx::edit(ctx, m_name);
                }
                nkx_row(ctx, 26, 1) {
                    nkx::checkbox(ctx, m_news, "Send me news"); // the value first, then the label
                }
                nkx_row(ctx, 26, 2) {
                    nkx::radio(ctx, m_plan, 0, "Free");
                    nkx::radio(ctx, m_plan, 1, "Pro");
                }
                nkx_row(ctx, 30, 2) {
                    if (nkx::button(ctx, "OK")) {
                        m_last = "OK, from the wrapper's button";
                    }
                    if (nkx::button(ctx, "Cancel")) {
                        m_last = "Cancel, from the wrapper's button";
                    }
                }
                nkx_row(ctx, 30, 1) {
                    nkx::label(ctx, m_last);
                }
                if (m_frame.show == nkx::ui::show_state::hidden) {
                    nkx_row(ctx, 30, 1) {
                        if (nkx::button(ctx, "Show the toolkit's window")) {
                            m_frame.show = nkx::ui::show_state::normal;
                        }
                    }
                }
            }
        }

        /// The same form with the toolkit's controls, in a toolkit window (chapter 10 explains those)
        void toolkit_form(nkx::ui::context& ui) {
            nkx_ui_window(ui, "toolkit", m_frame, {.title = "Toolkit"}) {
                nkx_row(ui, 26, nkx::px(60), nkx::fill) {
                    nkx::ui::label(ui, "&Name:");         // Alt+N focuses the field after the label
                    nkx::ui::edit(ui, "name", m_name);    // its name identifies it for the focus
                }
                nkx_row(ui, 26, 1) {
                    nkx::ui::checkbox(ui, "Send me ne&ws", m_news); // the label first, then the value
                }
                nkx_row(ui, 26, 2) {
                    nkx::ui::radio(ui, "&Free", m_plan, 0);
                    nkx::ui::radio(ui, "&Pro", m_plan, 1);
                }
                nkx_row(ui, 30, 2) {
                    // Pressed by a click, by Alt+O, or by Space while it has the focus
                    if (nkx::ui::button(ui, "&OK")) {
                        m_last = "OK, from the toolkit's button";
                    }
                    if (nkx::ui::button(ui, "&Cancel")) {
                        m_last = "Cancel, from the toolkit's button";
                    }
                }
            }
            // A stateful widget reports its events in its state: here, the close button
            if (m_frame.closed) {
                m_frame.show = nkx::ui::show_state::hidden; // the toolkit only reports it; hiding is our decision
            }
        }

        // The application's data, shown by both forms
        std::string m_name{"Ada"};
        bool m_news{true};
        int m_plan{0};
        std::string m_last{"Nothing pressed yet"};

        // The toolkit window's state: where it is, how it is shown, and its events
        nkx::ui::window_state m_frame{.bounds = {370, 20, 320, 220}};
};

SDLPP_MAIN(chapter_app)
