/**
 * @file notebook.cc
 * @brief Layout / "Notebook": tabs made of square buttons that fit their text, over a page of charts
 */

#include "layout.hh"

#include "overview/common.hh"

#include <cstring>

namespace gallery::overview::layout {
    void notebook_section::draw(nkx::context_ref ctx) {
        static constexpr std::array<const char*, 3> names{"Lines", "Columns", "Mixed"};

        nkx_tree(ctx, nkx::tree_kind::node, "Notebook") {
            auto& style = nkx::style(ctx);
            const struct nk_vec2 spacing = style.window.spacing;

            // Tabs touch each other and the page below them; the page itself keeps the normal spacing
            nkx::style_override no_spacing(style.window.spacing, nk_vec2(0, 0));

            // Header: square buttons that fit their text, the current one drawn as pressed
            {
                nkx::style_override square(style.button.rounding, 0.0f);
                const struct nk_user_font* font = style.font;
                std::array<float, names.size()> widths{};
                for (std::size_t i = 0; i < names.size(); ++i) {
                    const int length = static_cast<int>(std::strlen(names[i]));
                    widths[i] = font->width(font->userdata, font->height, names[i], length) +
                                3 * style.button.padding.x;
                }
                nkx_row(ctx, 20, nkx::px(widths[0]), nkx::px(widths[1]), nkx::px(widths[2])) {
                    for (std::size_t i = 0; i < names.size(); ++i) {
                        nkx::style_scope pressed;
                        pressed.set_if(current == i, style.button.normal, style.button.active);
                        if (nkx::button(ctx, names[i])) {
                            current = i;
                        }
                    }
                }
            }

            // Page
            nkx_row(ctx, 140, 1) {
                nkx_group(ctx, "Notebook", nkx::group_flags::border) {
                    nkx::style_override normal_spacing(style.window.spacing, spacing);
                    const nkx::series_options red{.min = 0, .max = 1, .color = nk_rgb(255, 0, 0),
                                                  .highlight = nk_rgb(150, 0, 0)};
                    const nkx::series_options blue{.min = -1, .max = 1, .color = nk_rgb(0, 0, 255),
                                                   .highlight = nk_rgb(0, 0, 150)};
                    const nkx::series_options green{.min = 0, .max = 1, .color = nk_rgb(0, 255, 0),
                                                    .highlight = nk_rgb(0, 150, 0)};
                    nkx_row(ctx, 100, 1) {
                        switch (current) {
                            case 0:
                                nkx::chart(ctx, nkx::lines(32, abs_sine_at, red), nkx::lines(32, cosine_at, blue));
                                break;
                            case 1:
                                nkx::chart(ctx, nkx::columns(32, abs_sine_at, red));
                                break;
                            default:
                                nkx::chart(ctx, nkx::lines(32, abs_sine_at, red), nkx::lines(32, abs_cosine_at, blue),
                                           nkx::columns(32, abs_sine_at, green));
                                break;
                        }
                    }
                }
            }
        }
    }
}
