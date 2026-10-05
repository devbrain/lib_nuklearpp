/**
 * @file combo.cc
 * @brief Widgets / "Combo": combos are not only lists: a header shows a value, and a popup holds whatever changes it
 */

#include "widgets.hh"

#include "overview/common.hh"

#include <algorithm>

namespace gallery::overview::widgets {
    namespace {
        constexpr std::array<const char*, 5> weapons{"Fist", "Pistol", "Shotgun", "Plasma", "BFG"};

        /// A slider editing one byte of a color, after its label
        void color_slider(nkx::context_ref ctx, const char* label, nk_byte& channel) {
            nkx::label(ctx, label);
            int value = channel;
            if (nkx::slider(ctx, value, 0, 255, 5)) {
                channel = static_cast<nk_byte>(value);
            }
        }

        /// A calendar in a dropdown: month and year between arrows, then the days; `picked` is set once it opens
        void date_picker(nkx::context_ref ctx, std::tm& date, bool& picked) {
            static constexpr std::array<const char*, 12> months{"January", "February", "March", "April", "May",
                                                                "June", "July", "August", "September", "October",
                                                                "November", "December"};
            static constexpr std::array<const char*, 7> week_days{"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
            static constexpr std::array<int, 12> month_days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

            const std::string header = zero_padded(date.tm_mday, 2) + "-" + zero_padded(date.tm_mon + 1, 2) + "-" +
                                       std::to_string(date.tm_year + 1900);
            nkx_dropdown(ctx, {350, 400}, header) {
                picked = true;
                const int year = date.tm_year + 1900;
                const bool leap_year = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
                const auto month = static_cast<std::size_t>(date.tm_mon);
                const int days = month_days[month] + ((month == 1 && leap_year) ? 1 : 0);

                // Header: month and year between two arrows
                nkx_row(ctx, 20, 3) {
                    nkx_width(ctx, nkx::ratio(0.05f)) {
                        if (nkx::button(ctx, nkx::symbol::triangle_left)) {
                            if (date.tm_mon == 0) {
                                date.tm_mon = 11;
                                date.tm_year = std::max(0, date.tm_year - 1);
                            } else {
                                --date.tm_mon;
                            }
                        }
                    }
                    nkx_width(ctx, nkx::ratio(0.9f)) {
                        nkx::label(ctx, {.align = nkx::align::center | nkx::align::middle}, months[month], " ", year);
                    }
                    nkx_width(ctx, nkx::ratio(0.05f)) {
                        if (nkx::button(ctx, nkx::symbol::triangle_right)) {
                            if (date.tm_mon == 11) {
                                date.tm_mon = 0;
                                ++date.tm_year;
                            } else {
                                ++date.tm_mon;
                            }
                        }
                    }
                }

                // The weekday of the 1st (good old formula)
                const int year_n = date.tm_mon < 2 ? year - 1 : year;
                const int y = year_n % 100;
                const int c = year_n / 100;
                const int m = static_cast<int>(2.6 * static_cast<double>(((date.tm_mon + 10) % 12) + 1) - 0.2);
                const int week_day = (((1 + m + y + y / 4 + c / 4 - 2 * c) % 7) + 7) % 7;

                nkx_grid(ctx, 35, 7) {
                    for (const char* name : week_days) {
                        nkx::label(ctx, {.align = nkx::align::center | nkx::align::middle}, name);
                    }
                    if (week_day > 0) {
                        nkx::spacing(ctx, week_day);
                    }
                    for (int day = 1; day <= days; ++day) {
                        if (nkx::button(ctx, day)) {
                            date.tm_mday = day;
                            nkx::menu_close(ctx);
                        }
                    }
                }
            }
        }
    }

    void combo_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Combo") {
            if (!time_picked || !date_picked) {
                // keep time and date current until the user picks one
                const std::time_t now = std::time(nullptr);
                const std::tm* local = std::localtime(&now);
                if (!time_picked) time = *local;
                if (!date_picked) date = *local;
            }

