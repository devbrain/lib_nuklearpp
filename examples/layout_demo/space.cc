/**
 * @file space.cc
 * @brief "Layout space": a tiny node editor, nodes placed and dragged in an nkx::space
 */

#include "windows.hh"

#include <algorithm>

namespace layout_demo {
    void space_window::draw(nkx::context_ref ctx, struct nk_color accent) {
        nkx_window(ctx, "Layout space", nk_rect(860, 10, 410, 470), window_style) {
            heading(ctx, accent, "Drag the nodes by their title bar");
            {
                nkx::space space(ctx, 340);
                const struct nk_rect area = space.bounds();
                const nkx::canvas canvas(ctx, area); // space coordinates, as the node bounds
                const struct nk_style& style = nkx::style(ctx);
                const float header = style.font->height + 2 * style.window.header.padding.y +
                                     2 * style.window.header.label_padding.y; // a group's title bar
                mouse_in_space = space.to_local(nkx::input(ctx).mouse_position());

                // Background grid and links, drawn before the nodes so the nodes cover them
                canvas.fill_rect(nk_rect(0, 0, area.w, area.h), nk_rgb(30, 34, 40));
                for (float x = 0; x < area.w; x += 32.0f) {
                    canvas.line(nk_vec2(x, 0), nk_vec2(x, area.h), nk_rgb(45, 50, 58));
                }
                for (float y = 0; y < area.h; y += 32.0f) {
                    canvas.line(nk_vec2(0, y), nk_vec2(area.w, y), nk_rgb(45, 50, 58));
                }
                for (const link& l : links) {
                    const struct nk_rect& a = nodes[l.from].bounds;
                    const struct nk_rect& b = nodes[l.to].bounds;
                    const struct nk_vec2 from = nk_vec2(a.x + a.w, a.y + a.h / 2);
                    const struct nk_vec2 to = nk_vec2(b.x, b.y + b.h / 2);
                    canvas.curve(from, nk_vec2(from.x + 60, from.y), nk_vec2(to.x - 60, to.y), to,
                                 nk_rgb(110, 170, 255), {.thickness = 2.0f});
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
                    nkx_at(ctx, nk_rect(n.bounds.x, n.bounds.y, n.bounds.w, header)) {
                        const auto handle = nkx::custom_widget(ctx);
                        if (handle.active) {
                            // Kept inside the space: report the clamped move, so the handle keeps hold at the edges
                            struct nk_rect& b = n.bounds;
                            const struct nk_vec2 before{b.x, b.y};
                            b.x = std::clamp(b.x + handle.drag.x, 0.0f, area.w - b.w);
                            b.y = std::clamp(b.y + handle.drag.y, 0.0f, area.h - b.h);
                            handle.moved_by(nk_vec2(b.x - before.x, b.y - before.y));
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
