/**
 * @file 02_windows.cc
 * @brief Tutorial, chapter 2: window names and titles, flags, showing and closing windows, queries and changes
 *
 * See docs/tutorial/02-windows.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <string>

namespace {
    using nkx::window_flags;

    // The flags of an ordinary movable window, reused below
    constexpr auto movable_window = window_flags::title | window_flags::border | window_flags::movable;

    // The windows' names: each identifies one window from frame to frame
    constexpr const char* tools_name = "Tools";
    constexpr const char* counter_name = "counter";
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 2: windows", .width = 800, .height = 600}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            build_status(ctx);   // the order of these calls doesn't decide which window is on top
            build_control(ctx);
            build_tools(ctx);
            build_counter(ctx);
            if (m_show_notes) {  // built only while wanted: Nuklear forgets it when it is not
                build_notes(ctx);
            }
        }

    private:
        /// A strip at the bottom that always stays behind the other windows
        void build_status(nkx::context_ref ctx) {
            nkx_window(ctx, "Status", nkx::rect(0, 570, 800, 30),
                       window_flags::background | window_flags::no_scrollbar) {
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Focused: ", focused_name(ctx));
                }
            }
        }

        /// The control panel: shows and moves the other windows
        void build_control(nkx::context_ref ctx) {
            nkx_window(ctx, "Control", nkx::rect(20, 20, 300, 330),
                       movable_window | window_flags::scalable | window_flags::minimizable) {
                // Questions about the window being built
                const nkx::window_view self = nkx::current_window(ctx);
                const nkx::rect bounds = self.bounds();
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "At ", bounds.x, ", ", bounds.y, ", size ", bounds.w, " x ", bounds.h);
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, self.focused() ? "I have the focus" : "Another window has the focus");
                }

                // The `bool& open` form: the variable shows and hides the Tools window
                nkx_row(ctx, 30, 1) {
                    if (nkx::button(ctx, m_show_tools ? "Hide Tools" : "Show Tools")) {
                        m_show_tools = !m_show_tools;
                    }
                }
                // The other way: build the Notes window only while it is wanted
                nkx_row(ctx, 30, 1) {
                    if (nkx::button(ctx, m_show_notes ? "Hide Notes" : "Show Notes")) {
                        m_show_notes = !m_show_notes;
                    }
                }

                // Changing another window by its name
                nkx_row(ctx, 30, 2) {
                    if (nkx::button(ctx, "Move Tools")) {
                        (void)nkx::set_window_position(ctx, tools_name, nkx::point(340, 20));
                    }
                    if (nkx::button(ctx, "Raise Tools")) {
                        (void)nkx::focus_window(ctx, tools_name);
                    }
                }
                nkx_row(ctx, 30, 2) {
                    if (nkx::button(ctx, "Fold Tools")) {
                        (void)nkx::set_window_collapsed(ctx, tools_name, true);
                    }
                    if (nkx::button(ctx, "Unfold Tools")) {
                        (void)nkx::set_window_collapsed(ctx, tools_name, false);
                    }
                }

                // Asking about another window by its name
                nkx_row(ctx, 20, 1) {
                    if (const auto tools = nkx::find_window(ctx, tools_name)) {
                        nkx::label(ctx, "Tools: ", tools->hidden ? "hidden" : "shown",
                                   tools->collapsed ? ", folded" : "");
                    } else {
                        nkx::label(ctx, "Tools: doesn't exist");
                    }
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Notes: ", nkx::find_window(ctx, "Notes") ? "exists" : "doesn't exist");
                }
            }
        }

        /// A closable window: its close button sets m_show_tools to false
        void build_tools(nkx::context_ref ctx) {
            nkx_window(ctx, m_show_tools, tools_name, nkx::rect(340, 60, 200, 160),
                       movable_window | window_flags::closable | window_flags::minimizable) {
                nkx_row(ctx, 30, 2) {
                    if (nkx::button(ctx, "Pen")) {
                        m_tool = "Pen";
                    }
                    if (nkx::button(ctx, "Brush")) {
                        m_tool = "Brush";
                    }
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Tool: ", m_tool);
                }
            }
        }

        /// A stable name and a title that changes every frame
        void build_counter(nkx::context_ref ctx) {
            const std::string title = "Clicks: " + std::to_string(m_clicks);
            nkx_window(ctx, counter_name, title, nkx::rect(340, 260, 200, 90), movable_window) {
                nkx_row(ctx, 30, 1) {
                    if (nkx::button(ctx, "Click me")) {
                        ++m_clicks;
                    }
                }
            }
        }

        /// Exists only while m_show_notes is true; the window object form, to ask it questions
        void build_notes(nkx::context_ref ctx) {
            if (auto win = nkx::window(ctx, "Notes", nkx::rect(560, 20, 220, 200),
                                       movable_window | window_flags::scalable)) {
                const nkx::rect area = win.content_region();
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Room inside: ", area.w, " x ", area.h);
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Drag me, then hide me:");
                }
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "I return to the start.");
                }
            }
        }

        /// The name of the window that has the focus, asked of each window by name
        static const char* focused_name(nkx::context_ref ctx) {
            for (const char* name : {"Control", tools_name, counter_name, "Notes"}) {
                if (const auto info = nkx::find_window(ctx, name); info && info->focused) {
                    return name;
                }
            }
            return "none";
        }

        bool m_show_tools = true;   // the Tools window's open state: ours, not Nuklear's
        bool m_show_notes = false;
        std::string m_tool = "none";
        int m_clicks = 0;
};

SDLPP_MAIN(chapter_app)
