/**
 * @file groups.cc
 * @brief "Groups" and "Cards": panels inside a window, alone, side by side and in a loop
 */

#include "windows.hh"

namespace layout_demo {
    namespace {
        constexpr std::array<const char*, 4> sections{"General", "Display", "Audio", "Network"};
        constexpr std::array<const char*, 4> section_texts{
            "Groups are panels inside a panel: each one takes a cell of the parent row.",
            "The header of this group is a titled group: a stable name, a title that changes.",
            "A group's height is the row's height, so give its row an explicit height.",
            "Plain and titled group names must be unique within the whole window.",
        };
    }

    void groups_window::draw(nkx::context_ref ctx, struct nk_color accent) {
        nkx_window(ctx, "Groups", nkx::rect(450, 10, 400, 450), window_style) {
            heading(ctx, accent, "Sidebar and content: two groups in one row");
            nkx_row(ctx, 150, nkx::px(110), nkx::fill) {
                nkx_group(ctx, "sidebar", nkx::group_flags::border) {
                    for (std::size_t i = 0; i < sections.size(); ++i) {
                        nkx_row(ctx, 22, 1) {
                            nkx::selectable(ctx, selected, i, sections[i]);
                        }
                    }
                }
                // Titled group: "content" keeps the scroll state, the title follows the selection
                nkx_group(ctx, "content", sections[selected], nkx::group_flags::border | nkx::group_flags::title) {
                    nkx_row(ctx, 60, 1) {
                        nkx::label_wrap(ctx, section_texts[selected]);
                    }
                }
            }

            heading(ctx, accent, "Scrolled group: you own the nk_scroll");
            nkx_row(ctx, 25, 3) {
                if (nkx::button(ctx, "Add line")) {
                    log_lines.push_back("Event " + std::to_string(log_lines.size() + 1));
                }
                if (nkx::button(ctx, nkx::symbol::triangle_up, "Top")) {
                    log_scroll.y = 0;
                }
                if (nkx::button(ctx, nkx::symbol::triangle_down, "Bottom")) {
                    // Nuklear clamps the offset when the group ends, so "far enough" is enough
                    // (this frame draws past the end; the next ones are clamped)
                    log_scroll.y = 1'000'000;
                }
            }
            nkx_row(ctx, 120, 1) {
                nkx_group(ctx, log_scroll, "Log", nkx::group_flags::border | nkx::group_flags::title) {
                    for (const std::string& line : log_lines) {
                        nkx_row(ctx, 18, 1) {
                            nkx::label(ctx, line);
                        }
                    }
                }
            }
            nkx_row(ctx, 1) {
                nkx::label(ctx, "log_scroll.y = ", log_scroll.y);
            }
        }
    }

    void cards_window::draw(nkx::context_ref ctx, struct nk_color accent) {
        nkx_window(ctx, "Cards", nkx::rect(450, 470, 400, 320), window_style) {
            heading(ctx, accent, "A grid of groups: 2 rows of 3 cells");
            for (std::size_t r = 0; r < 2; ++r) {
                nkx_row(ctx, 120, 3) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        const std::size_t i = r * 3 + c;
                        // names must be unique within the window: they key each group's scroll state
                        const std::string name = "card " + std::to_string(i + 1);
                        nkx_group(ctx, name, nkx::group_flags::border | nkx::group_flags::title) {
                            nkx_row(ctx, 1) {
                                nkx::label(ctx, progress[i], "%");
                            }
                            nkx_row(ctx, 18, 1) {
                                nkx::progress(ctx, {.editable = true}, progress[i], 100);
                            }
                        }
                    }
                }
            }
        }
    }
}
