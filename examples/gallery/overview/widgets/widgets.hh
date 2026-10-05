#pragma once

/**
 * @file widgets.hh
 * @brief The overview's "Widgets" tab: one section per kind of widget, as in overview.c
 */

#include <nuklearpp/nuklearpp.hh>

#include <array>
#include <cstddef>
#include <ctime>
#include <string>

namespace gallery::overview::widgets {
    /// "Text": aligned, colored and wrapped labels
    void text_section(nkx::context_ref ctx);

    /// "Button": text, repeater, color and symbol buttons
    void button_section(nkx::context_ref ctx);

    /// "Basic": checkboxes, radio buttons, sliders, knobs, progress bars, properties
    struct basic_section {
        enum class option { a, b, c };

        bool check_left_left{false};
        bool check_left_right{false};
        bool check_right_left{false};
        bool check_right_right{false};
        option option_left{option::a};
        option option_right{option::a};
        int int_slider{5};
        float float_slider{2.5f};
        int int_knob{5};
        float float_knob{2.5f};
        std::size_t progress{40};
        float property_float{2};
        int property_int{10};
        int property_neg{10};
        float range_float_min{0};
        float range_float_max{100};
        float range_float_value{50};
        int range_int_min{0};
        int range_int_value{2048};
        int range_int_max{4096};
        int range_int_value_hidden{2048};

        void draw(nkx::context_ref ctx);
    };

    /// "Inactive": a button disabled by a checkbox
    struct inactive_section {
        bool inactive{true};

        void draw(nkx::context_ref ctx);
    };

    /// "Selectable": a list and a 4x4 "lights out" grid
    struct selectable_section {
        std::array<bool, 4> list{false, false, true, false};
        std::array<bool, 16> grid{true, false, false, false, false, true, false, false,
                                  false, false, true, false, false, false, false, true};

        void draw(nkx::context_ref ctx);
    };

    /// "Combo": a list, and dropdowns whose popups edit a color, progress bars, checkboxes, a position, a chart
    /// value, a time and a date
    struct combo_section {
        enum class color_mode { rgb, hsv };

        int weapon{0};
        struct nk_color color{130, 50, 50, 255};
        struct nk_colorf picked_color{0.509f, 0.705f, 0.2f, 1.0f};
        color_mode picked_mode{color_mode::rgb};
        std::array<std::size_t, 4> progress{20, 40, 10, 90};
        std::array<bool, 5> checks{};
        std::array<float, 3> position{};
        float chart_value{8.0f};
        bool time_picked{false}; ///< the time follows the clock until one is picked
        bool date_picked{false}; ///< the same for the date
        std::tm time{};
        std::tm date{};

        void draw(nkx::context_ref ctx);
    };

    /// "Input": filtered fields, a password, a box, a field that submits on Enter
    struct input_section {
        std::array<std::string, 6> filtered{};
        std::string password;
        std::string field;
        std::string field2;
        std::string box;
        std::string submit;

        void draw(nkx::context_ref ctx);
    };

    /// "Horizontal Rule"
    void rule_section(nkx::context_ref ctx);

    /// The whole tab
    struct tab {
        basic_section basic;
        inactive_section inactive;
        selectable_section selectable;
        combo_section combo;
        input_section input;

        void draw(nkx::context_ref ctx);
    };
}
