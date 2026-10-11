/**
 * @file 03_layout.cc
 * @brief Tutorial, chapter 3: rows, column widths, grids, groups, free placement and filling a window
 *
 * See docs/tutorial/03-layout.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace {
    using nkx::window_flags;
    using nkx::group_flags;

    constexpr auto window_style = window_flags::title | window_flags::border | window_flags::movable |
                                  window_flags::scalable;

    constexpr std::array<const char*, 4> pages{"General", "Display", "Sound", "Network"};
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 3: layout", .width = 900, .height = 700}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            build_rows(ctx);
            build_panels(ctx);
        }

    private:
        /// Every way to size a row and its columns
        void build_rows(nkx::context_ref ctx) {
            nkx_window(ctx, "Rows", nkx::rect(10, 10, 430, 680), window_style) {
                heading(ctx, "nkx_row(ctx, 30, 3): three equal columns");
                nkx_row(ctx, 30, 3) {
                    tracked_button(ctx, "One");
                    tracked_button(ctx, "Two");
                    tracked_button(ctx, "Three");
                }

                heading(ctx, "nkx_row(ctx, 3): automatic height");
                nkx_row(ctx, 3) {
                    nkx::label(ctx, "one line");
                    nkx::label(ctx, "of text");
                    nkx::label(ctx, "high");
                }

                heading(ctx, "nkx_row(ctx, 30, 3, 80): 80 pixels each");
                nkx_row(ctx, 30, 3, 80) {
                    tracked_button(ctx, "A");
                    tracked_button(ctx, "B");
                    tracked_button(ctx, "C");
                }

                heading(ctx, "px(80) | fill | px(60)");
                nkx_row(ctx, 30, nkx::px(80), nkx::fill, nkx::px(60)) {
                    nkx::label(ctx, "Name:");
                    tracked_button(ctx, "fills the rest");
                    tracked_button(ctx, "...");
                }

                heading(ctx, "ratio(0.25) | ratio(0.75)");
                nkx_row(ctx, 30, nkx::ratio(0.25f), nkx::ratio(0.75f)) {
                    tracked_button(ctx, "25%");
                    tracked_button(ctx, "75%");
                }

                heading(ctx, "nkx_width in a row of 2 columns");
                nkx_row(ctx, 30, 2) {
                    nkx_width(ctx, nkx::px(60)) {
                        tracked_button(ctx, "60 px");
                    }
                    nkx_width(ctx, nkx::fill) {
                        tracked_button(ctx, "the rest");
                    }
                }

                heading(ctx, "nkx::spacing: OK and Cancel on the right");
                nkx_row(ctx, 30, nkx::fill, nkx::px(80), nkx::px(80)) {
                    nkx::spacing(ctx); // an empty cell takes the fill column
                    tracked_button(ctx, "OK");
                    tracked_button(ctx, "Cancel");
                }

                heading(ctx, "nkx_grid(ctx, 30, 4): ten buttons, four a line");
                nkx_grid(ctx, 30, 4) {
                    for (int i = 1; i <= 10; ++i) {
                        tracked_button(ctx, std::to_string(i));
                    }
                }

                heading(ctx, "nkx_min_row_height(ctx, 40)");
                nkx_min_row_height(ctx, 40) {
                    nkx_row(ctx, 2) { // automatic height: at least 40 here
                        tracked_button(ctx, "Tall");
                        tracked_button(ctx, "Taller");
                    }
                }
            }
        }

        /// Panels inside a window: groups, a layout space, and a last row that fills the window
        void build_panels(nkx::context_ref ctx) {
            nkx_window(ctx, "Panels", nkx::rect(450, 10, 440, 680), window_style) {
                heading(ctx, "Two groups in one row: px(120) | fill");
                nkx_row(ctx, 170, nkx::px(120), nkx::fill) {
                    // A list of pages on the left
                    nkx_group(ctx, "pages", group_flags::border) {
                        for (std::size_t i = 0; i < pages.size(); ++i) {
                            nkx_row(ctx, 25, 1) {
                                if (nkx::button(ctx, pages[i])) {
                                    m_page = i;
                                }
                            }
                        }
                    }
                    // The page on the right: a stable name ("page"), a title that follows the selection
                    nkx_group(ctx, "page", pages[m_page], group_flags::border | group_flags::title) {
                        for (int line = 1; line <= 10; ++line) {
                            nkx_row(ctx, 18, 1) {
                                nkx::label(ctx, pages[m_page], " setting ", line);
                            }
                        }
                    }
                }

                heading(ctx, "nkx_space: widgets placed anywhere");
                nkx_space(ctx, 110) {
                    nkx_at(ctx, nkx::rect(10, 10, 100, 30)) tracked_button(ctx, "Here");
                    nkx_at(ctx, nkx::rect(170, 40, 100, 30)) tracked_button(ctx, "There");
                    nkx_at(ctx, nkx::rect(300, 70, 100, 30)) tracked_button(ctx, "Anywhere");
                }

                heading(ctx, "remaining_height: the log fills the rest");
                nkx_row(ctx, nkx::remaining_height(ctx), 1) {
                    nkx_group(ctx, "log", "Clicks", group_flags::border | group_flags::title) {
                        for (const std::string& line : m_log) {
                            nkx_row(ctx, 18, 1) {
                                nkx::label(ctx, line);
                            }
                        }
                    }
                }
            }
        }

        /// A one-line caption above each example
        static void heading(nkx::context_ref ctx, const char* text) {
            nkx_row(ctx, 22, 1) {
                nkx::label(ctx, text);
            }
        }

        /// A button that logs its clicks; it takes one cell, as any widget does
        void tracked_button(nkx::context_ref ctx, const std::string& text) {
            if (nkx::button(ctx, text)) {
                m_log.push_back("Clicked " + text);
            }
        }

        std::size_t m_page = 0;
        std::vector<std::string> m_log;
};

SDLPP_MAIN(chapter_app)