            nkx_grid(ctx, 25, 1, 200.0f) {
                nkx::combo(ctx, {.size = {200, 200}, .item_height = 25}, weapon, weapons);

                // a color edited with sliders
                nkx_dropdown(ctx, {200, 200}, color) {
                    nkx_grid(ctx, 30, nkx::ratio(0.15f), nkx::ratio(0.85f)) {
                        color_slider(ctx, "R:", color.r);
                        color_slider(ctx, "G:", color.g);
                        color_slider(ctx, "B:", color.b);
                        color_slider(ctx, "A:", color.a);
                    }
                }

                // a color edited with a color picker, as RGB or as HSV
                nkx_dropdown(ctx, {200, 400}, picked_color) {
                    nkx_row(ctx, 120, 1) {
                        nkx::color_picker(ctx, picked_color);
                    }
                    nkx_row(ctx, 25, 2) {
                        nkx::radio(ctx, picked_mode, color_mode::rgb, "RGB");
                        nkx::radio(ctx, picked_mode, color_mode::hsv, "HSV");
                    }
                    nkx_grid(ctx, 25, 1) {
                        if (picked_mode == color_mode::rgb) {
                            const nkx::property_options fine{.drag_speed = 0.005f};
                            nkx::property(ctx, fine, "#R:", picked_color.r, 0, 1, 0.01f);
                            nkx::property(ctx, fine, "#G:", picked_color.g, 0, 1, 0.01f);
                            nkx::property(ctx, fine, "#B:", picked_color.b, 0, 1, 0.01f);
                            nkx::property(ctx, fine, "#A:", picked_color.a, 0, 1, 0.01f);
                        } else {
                            std::array<float, 4> hsva{};
                            nk_colorf_hsva_fv(hsva.data(), picked_color);
                            const nkx::property_options coarse{.drag_speed = 0.05f};
                            nkx::property(ctx, coarse, "#H:", hsva[0], 0, 1, 0.01f);
                            nkx::property(ctx, coarse, "#S:", hsva[1], 0, 1, 0.01f);
                            nkx::property(ctx, coarse, "#V:", hsva[2], 0, 1, 0.01f);
                            nkx::property(ctx, coarse, "#A:", hsva[3], 0, 1, 0.01f);
                            picked_color = nk_hsva_colorfv(hsva.data());
                        }
                    }
                }

                // progress bars, with their total in the header
                nkx_dropdown(ctx, {200, 200}, progress[0] + progress[1] + progress[2] + progress[3]) {
                    nkx_grid(ctx, 30, 1) {
                        for (std::size_t& p : progress) {
                            nkx::progress(ctx, {.editable = true}, p, 100);
                        }
                    }
                }

                // checkboxes, with the number checked in the header
                const auto checked = static_cast<std::size_t>(std::ranges::count(checks, true));
                nkx_dropdown(ctx, {200, 200}, checked) {
                    nkx_grid(ctx, 30, 1) {
                        for (std::size_t i = 0; i < 4; ++i) {
                            nkx::checkbox(ctx, checks[i], weapons[i]);
                        }
                    }
                }

                // a position, shown as text
                nkx_dropdown(ctx, {200, 200}, nkx::fixed(position[0], 2), ", ", nkx::fixed(position[1], 2), ", ",
                             nkx::fixed(position[2], 2)) {
                    nkx_grid(ctx, 25, 1) {
                        const nkx::property_options half{.drag_speed = 0.5f};
                        nkx::property(ctx, half, "#X:", position[0], -1024, 1024, 1);
                        nkx::property(ctx, half, "#Y:", position[1], -1024, 1024, 1);
                        nkx::property(ctx, half, "#Z:", position[2], -1024, 1024, 1);
                    }
                }

                // a value picked from a chart
                nkx_dropdown(ctx, {200, 250}, nkx::fixed(chart_value, 1)) {
                    static constexpr std::array values{26.0f, 13.0f, 30.0f, 15.0f, 25.0f, 10.0f, 20.0f,
                                                       40.0f, 12.0f, 8.0f, 22.0f, 28.0f, 5.0f};
                    nkx_row(ctx, 150, 1) {
                        if (const auto r = nkx::chart(ctx, nkx::columns(values, {.min = 0, .max = 50}))) {
                            chart_value = r.clicked_point->value;
                            nkx::menu_close(ctx);
                        }
                    }
                }

                // time
                nkx_dropdown(ctx, {200, 250}, zero_padded(time.tm_hour, 2), ":", zero_padded(time.tm_min, 2), ":",
                             zero_padded(time.tm_sec, 2)) {
                    time_picked = true;
                    nkx_grid(ctx, 25, 1) {
                        const nkx::property_options one{.drag_speed = 1.0f};
                        nkx::property(ctx, one, "#S:", time.tm_sec, 0, 60, 1);
                        nkx::property(ctx, one, "#M:", time.tm_min, 0, 60, 1);
                        nkx::property(ctx, one, "#H:", time.tm_hour, 0, 23, 1);
                    }
                }

                // date: a calendar
                date_picker(ctx, date, date_picked);
            }
        }
    }
}
