/**
 * @file widget_frames.hh
 * @brief Test harness: runs whole Nuklear frames with simulated mouse input, and records the text drawn
 */

#pragma once

#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace test_support {
    inline nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }

    struct drawn_text {
        std::string text;
        float x;
        float y = 0;
        const struct nk_user_font* font = nullptr; ///< the font it was drawn with
    };

    inline constexpr auto no_input = [](nk_context*) {};

    /// A context that runs whole frames: input first, then one 408x600 window
    struct frames {
        nk_user_font font = make_font();
        nk_context ctx{};
        std::vector<drawn_text> texts; ///< text drawn by the last frame
        std::vector<struct nk_rect> filled_circles; ///< filled circles drawn by the last frame (e.g. symbols)

        struct drawn_image {
            struct nk_rect bounds;
            int id;               ///< the image's handle id
            struct nk_color tint;
        };
        std::vector<drawn_image> images; ///< images drawn by the last frame

        frames() { nk_init_default(&ctx, &font); }
        ~frames() { nk_free(&ctx); }

        frames(const frames&) = delete;
        frames& operator=(const frames&) = delete;

        template<typename Input, typename Body>
        void run(Input&& input, Body&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            if (nk_begin(&ctx, "Widgets", nk_rect(0, 0, 408, 600), 0)) {
                body(nkx::context_ref(&ctx));
            }
            nk_end(&ctx);

            texts.clear();
            filled_circles.clear();
            images.clear();
            const struct nk_command* cmd = nullptr;
            nk_foreach(cmd, &ctx) {
                if (cmd->type == NK_COMMAND_CIRCLE_FILLED) {
                    const auto* c = reinterpret_cast<const struct nk_command_circle_filled*>(cmd);
                    filled_circles.push_back(nk_rect(c->x, c->y, c->w, c->h));
                }
                if (cmd->type == NK_COMMAND_IMAGE) {
                    const auto* i = reinterpret_cast<const struct nk_command_image*>(cmd);
                    images.push_back({nk_rect(i->x, i->y, i->w, i->h), i->img.handle.id, i->col});
                }
                if (cmd->type == NK_COMMAND_TEXT) {
                    const auto* t = reinterpret_cast<const struct nk_command_text*>(cmd);
                    texts.push_back({std::string(t->string, static_cast<std::size_t>(t->length)),
                                     static_cast<float>(t->x), static_cast<float>(t->y), t->font});
                }
            }
            nk_clear(&ctx);
        }

        [[nodiscard]] bool drew(const std::string& text) const {
            for (const auto& t : texts) {
                if (t.text == text) {
                    return true;
                }
            }
            return false;
        }
    };

    /**
     * @brief Runs `widget` alone in a 30 px row each frame; clicks land at a fraction of its cell's width.
     *
     * `widget(ctx)` places the widget and returns its result.
     */
    template<typename Widget>
    struct one_widget {
        frames f;
        Widget widget;
        struct nk_rect cell{};

        explicit one_widget(Widget w) : widget(std::move(w)) {
            f.run(no_input, [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) {
                    cell = nkx::next_widget_bounds(ctx);
                    (void)widget(ctx);
                }
            });
        }

        [[nodiscard]] int x_at(float fraction) const { return static_cast<int>(cell.x + cell.w * fraction); }
        [[nodiscard]] int y_mid() const { return static_cast<int>(cell.y + cell.h / 2); }

        template<typename Input>
        auto frame(Input&& input) {
            decltype(widget(std::declval<nkx::context_ref>())) result{};
            f.run(std::forward<Input>(input), [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) { result = widget(ctx); }
            });
            return result;
        }

        auto press(float fraction = 0.5f) {
            return frame([this, fraction](nk_context* c) {
                nk_input_motion(c, x_at(fraction), y_mid());
                nk_input_button(c, NK_BUTTON_LEFT, x_at(fraction), y_mid(), nk_true);
            });
        }

        auto release(float fraction = 0.5f) {
            return frame([this, fraction](nk_context* c) {
                nk_input_button(c, NK_BUTTON_LEFT, x_at(fraction), y_mid(), nk_false);
            });
        }

        auto idle() { return frame(no_input); }

        /// A full click: press and release at the same point; returns the frame where `changed`/`clicked` fired
        auto click(float fraction = 0.5f) {
            auto pressed = press(fraction);
            auto released = release(fraction);
            return static_cast<bool>(pressed) ? pressed : released;
        }
    };

    template<typename Widget>
    one_widget<Widget> make_widget(Widget w) {
        return one_widget<Widget>(std::move(w));
    }
}
