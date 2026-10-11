/**
 * @file 04_widgets.cc
 * @brief Tutorial, chapter 4: labels, buttons, check boxes, radio buttons, selectables, sliders, knobs, properties,
 * progress bars, combo boxes and the color picker, and what each widget returns
 *
 * See docs/tutorial/04-widgets.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <array>
#include <cstddef>

namespace {
    using nkx::window_flags;

    enum class size { small, medium, large };

    constexpr std::array<const char*, 4> fruits{"Apple", "Banana", "Cherry", "Damson"};
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 4: widgets and values", .width = 900, .height = 640}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            // The frame loop is also a clock: while running, the job advances one step a frame
            if (m_running && m_done < job_steps) {
                ++m_done;
            }
            build_choices(ctx);
            build_values(ctx);
        }

    private:
        /// Labels, buttons and the widgets that choose
        void build_choices(nkx::context_ref ctx) {
            nkx_window(ctx, "Text and choices", nkx::rect(10, 10, 430, 620),
                       window_flags::title | window_flags::border | window_flags::movable) {
                heading(ctx, "Labels");
                nkx_row(ctx, 22, 3) {
                    nkx::label(ctx, "Left");
                    nkx::label(ctx, nkx::align::center, "Center");
                    nkx::label(ctx, nkx::align::right, "Right");
                }
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, nkx::color{255, 190, 80}, "A label in a color of its own");
                }
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, "Volume: ", nkx::fixed(m_volume, 1), "%, copies: ", m_count);
                }
                nkx_row(ctx, 40, 1) {
                    nkx::label_wrap(ctx, "A wrapped label breaks its text into lines at spaces, as many as fit "
                                         "in the height of its row.");
                }

                heading(ctx, "Buttons");
                nkx_row(ctx, 30, 3) {
                    if (nkx::button(ctx, "Plain")) {
                        m_count = 1;
                    }
                    if (nkx::button(ctx, nkx::symbol::plus, "Add")) {
                        ++m_count;
                    }
                    if (nkx::button(ctx, "Next ", nkx::symbol::triangle_right)) {
                        m_fruit = (m_fruit + 1) % fruits.size();
                    }
                }
                nkx_row(ctx, 30, nkx::px(30), nkx::fill, nkx::px(30)) {
                    // repeat: fires every frame while held down
                    if (nkx::button(ctx, {.repeat = true}, nkx::symbol::minus) && m_count > 0) {
                        --m_count;
                    }
                    nkx::label(ctx, nkx::align::center, "Copies: ", m_count);
                    if (nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)) {
                        ++m_count;
                    }
                }
                nkx_row(ctx, 30, 2) {
                    const nkx::button_result hover = nkx::button(ctx, "Hover me");
                    nkx::label(ctx, hover.active ? "pressed" : hover.hovered ? "the mouse is over it" : "");
                }

                heading(ctx, "Check boxes");
                nkx_row(ctx, 22, 1) {
                    nkx::checkbox(ctx, m_sound, "Sound");
                }
                // One bit each of the other window's flags
                nkx_grid(ctx, 22, 2) {
                    nkx::checkbox(ctx, m_values_flags, window_flags::movable, "Values: movable");
                    nkx::checkbox(ctx, m_values_flags, window_flags::scalable, "Values: scalable");
                    nkx::checkbox(ctx, m_values_flags, window_flags::minimizable, "Values: minimizable");
                    nkx::checkbox(ctx, m_values_flags, window_flags::border, "Values: border");
                }

                heading(ctx, "Radio buttons");
                nkx_row(ctx, 22, 3) {
                    nkx::radio(ctx, m_size, size::small, "Small");
                    nkx::radio(ctx, m_size, size::medium, "Medium");
                    nkx::radio(ctx, m_size, size::large, "Large");
                }

                heading(ctx, "Selectable rows");
                for (std::size_t i = 0; i < fruits.size(); ++i) {
                    nkx_row(ctx, 22, 1) {
                        nkx::selectable(ctx, m_fruit, i, fruits[i]);
                    }
                }
            }
        }

        /// The widgets that edit numbers, and the color picker
        void build_values(nkx::context_ref ctx) {
            nkx_window(ctx, "Values", nkx::rect(450, 10, 440, 620), m_values_flags | window_flags::title) {
                heading(ctx, "Slider");
                nkx::widget_result volume;
                nkx_row(ctx, 25, nkx::px(70), nkx::fill, nkx::px(50)) {
                    nkx::label(ctx, "Volume");
                    volume = nkx::slider(ctx, m_volume, 0.0f, 100.0f, 0.5f);
                    nkx::label(ctx, nkx::align::right, nkx::fixed(m_volume, 1));
                }
                if (volume.changed) {
                    ++m_volume_changes; // a side effect: once per change, not once per frame
                }
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, volume.active ? "Dragging" : volume.hovered ? "Hovered" : "Idle",
                               ", changed in ", m_volume_changes, " frames");
                }

                heading(ctx, "Knob and properties");
                nkx_row(ctx, 60, nkx::px(60), nkx::fill) {
                    nkx::knob(ctx, m_angle, 0, 360, 5);
                    nkx::label(ctx, "Angle: ", m_angle, " degrees");
                }
                nkx_row(ctx, 25, 2) {
                    nkx::property(ctx, "#Width:", m_width, 1, 4096, 1);
                    nkx::property(ctx, "#Zoom:", m_zoom, 0.1, 10.0, 0.1);
                }

                heading(ctx, "Progress bars");
                nkx_row(ctx, 25, nkx::px(80), nkx::fill) {
                    if (nkx::button(ctx, m_running ? "Stop" : m_done == job_steps ? "Again" : "Start")) {
                        if (m_done == job_steps) {
                            m_done = 0;
                        }
                        m_running = !m_running;
                    }
                    nkx::progress(ctx, m_done, job_steps);
                }
                nkx_row(ctx, 25, nkx::fill, nkx::px(60)) {
                    nkx::progress(ctx, {.editable = true}, m_level, 100);
                    nkx::label(ctx, nkx::align::right, m_level, "%");
                }

                heading(ctx, "Combo boxes");
                nkx_row(ctx, 25, 2) {
                    nkx::combo(ctx, m_fruit, fruits);
                    nkx::combo(ctx, m_size, {{size::small, "Small"}, {size::medium, "Medium"},
                                             {size::large, "Large"}});
                }

                heading(ctx, "Color picker");
                nkx_row(ctx, 120, 1) {
                    nkx::color_picker(ctx, m_color);
                }
                nkx_row(ctx, 25, nkx::px(60), nkx::fill) {
                    if (nkx::color_button(ctx, m_color)) {
                        m_color = nk_colorf{0.9f, 0.5f, 0.1f, 1.0f};
                    }
                    nkx::label(ctx, "Red ", nkx::fixed(m_color.r, 2), ", green ", nkx::fixed(m_color.g, 2),
                               ", blue ", nkx::fixed(m_color.b, 2));
                }
            }
        }

        /// A one-line caption above each example
        static void heading(nkx::context_ref ctx, const char* text) {
            nkx_row(ctx, 22, 1) {
                nkx::label(ctx, nkx::color{140, 200, 255}, text);
            }
        }

        static constexpr int job_steps = 300;

        // Every value the widgets show and change lives here, in the program
        float m_volume = 40.0f;
        int m_count = 1;
        bool m_sound = true;
        nkx::flags<window_flags> m_values_flags = window_flags::border | window_flags::movable;
        size m_size = size::medium;
        std::size_t m_fruit = 0;
        int m_volume_changes = 0;
        int m_angle = 90;
        int m_width = 640;
        double m_zoom = 1.5;
        bool m_running = false;
        int m_done = 0;
        int m_level = 30;
        nk_colorf m_color{0.9f, 0.5f, 0.1f, 1.0f};
};

SDLPP_MAIN(chapter_app)
