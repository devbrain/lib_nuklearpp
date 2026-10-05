/**
 * @file basic_demo.cc
 * @brief "Basic Demo" (extended.c's basic_demo), with its pie menu
 */

#include "extended.hh"

#include <algorithm>
#include <cmath>
#include <span>

namespace gallery {
    namespace {
        /**
         * extended.c's pie menu: a round popup at `center` (screen coordinates) while the right button is held;
         * the item under the mouse is picked on release. Returns the item picked this frame.
         */
        [[nodiscard]] std::optional<int> pie_menu(nkx::context_ref ctx, const nkx::window& win, bool& active,
                                                  struct nk_vec2 center, float radius,
                                                  std::span<const nkx::sdlpp::texture> icons) {
            constexpr float pi = 3.141592654f;
            // Only the round content shows: no background, border or padding
            nkx::style_scope s;
            auto& window_style = nkx::style(ctx).window;
            s.set(window_style.fixed_background, nkx::item_hide)
             .set(window_style.popup_border_color, nk_rgba(0, 0, 0, 0))
             .set(window_style.popup_padding, nk_vec2(0, 0))
             .set(window_style.spacing, nk_vec2(0, 0));

            const struct nk_rect content = win.content_region();
            const struct nk_rect bounds = nk_rect(center.x - content.x - radius, center.y - content.y - radius,
                                                  2 * radius, 2 * radius);
            std::optional<int> picked;
            nkx_popup(ctx, active, "piemenu", bounds, nkx::popup_flags::no_scrollbar) {
                nkx_row(ctx, nk_window_get_content_region(ctx.native()).h, 1) {
                    const auto w = nkx::custom_widget(ctx);
                    const nkx::canvas c = w.canvas();
                    const float r = w.bounds.w / 2;
                    const struct nk_vec2 mid = nk_vec2(r, w.bounds.h / 2);
                    const struct nk_vec2 mouse = nkx::input(ctx).mouse_position();
                    const float step = 2 * pi / static_cast<float>(icons.size());
                    float angle = std::atan2(mouse.y - (w.bounds.y + mid.y), mouse.x - (w.bounds.x + mid.x));
                    if (angle < 0) {
                        angle += 2 * pi;
                    }
                    const auto hot = std::min(static_cast<std::size_t>(angle / step), icons.size() - 1);

                    c.fill_circle(mid, r, nk_rgb(50, 50, 50));
                    for (std::size_t i = 0; i < icons.size(); ++i) {
                        const float from = step * static_cast<float>(i);
                        c.fill_arc(mid, r, from, from + step, i == hot ? nk_rgb(45, 100, 255) : nk_rgb(60, 60, 60));
                        c.line(mid, nk_vec2(mid.x + r * std::cos(from), mid.y + r * std::sin(from)), nk_rgb(50, 50, 50));
                        const float a = from + step / 2;
                        const struct nk_vec2 at = nk_vec2(mid.x + r / 1.25f * std::cos(a), mid.y + r / 1.25f * std::sin(a));
                        c.image(nk_rect(at.x - 15, at.y - 15, 30, 30), icons[i].image());
                    }
                    c.fill_circle(mid, r / 2, nk_rgb(45, 45, 45));
                    c.image(nk_rect(mid.x - r / 4, mid.y - r / 4, r / 2, r / 2), icons[hot].image());

                    if (!nkx::input(ctx).down(nkx::mouse_button::right)) {
                        picked = static_cast<int>(hot);
                        active = false;
                    }
                }
            }
            return picked;
        }
    }

    void basic_demo_window::draw(nkx::context_ref ctx, bool& open, const media& m) {
        auto win = nkx::window(ctx, open, "Basic Demo", nk_rect(905, 270, 275, 610), extended::window_flags);
        if (!win || media_missing(ctx, m)) {
            return;
        }
        static constexpr std::array<const char*, 3> items{"Item 0", "item 1", "item 2"};

        extended::header(ctx, "Popup & Scrollbar & Images");
        extended::indented(ctx, 35, [&] {
            if (nkx::button(ctx, m.dir.image(), "Images")) m_image_active = !m_image_active;
        });

        extended::header(ctx, "Selected Image");
        nkx_row(ctx, 100, nkx::ratio(0.15f), nkx::ratio(0.50f), nkx::ratio(0.35f)) {
            nkx::spacing(ctx);
            nkx::image(ctx, m.images[m_selected_image].image());
            nkx::spacing(ctx);
        }

        nkx_popup(ctx, m_image_active, "Image Popup", {265, 0, 320, 220}) {
            nkx_grid(ctx, 82, 3, 82.0f) {
                for (std::size_t i = 0; i < m.images.size(); ++i) {
                    if (nkx::button(ctx, m.images[i].image())) {
                        m_selected_image = i;
                        m_image_active = false;
                    }
                }
            }
        }

        extended::header(ctx, "Combo box");
        extended::indented(ctx, 40, [&] {
            nkx::combo(ctx, {.size = {0, 200}, .item_height = 35}, m_selected_item, items);
        });
        extended::indented(ctx, 40, [&] {
            nkx_dropdown(ctx, {0, 200}, m.images[m_selected_icon].image(), items[m_selected_icon]) {
                nkx_grid(ctx, 35, 1) {
                    for (std::size_t i = 0; i < items.size(); ++i) {
                        if (nkx::menu_item(ctx, m.images[i].image(), items[i])) {
                            m_selected_icon = i;
                        }
                    }
                }
            }
        });

        extended::header(ctx, "Checkbox");
        extended::indented(ctx, 30, [&] { nkx::checkbox(ctx, m_check0, "Flag 1"); });
        extended::indented(ctx, 30, [&] { nkx::checkbox(ctx, m_check1, "Flag 2"); });

        extended::header(ctx, "Progressbar");
        extended::indented(ctx, 35, [&] { nkx::progress(ctx, {.editable = true}, m_progress, 100); });

        nkx_row(ctx, 20, 1) {
            if (m_piemenu_picked) {
                nkx::label(ctx, "Pie menu: item ", *m_piemenu_picked);
            } else {
                nkx::label(ctx, "Right-press: pie menu");
            }
        }

        // Pie menu: opens where the right button goes down over the window
        const auto in = nkx::input(ctx);
        if (win.hovered() && in.pressed(nkx::mouse_button::right)) {
            m_piemenu_pos = in.mouse_position();
            m_piemenu_active = true;
        }
        if (m_piemenu_active) {
            if (const auto picked = pie_menu(ctx, win, m_piemenu_active, m_piemenu_pos, 140, m.menu)) {
                m_piemenu_picked = picked;
            }
        }
    }
}
