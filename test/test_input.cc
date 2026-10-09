/**
 * @file test_input.cc
 * @brief Unit tests for nkx::clicked (right, middle and double clicks on widgets)
 */

#include <doctest/doctest.h>
#include <nuklearpp/edit.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/value.hh>

#include <string>

#include "widget_frames.hh"

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    auto button_at(nk_buttons button, int x, int y, bool down) {
        return [=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, button, x, y, down ? nk_true : nk_false);
        };
    }

    /// Presses and releases `button` over the widget's cell at `fraction` of its width: true if either frame fired
    template<typename Widget>
    bool click_with(Widget& w, nk_buttons button, float fraction = 0.5f) {
        const bool pressed = w.frame(button_at(button, w.x_at(fraction), w.y_mid(), true));
        const bool released = w.frame(button_at(button, w.x_at(fraction), w.y_mid(), false));
        return pressed || released;
    }

    template<typename Widget>
    int fired_frames(Widget& w, nk_buttons button) {
        const bool pressed = w.frame(button_at(button, w.x_at(0.5f), w.y_mid(), true));
        const bool released = w.frame(button_at(button, w.x_at(0.5f), w.y_mid(), false));
        return (pressed ? 1 : 0) + (released ? 1 : 0);
    }
}

TEST_SUITE("nuklearpp_input") {

    TEST_CASE("clicked takes a widget result or a rect") {
        static_assert(nkx::detail::has_bounds<nkx::display_result>);
        static_assert(nkx::detail::has_bounds<nkx::widget_result>);
        static_assert(!nkx::detail::has_bounds<int>);
        CHECK(true);
    }

    TEST_CASE("a right click on a label fires once; a left click doesn't count as right") {
        auto w = make_widget([](nkx::context_ref ctx) {
            const auto label = nkx::label(ctx, "Row");
            return nkx::clicked(ctx, label, nkx::mouse_button::right);
        });
        CHECK(fired_frames(w, NK_BUTTON_RIGHT) == 1);
        CHECK_FALSE(click_with(w, NK_BUTTON_LEFT));
    }

    TEST_CASE("middle and double clicks, and a rect instead of a result") {
        auto middle = make_widget([](nkx::context_ref ctx) {
            const auto label = nkx::label(ctx, "Row");
            return nkx::clicked(ctx, label.bounds, nkx::mouse_button::middle);
        });
        CHECK(click_with(middle, NK_BUTTON_MIDDLE));

        bool selected = false;
        auto twice = make_widget([&selected](nkx::context_ref ctx) {
            const auto row = nkx::selectable(ctx, selected, "file.txt");
            return nkx::clicked(ctx, row, nkx::mouse_button::double_click);
        });
        CHECK(click_with(twice, NK_BUTTON_DOUBLE));
    }

    TEST_CASE("no click outside the cell, while a popup blocks the window, or while disabled") {
        auto half = make_widget([](nkx::context_ref ctx) {
            const auto label = nkx::label(ctx, "Row");
            return nkx::clicked(ctx, nk_rect(label.bounds.x, label.bounds.y, label.bounds.w / 2, label.bounds.h),
                               nkx::mouse_button::right);
        });
        CHECK_FALSE(click_with(half, NK_BUTTON_RIGHT, 0.75f)); // in the cell, outside the rect
        CHECK(click_with(half, NK_BUTTON_RIGHT, 0.25f));

        bool open = true;
        auto blocked = make_widget([&open](nkx::context_ref ctx) {
            const auto label = nkx::label(ctx, "Row");
            const bool hit = nkx::clicked(ctx, label, nkx::mouse_button::right);
            nkx_popup(ctx, open, "over", {200, 300, 100, 50}) {}
            return hit;
        });
        CHECK_FALSE(click_with(blocked, NK_BUTTON_RIGHT));

        auto disabled = make_widget([](nkx::context_ref ctx) {
            bool hit = false;
            nkx_disabled(ctx, true) {
                const auto label = nkx::label(ctx, "Row");
                hit = nkx::clicked(ctx, label, nkx::mouse_button::right);
            }
            return hit;
        });
        CHECK_FALSE(click_with(disabled, NK_BUTTON_RIGHT));
    }

    TEST_CASE("a left click needs the press inside; other buttons count a release inside") {
        const auto drag_into = [](auto& w, nk_buttons button) {
            const bool pressed = w.frame(button_at(button, w.x_at(0.25f), w.y_mid() + 200, true)); // outside
            const bool released = w.frame(button_at(button, w.x_at(0.25f), w.y_mid(), false));     // inside
            return pressed || released;
        };
        auto left = make_widget([](nkx::context_ref ctx) {
            return nkx::clicked(ctx, nkx::label(ctx, "Row"), nkx::mouse_button::left);
        });
        auto right = make_widget([](nkx::context_ref ctx) {
            return nkx::clicked(ctx, nkx::label(ctx, "Row"), nkx::mouse_button::right);
        });
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
        CHECK_FALSE(drag_into(left, NK_BUTTON_LEFT));
        CHECK(drag_into(right, NK_BUTTON_RIGHT)); // Nuklear keeps no press position for the right button
#else
        CHECK_FALSE(drag_into(left, NK_BUTTON_LEFT)); // press-trigger builds fire on the press, here outside
        CHECK_FALSE(drag_into(right, NK_BUTTON_RIGHT));
#endif
    }

    TEST_CASE("input view: mouse position, delta, wheel and buttons this frame") {
        frames f;
        nkx::input_view seen(nkx::context_ref(&f.ctx));
        struct nk_vec2 pos{}, delta{}, wheel{};
        bool pressed = false, down = false, released = false, hovering = false, was_hovering = false;
        const auto body = [&](nkx::context_ref ctx) {
            const auto in = nkx::input(ctx);
            pos = in.mouse_position();
            delta = in.mouse_delta();
            wheel = in.wheel();
            pressed = in.mouse_pressed(nkx::mouse_button::right);
            down = in.mouse_down(nkx::mouse_button::right);
            released = in.mouse_released(nkx::mouse_button::right);
            hovering = in.hovering(nk_rect(0, 0, 50, 50));
            was_hovering = in.was_hovering(nk_rect(0, 0, 20, 30));
        };
        f.run([](nk_context* c) { nk_input_motion(c, 10, 20); }, body);
        f.run([](nk_context* c) { nk_input_motion(c, 30, 25); nk_input_scroll(c, nk_vec2(0, -2)); }, body);
        CHECK(pos.x == doctest::Approx(30));
        CHECK(delta.x == doctest::Approx(20));
        CHECK(delta.y == doctest::Approx(5));
        CHECK(wheel.y == doctest::Approx(-2));
        CHECK(hovering);
        CHECK(was_hovering); // last frame's (10, 20)
        // A button change zeroes the frame's mouse delta (Nuklear's fix for touch input), so it gets its own frame
        f.run([](nk_context* c) { nk_input_button(c, NK_BUTTON_RIGHT, 30, 25, nk_true); }, body);
        CHECK(pressed);
        CHECK(down);
        CHECK_FALSE(released);

        f.run([](nk_context* c) { nk_input_button(c, NK_BUTTON_RIGHT, 30, 25, nk_false); }, body);
        CHECK(released);
        CHECK_FALSE(down);
        CHECK(wheel.y == doctest::Approx(0)); // the wheel is per frame

        // A tap within one frame (a touchpad's) is both a press and a release
        f.run([](nk_context* c) {
            nk_input_button(c, NK_BUTTON_RIGHT, 30, 25, nk_true);
            nk_input_button(c, NK_BUTTON_RIGHT, 30, 25, nk_false);
        }, body);
        CHECK(pressed);
        CHECK(released);
        CHECK_FALSE(down);
        f.run([](nk_context*) {}, body);
        CHECK_FALSE(pressed);
        CHECK_FALSE(released);
    }

    TEST_CASE("input view: keys and typed text") {
        frames f;
        bool enter_pressed = false, shift_down = false, shift_released = false;
        std::string typed;
        const auto body = [&](nkx::context_ref ctx) {
            const auto in = nkx::input(ctx);
            enter_pressed = in.key_pressed(nkx::input_key::enter);
            shift_down = in.key_down(nkx::input_key::shift);
            shift_released = in.key_released(nkx::input_key::shift);
            typed = std::string(in.text());
        };
        f.run([](nk_context* c) {
            nk_input_key(c, NK_KEY_ENTER, nk_true);
            nk_input_key(c, NK_KEY_SHIFT, nk_true);
            nk_input_char(c, 'h');
            nk_input_unicode(c, 0x00e9); // é, two bytes of UTF-8
        }, body);
        CHECK(enter_pressed);
        CHECK(shift_down);
        CHECK(typed == "h\xc3\xa9");
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_SHIFT, nk_false); }, body);
        CHECK_FALSE(shift_down);
        CHECK(shift_released);
        CHECK(typed.empty());
    }

    TEST_CASE("wants_keyboard while a text field or a typed-into property has the keyboard") {
        frames f;
        std::string text;
        float value = 1.0f;
        struct nk_rect field{}, prop{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                field = nkx::edit(ctx, text).bounds;
            }
            nkx_row(ctx, 30, 1) {
                prop = nkx::property(ctx, "#value", value, 0.0f, 10.0f, 1.0f).bounds;
            }
        };
        const auto click = [&](struct nk_rect r, float at = 0.5f) {
            const int x = static_cast<int>(r.x + r.w * at), y = static_cast<int>(r.y + r.h / 2);
            f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
            f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        };
        f.run(no_input, body);
        CHECK_FALSE(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
        click(field);
        CHECK(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
        click(nk_rect(field.x, field.y + 150, field.w, field.h)); // empty space: the field lets go
        CHECK_FALSE(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
        // A click on a property's value starts typing into it: the value is drawn right-aligned, just left of the
        // right arrow (a click elsewhere on the property drags it instead)
        click(nk_rect(prop.x + prop.w - 40, prop.y, 20, prop.h));
        CHECK(nkx::wants_keyboard(nkx::context_ref(&f.ctx)));
    }
}
