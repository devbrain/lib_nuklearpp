/**
 * @file popup_tab.cc
 * @brief The overview's "Popup" tab: context menus, a modal popup, tooltips
 */

#include "overview/tabs.hh"

#include <cmath>

namespace gallery::overview {
    namespace {
        /// An int property editing one byte of a color
        void color_channel(nkx::context_ref ctx, const char* name, nk_byte& channel) {
            int value = channel;
            if (nkx::property(ctx, {.drag_speed = 1.0f}, name, value, 0, 255, 1)) {
                channel = static_cast<nk_byte>(value);
            }
        }
    }

    void popup_tab::draw(nkx::context_ref ctx, settings& s) {
        nkx_tree(ctx, nkx::tree_kind::tab, "Popup") {
            // Context menu
            struct nk_rect trigger{};
            nkx_row(ctx, 30, 1, 200.0f) {
                trigger = nkx::label(ctx, "Right click me for menu").bounds;
            }
            nkx_context_menu(ctx, trigger, {100, 300}) {
                nkx_grid(ctx, 25, 1) {
                    nkx::checkbox(ctx, s.show_menu, "Menu");
                    nkx::progress(ctx, {.editable = true}, context_progress, 100);
                    nkx::slider(ctx, context_slider, 0, 16, 1);
                    if (nkx::menu_item(ctx, {.align = nkx::align::center | nkx::align::middle}, "About")) {
                        s.show_about = true;
                    }
                    for (bool& selected : context_select) {
                        nkx::selectable(ctx, selected, selected ? "Unselect" : "Select");
                    }
                }
            }

            // Color context menu
            nkx_row(ctx, 30, nkx::px(120), nkx::px(50)) {
                nkx::label(ctx, "Right Click here:");
                trigger = nkx::color_button(ctx, color).bounds;
            }
            nkx_context_menu(ctx, trigger, {350, 60}) {
                nkx_grid(ctx, 30, 4) {
                    color_channel(ctx, "#r", color.r);
                    color_channel(ctx, "#g", color.g);
                    color_channel(ctx, "#b", color.b);
                    color_channel(ctx, "#a", color.a);
                }
            }

            // Popup
            nkx_row(ctx, 30, nkx::px(120), nkx::px(50)) {
                nkx::label(ctx, "Popup:");
                if (nkx::button(ctx, "Popup")) {
                    popup_active = true;
                }
            }
            nkx_popup(ctx, popup_active, "Error", {20, 100, 220, 90}) {
                nkx_row(ctx, 25, 1) {
                    nkx::label(ctx, "A terrible error as occurred");
                }
                nkx_row(ctx, 25, 2) {
                    if (nkx::button(ctx, "OK")) {
                        popup_active = false;
                    }
                    if (nkx::button(ctx, "Cancel")) {
                        popup_active = false;
                    }
                }
            }

            // Tooltips
            nkx_grid(ctx, 30, 1, 400.0f) {
                if (nkx::label(ctx, "Hover for default tooltip").hovered) {
                    nkx::tooltip(ctx, "This is a default tooltip");
                }
                if (nkx::label(ctx, "Hover for Gnome-like tooltip").hovered) {
                    nkx::tooltip(ctx, {.anchor = nkx::tooltip_anchor::bottom_center, .offset = nk_vec2(0, -15)},
                                "Gnome bottom centers plus a -y offset");
                }
                if (nkx::label(ctx, "Hover for a bottom left tooltip").hovered) {
                    nkx::tooltip(ctx, {.anchor = nkx::tooltip_anchor::bottom_left, .offset = nk_vec2(0, 0)},
                                "Bottom left positioning");
                }
                if (nkx::label(ctx, "Hover for MAGIC!").hovered) {
                    constexpr double speed = 3.0;
                    constexpr double radius = 50.0;
                    const auto x = static_cast<float>(radius * std::cos(magic_time * speed));
                    const auto y = static_cast<float>(radius * std::sin(magic_time * speed));
                    nkx::tooltip(ctx, {.anchor = nkx::tooltip_anchor::middle_center, .offset = nk_vec2(x, y)}, "WOW!");
                    magic_time += static_cast<double>(ctx.native()->delta_time_seconds);
                }
                if (nkx::label(ctx, "Hover for custom tooltip (you can customize it below)").hovered) {
                    nkx::tooltip(ctx, {.anchor = custom_anchor, .offset = custom_offset}, custom_text);
                }
            }

            // Custom tooltip editor
            nkx_row(ctx, 1, 1) {
                nkx::rule(ctx, {.color = nk_rgb(255, 255, 255), .rounded = true});
            }
            nkx_row(ctx, 30, 2) {
                nkx::label(ctx, "custom tooltip text:");
                nkx::edit(ctx, {.max_length = 63}, custom_text);
            }
            nkx_row(ctx, 30, 1) {
                using nkx::tooltip_anchor;
                nkx::combo(ctx, {.size = {200, 200}, .item_height = 25}, custom_anchor, {
                    {tooltip_anchor::top_left, "TOP_LEFT"}, {tooltip_anchor::top_center, "TOP_CENTER"},
                    {tooltip_anchor::top_right, "TOP_RIGHT"}, {tooltip_anchor::middle_left, "MIDDLE_LEFT"},
                    {tooltip_anchor::middle_center, "MIDDLE_CENTER"}, {tooltip_anchor::middle_right, "MIDDLE_RIGHT"},
                    {tooltip_anchor::bottom_left, "BOTTOM_LEFT"}, {tooltip_anchor::bottom_center, "BOTTOM_CENTER"},
                    {tooltip_anchor::bottom_right, "BOTTOM_RIGHT"},
                });
            }
            nkx_grid(ctx, 30, 2) {
                nkx::label(ctx, "custom tooltip offset");
                nkx::property(ctx, {.drag_speed = 0.5f}, "x", custom_offset.x, -100, 100, 5);
                nkx::label(ctx, "custom tooltip offset");
                nkx::property(ctx, {.drag_speed = 0.5f}, "y", custom_offset.y, -100, 100, 5);
            }
        }
    }
}
