/**
 * @file basic.cc
 * @brief Widgets / "Basic": checkboxes, radio buttons, sliders, knobs, progress bars, properties
 */

#include "widgets.hh"

#include <climits>

namespace gallery::overview::widgets {
    void basic_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Basic") {
            nkx_grid(ctx, 0, 1) {
                nkx::checkbox(ctx, check_left_left, "CheckLeft TextLeft");
                nkx::checkbox(ctx, {.align = nkx::align::right}, check_left_right, "CheckLeft TextRight");
                nkx::checkbox(ctx, {.box_right = true}, check_right_left, "CheckRight TextLeft");
                nkx::checkbox(ctx, {.align = nkx::align::right, .box_right = true}, check_right_right,
                             "CheckRight TextRight");
            }

            nkx_row(ctx, 30, 3, 80.0f) {
                nkx::radio(ctx, option_left, option::a, "optionA");
                nkx::radio(ctx, option_left, option::b, "optionB");
                nkx::radio(ctx, option_left, option::c, "optionC");
            }
            nkx_row(ctx, 30, 3, 80.0f) {
                const nkx::toggle_options right{.align = nkx::align::right, .box_right = true};
                nkx::radio(ctx, right, option_right, option::a, "optionA");
                nkx::radio(ctx, right, option_right, option::b, "optionB");
                nkx::radio(ctx, right, option_right, option::c, "optionC");
            }

            nkx_grid(ctx, 30, nkx::px(120), nkx::px(150)) {
                nkx::label(ctx, "Slider int");
                nkx::slider(ctx, int_slider, 0, 10, 1);
                nkx::label(ctx, "Slider float");
                nkx::slider(ctx, float_slider, 0, 5, 0.5f);
                nkx::label(ctx, "Progressbar: ", progress);
                nkx::progress(ctx, {.editable = true}, progress, 100);
            }

            nkx_grid(ctx, 40, nkx::px(120), nkx::px(150)) {
                const nkx::knob_options knob{.zero = nkx::heading::down, .dead_zone = 60.0f};
                nkx::label(ctx, "Knob int: ", int_knob);
                nkx::knob(ctx, knob, int_knob, 0, 10, 1);
                nkx::label(ctx, "Knob float: ", nkx::fixed(float_knob, 2));
                nkx::knob(ctx, knob, float_knob, 0, 5, 0.5f);
            }

            nkx_grid(ctx, 25, nkx::px(120), nkx::px(150)) {
                nkx::label(ctx, "Property float:");
                nkx::property(ctx, {.drag_speed = 0.2f}, "Float:", property_float, 0, 64, 0.1f);
                nkx::label(ctx, "Property int:");
                nkx::property(ctx, {.drag_speed = 1.0f}, "Int:", property_int, 0, 100, 1);
                nkx::label(ctx, "Property neg:");
                nkx::property(ctx, {.drag_speed = 1.0f}, "Neg:", property_neg, -10, 10, 1);
            }

            nkx_row(ctx, 25, 1) {
                nkx::label(ctx, "Range:");
            }
            nkx_grid(ctx, 25, 3) {
                const nkx::property_options slow{.drag_speed = 0.2f};
                nkx::property(ctx, slow, "#min:", range_float_min, 0, range_float_max, 1.0f);
                nkx::property(ctx, slow, "#float:", range_float_value, range_float_min, range_float_max, 1.0f);
                nkx::property(ctx, slow, "#max:", range_float_max, range_float_min, 100, 1.0f);

                const nkx::property_options fast{.drag_speed = 10.0f};
                nkx::property(ctx, fast, "#min:", range_int_min, INT_MIN, range_int_max, 1);
                nkx::property(ctx, fast, "#neg:", range_int_value, range_int_min, range_int_max, 1);
                nkx::property(ctx, fast, "#max:", range_int_max, range_int_min, INT_MAX, 1);
            }

            nkx_row(ctx, 2) {
                nkx::label(ctx, "Hidden Label:");
                nkx::property(ctx, {.drag_speed = 10.0f}, "##Hidden Label", range_int_value_hidden,
                             range_int_min, INT_MAX, 1);
            }
        }
    }
}
