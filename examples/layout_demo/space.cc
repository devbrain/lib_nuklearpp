/**
 * @file space.cc
 * @brief "Layout space": a tiny node editor, nodes placed and dragged in an nkx::space
 */

#include "windows.hh"

#include <algorithm>

namespace layout_demo {
    void space_window::draw(nkx::context_ref ctx, struct nk_color accent) {
        nkx_window(ctx, "Layout space", nkx::rect(860, 10, 410, 470), window_style) {
            heading(ctx, accent, "Drag the nodes by their title bar");
            {
                nkx::space space(ctx, 340);
                const nkx::rect area = space.bounds();
                const nkx::canvas canvas(ctx, area); // space coordinates, as the node bounds
                const float header = nkx::group_header_height(ctx); // a group's title bar
                mouse_in_space = space.to_local(nkx::input(ctx).mouse_position());

                // Background grid and links, drawn before the nodes so the nodes cover them
                canvas.fill_rect(nkx::rect(0, 0, area.w, area.h), nkx::color(30, 34, 40));
                for (float x = 0; x < area.w; x += 32.0f) {
                    canvas.line(nkx::point(x, 0), nkx::point(x, area.h), nkx::color(45, 50, 58));
                }
                for (float y = 0; y < area.h; y += 32.0f) {
                    canvas.line(nkx::point(0, y), nkx::point(area.w, y), nkx::color(45, 50, 58));
                }
                for (const link& l : links) {
                    const nkx::rect& a = nodes[l.from].bounds;
                    const nkx::rect& b = nodes[l.to].bounds;
                    const nkx::point from = nkx::point(a.x + a.w, a.y + a.h / 2);
                    const nkx::point to = nkx::point(b.x, b.y + b.h / 2);
                    canvas.curve(from, nkx::point(from.x + 60, from.y), nkx::point(to.x - 60, to.y), to,
                                 nkx::color(110, 170, 255), {.thickness = 2.0f});
                }

                // Nodes: one group per nkx_at, and a drag handle over its title bar
                for (node& n : nodes) {
                    nkx_at(ctx, n.bounds) {
                        nkx_group(ctx, n.name, nkx::group_flags::border | nkx::group_flags::title |
                                              nkx::group_flags::no_scrollbar) {
                            nkx_row(ctx, 1) {
                                nkx::label(ctx, "at ", nkx::fixed(n.bounds.x, 0), ", ", nkx::fixed(n.bounds.y, 0));
                            }
                            nkx_row(ctx, 20, 2) {
                                (void)nkx::button(ctx, "in");
                                (void)nkx::button(ctx, "out");
                            }
                        }
                    }
                    nkx_at(ctx, nkx::rect(n.bounds.x, n.bounds.y, n.bounds.w, header)) {
                        const auto handle = nkx::custom_widget(ctx);
                        if (handle.active) {
                            // Kept inside the space: report the clamped move, so the handle keeps hold at the edges
                            nkx::rect& b = n.bounds;
                            const nkx::point before{b.x, b.y};
                            b.x = std::clamp(b.x + handle.drag.x, 0.0f, area.w - b.w);
                            b.y = std::clamp(b.y + handle.drag.y, 0.0f, area.h - b.h);
                            handle.moved_by(nkx::point(b.x - before.x, b.y - before.y));
                        }
                    }
                }
            }
            nkx_row(ctx, 1) {
                nkx::label(ctx, "Mouse in space coordinates: ",
                          nkx::fixed(mouse_in_space.x, 0), ", ", nkx::fixed(mouse_in_space.y, 0));
            }
        }
    }
}
