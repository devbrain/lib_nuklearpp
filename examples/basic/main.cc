/**
 * @file main.cc
 * @brief The smallest nuklearpp application: a window with labels, buttons and a slider, on the lib_sdlpp backend
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

class basic_app : public examples::app {
    public:
        basic_app()
            : app({.title = "Nuklear++ basic example", .width = 800, .height = 600}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            using nkx::window_flags;
            constexpr auto flags = window_flags::border | window_flags::movable | window_flags::scalable |
                                   window_flags::minimizable | window_flags::title;

            // nk_end runs when the window block ends, on every path (including the early return below)
            nkx_window(ctx, "Nuklear Modern App", nkx::rect(50, 50, 340, 300), flags) {
                nkx_row(ctx, 28, 1) {
                    nkx::label(ctx, {.align = nkx::align::center}, "Nuklear on lib_sdlpp");
                }

                nkx_row(ctx, 24, 1) {
                    nkx::label(ctx, "Library Version: ", nkx::version());
                }

                nkx_row(ctx, 30, 2) {
                    if (nkx::button(ctx, "Increment")) {
                        ++m_counter;
                    }
                    if (nkx::button(ctx, "Reset")) {
                        m_counter = 0;
                    }
                }

                nkx_row(ctx, 24, 1) {
                    nkx::label(ctx, "Counter value: ", m_counter);
                }

                // The slider fills the line; its value gets a fixed 110 px column on the right
                nkx_row(ctx, 25, nkx::fill, nkx::px(110)) {
                    nkx::slider(ctx, m_slider, 0, 100, 1);
                    nkx::label(ctx, {.align = nkx::align::right}, "Slider: ", nkx::fixed(m_slider, 1));
                }

                nkx_row(ctx, 32, 1) {
                    if (nkx::button(ctx, "Exit Application")) {
                        quit();
                    }
                }
            }
        }

    private:
        int m_counter{0};
        float m_slider{50.0f};
};

SDLPP_MAIN(basic_app)
