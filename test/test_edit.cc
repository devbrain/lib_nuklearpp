/**
 * @file test_edit.cc
 * @brief Unit tests for nkx::edit (std::string and nkx::text_editor), password fields and the unmasking logic
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/style.hh>

#include "widget_frames.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>

using test_support::frames;
using test_support::no_input;

namespace {
    /// Runs `field(ctx)` (returning edit_result) in a 30 px row each frame, and drives it like a user
    template<typename Field>
    struct typing {
        frames f;
        Field field;
        struct nk_rect bounds{};
        nkx::edit_result last;

        explicit typing(Field fn) : field(std::move(fn)) { frame(no_input); }

        template<typename Input>
        nkx::edit_result frame(Input&& input) {
            f.run(std::forward<Input>(input), [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) { last = field(ctx); bounds = last.bounds; }
            });
            return last;
        }

        nkx::edit_result click() {
            const int x = static_cast<int>(bounds.x + bounds.w / 2);
            const int y = static_cast<int>(bounds.y + bounds.h / 2);
            const auto pressed = frame([=](nk_context* c) {
                nk_input_motion(c, x, y);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            });
            frame([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); });
            return pressed;
        }

        nkx::edit_result type(const char* text) {
            return frame([text](nk_context* c) {
                for (const char* p = text; *p != '\0'; ++p) {
                    nk_input_char(c, *p);
                }
            });
        }

        nkx::edit_result key(nk_keys k) {
            const auto down = frame([k](nk_context* c) { nk_input_key(c, k, nk_true); });
            frame([k](nk_context* c) { nk_input_key(c, k, nk_false); });
            return down;
        }
    };

    template<typename Field>
    typing<Field> make_typing(Field fn) { return typing<Field>(std::move(fn)); }

    /// Nuklear drew a caret at a line's end where `caret` says: a filled rectangle with its (whole-pixel) bounds
    [[nodiscard]] bool drew_caret(const frames& f, const nkx::rect& caret) {
        const auto whole = [](float v) { return static_cast<float>(static_cast<short>(v)); };
        for (const struct nk_rect& r : f.filled_rects) {
            if (r.x == whole(caret.x) && r.y == whole(caret.y) && r.w == whole(caret.w) && r.h == whole(caret.h)) {
                return true;
            }
        }
        return false;
    }

    /// Where a field's text starts: its bounds less the edit style's padding and border
    [[nodiscard]] struct nk_vec2 text_origin(const nk_context& ctx, struct nk_rect bounds) {
        const struct nk_style_edit& s = ctx.style.edit;
        return nk_vec2(bounds.x + s.padding.x + s.border, bounds.y + s.padding.y + s.border);
    }

    /// A colour nothing else in a frame has, given to the fields' carets: what Nuklear fills in it is the caret's.
    inline constexpr struct nk_color k_caret_color{1, 2, 3, 255};

    void mark_caret(nk_context& ctx) {
        ctx.style.edit.cursor_normal = k_caret_color;
        ctx.style.edit.cursor_hover = k_caret_color;
    }

    /**
     * What Nuklear filled in k_caret_color last frame (its line caret at a line's end; inside the text, the cell
     * of the glyph after the cursor), cut to the scissor it was drawn under: what shows. None when it filled
     * nothing or the scissor hides all of it.
     */
    [[nodiscard]] std::optional<struct nk_rect> shown_caret_fill(const frames& f) {
        for (std::size_t i = 0; i < f.filled_rects.size(); ++i) {
            const struct nk_color c = f.filled_rect_colors[i];
            if (c.r != k_caret_color.r || c.g != k_caret_color.g || c.b != k_caret_color.b) {
                continue;
            }
            const struct nk_rect& r = f.filled_rects[i];
            const struct nk_rect& clip = f.filled_rect_clips[i];
            const float x0 = std::max(r.x, clip.x);
            const float y0 = std::max(r.y, clip.y);
            const float x1 = std::min(r.x + r.w, clip.x + clip.w);
            const float y1 = std::min(r.y + r.h, clip.y + clip.h);
            if (x1 <= x0 || y1 <= y0) {
                return std::nullopt;
            }
            return nk_rect(x0, y0, x1 - x0, y1 - y0);
        }
        return std::nullopt;
    }

    /// Equal to the whole pixel Nuklear's draw commands keep (they truncate to short)
    [[nodiscard]] bool same_pixel(float a, float b) {
        return std::abs(a - b) <= 1.0f;
    }

    /// `caret` is where `shown` is, each edge to the whole pixel
    [[nodiscard]] bool same_place(const nkx::rect& caret, const struct nk_rect& shown) {
        return same_pixel(caret.x, shown.x) && same_pixel(caret.y, shown.y) && same_pixel(caret.x + caret.w, shown.x + shown.w) &&
               same_pixel(caret.y + caret.h, shown.y + shown.h);
    }

    /// Runs a key's press and release frames
    template<typename Body>
    void press_key(frames& f, nk_keys k, Body&& body) {
        f.run([k](nk_context* c) { nk_input_key(c, k, nk_true); }, body);
        f.run([k](nk_context* c) { nk_input_key(c, k, nk_false); }, body);
    }
}

TEST_SUITE("nuklearpp_edit") {

    TEST_CASE("typing into a std::string field") {
        std::string text = "ab";
        auto t = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        CHECK_FALSE(t.last.focused);

        const auto clicked = t.click();
        CHECK(clicked.focus_gained);
        CHECK(clicked.focused);

        const auto typed = t.type("cd");
        CHECK(typed.changed);
        CHECK(static_cast<bool>(typed));
        CHECK(text == "abcd");

        CHECK_FALSE(t.frame(no_input).changed);

        CHECK(t.key(NK_KEY_BACKSPACE).changed);
        CHECK(text == "abc");
        CHECK(t.f.drew("abc"));
    }

    TEST_CASE("the string keeps its storage while typing") {
        std::string text;
        auto t = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        t.click();
        t.type("x");
        const char* storage = text.data();
        t.type("yz");
        t.type("w");
        CHECK(text == "xyzw");
        CHECK(text.data() == storage);
    }

    TEST_CASE("a field without the keyboard doesn't change") {
        std::string first = "1";
        std::string second = "2";
        frames f;
        nkx::edit_result r1;
        nkx::edit_result r2;
        struct nk_rect b1{};
        auto body = [&](nkx::context_ref ctx) {
            nkx_grid(ctx, 30, 1) {
                r1 = nkx::edit(ctx, first);
                b1 = r1.bounds;
                r2 = nkx::edit(ctx, second);
            }
        };
        f.run(no_input, body);
        const int x = static_cast<int>(b1.x + 5);
        const int y = static_cast<int>(b1.y + b1.h / 2);
        f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, body);
        CHECK(r1.changed);
        CHECK_FALSE(r2.changed);
        CHECK(second == "2");
    }

    TEST_CASE("filters and max_length") {
        std::string digits;
        auto t = make_typing([&digits](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.filter = nkx::filter::decimal, .max_length = 4}, digits);
        });
        t.click();
        t.type("1a2b");
        CHECK(digits == "12");
        t.type("3456");
        CHECK(digits == "1234");
    }

    TEST_CASE("max_length only stops the text growing: a longer text stays as it is, unfocused or focused; edits "
              "can't make it longer (§31.12)") {
        std::string text = "abcdefgh";
        char array[16] = "abcdefgh";
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, {.max_length = 4}, text); });
        auto a = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, {.max_length = 4}, array); });
        t.frame(no_input);
        a.click();
        a.type("x");
        CHECK(text == "abcdefgh");
        CHECK(std::string(array) == "abcdefgh");
        CHECK_FALSE(t.last.changed);
        t.click();
        CHECK(text == "abcdefgh");
        CHECK_FALSE(t.last.changed);
        t.type("x"); // (at the end: no room)
        CHECK(text == "abcdefgh");
        t.key(NK_KEY_BACKSPACE);
        CHECK(text == "abcdefg");
        t.type("xy"); // still past the limit: no room to grow
        CHECK(text == "abcdefg");
    }

    TEST_CASE("a custom filter: a lambda without captures") {
        std::string text;
        auto t = make_typing([&text](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.filter = [](const nk_text_edit*, nk_rune c) noexcept -> nk_bool { return c != ' '; }}, text);
        });
        t.click();
        t.type("a b c");
        CHECK(text == "abc");
    }

    TEST_CASE("commit_on_enter reports Enter instead of inserting a newline") {
        std::string command;
        auto t = make_typing([&command](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter}, command);
        });
        t.click();
        t.type("run");
        const auto entered = t.key(NK_KEY_ENTER);
        CHECK(entered.committed);
        CHECK(command == "run");
        CHECK(t.frame(no_input).focused); // Nuklear keeps the keyboard on the field
        t.f.run(no_input, [](nkx::context_ref ctx) { nkx::unfocus_edit(ctx); });
        CHECK_FALSE(t.frame(no_input).focused);
    }

    TEST_CASE("a field with the keyboard reports its caret where Nuklear draws it; a field without reports none") {
        std::string text = "hello";
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        CHECK_FALSE(t.last.caret.has_value());
        t.click();
        t.key(NK_KEY_TEXT_END);
        const nkx::edit_result r = t.frame(no_input);
        REQUIRE(r.caret.has_value());
        const struct nk_vec2 origin = text_origin(t.f.ctx, t.bounds);
        CHECK(r.caret->x == doctest::Approx(origin.x + 40)); // after five 8-pixel glyphs
        CHECK(r.caret->w == doctest::Approx(t.f.ctx.style.edit.cursor_size));
        CHECK(r.caret->h == doctest::Approx(12));            // the font's height, centred in the field
        CHECK(drew_caret(t.f, *r.caret));

        t.key(NK_KEY_LEFT);
        t.key(NK_KEY_LEFT);
        const nkx::edit_result inside = t.frame(no_input);
        REQUIRE(inside.caret.has_value());
        CHECK(inside.caret->x == doctest::Approx(origin.x + 24));
        CHECK(inside.caret->y == doctest::Approx(r.caret->y));
    }

    TEST_CASE("a multi-line field's caret is on the cursor's line; a password field's after its stars") {
        // (a field tall enough for both lines: nothing scrolls)
        frames f;
        nkx::text_editor editor{"ab\ncde"};
        bool focus = true;
        nkx::edit_result r{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 80, 1) { r = nkx::edit(ctx, {.flags = nkx::edit_box, .focus = focus}, editor); }
        };
        f.run(no_input, body);
        focus = false;
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_END, nk_true); }, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_END, nk_false); }, body);
        REQUIRE(r.caret.has_value());
        const struct nk_vec2 origin = text_origin(f.ctx, nk_rect(r.bounds.x, r.bounds.y, r.bounds.w, r.bounds.h));
        const float row = 12 + f.ctx.style.edit.row_padding;
        CHECK(r.caret->x == doctest::Approx(origin.x + 24));                // "cde"
        CHECK(r.caret->y == doctest::Approx(origin.y + row + row / 2 - 6)); // the second line
        CHECK(drew_caret(f, *r.caret));

        std::string secret = "abc";
        auto p = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        p.click();
        p.key(NK_KEY_TEXT_END);
        const nkx::edit_result stars = p.frame(no_input);
        REQUIRE(stars.caret.has_value());
        CHECK(stars.caret->x == doctest::Approx(text_origin(p.f.ctx, p.bounds).x + 24));
        CHECK(drew_caret(p.f, *stars.caret));
    }

    TEST_CASE("a caret crossing the text area's edge is cut where Nuklear's scissor cuts it; past it, none") {
        std::string text;
        auto t = make_typing([&](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::no_horizontal_scroll}, text);
        });
        mark_caret(t.f.ctx);
        t.f.ctx.style.edit.cursor_size = 10;
        const struct nk_style_edit& s = t.f.ctx.style.edit;
        const float area_w = t.bounds.w - 2 * s.padding.x - 2 * s.border;
        // The longest text ending inside the text area (8-pixel glyphs): a 10-pixel caret after it crosses the edge
        text.assign(static_cast<std::size_t>((area_w - 1.0f) / 8.0f), 'x');
        t.click();
        t.key(NK_KEY_TEXT_END);
        const nkx::edit_result r = t.frame(no_input);
        REQUIRE(r.caret.has_value());
        CHECK(r.caret->w < 10);
        const auto shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*r.caret, *shown));

        // Two glyphs more, and the field doesn't scroll: the caret is past the area, Nuklear shows none of it
        text += "xx";
        t.key(NK_KEY_TEXT_END);
        const nkx::edit_result past = t.frame(no_input);
        CHECK(past.focused);
        CHECK_FALSE(past.caret.has_value());
        CHECK_FALSE(shown_caret_fill(t.f).has_value());
    }

    TEST_CASE("a field scrolled sideways to its cursor reports the caret where Nuklear draws it") {
        std::string text(80, 'x');
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        mark_caret(t.f.ctx);
        t.click();
        t.key(NK_KEY_TEXT_END);
        const nkx::edit_result end = t.frame(no_input);
        const struct nk_vec2 origin = text_origin(t.f.ctx, t.bounds);
        REQUIRE(end.caret.has_value());
        CHECK(end.caret->x < origin.x + t.bounds.w); // scrolled: not 640 pixels in
        auto shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*end.caret, *shown));

        // Back to the start: scrolled back, the first glyph highlighted from the caret's x
        t.key(NK_KEY_TEXT_START);
        const nkx::edit_result start = t.frame(no_input);
        REQUIRE(start.caret.has_value());
        CHECK(start.caret->x == doctest::Approx(origin.x));
        shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_pixel(shown->x, start.caret->x));
    }

    TEST_CASE("a multi-line field scrolled away from its cursor's line reports no caret, as Nuklear shows none") {
        frames f;
        mark_caret(f.ctx);
        nkx::text_editor editor{"1\n2\n3\n4\n5\n6\n7\n8\n9\n10"};
        bool focus = true;
        nkx::edit_result r{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) { r = nkx::edit(ctx, {.flags = nkx::edit_box, .focus = focus}, editor); }
        };
        f.run(no_input, body);
        focus = false;
        press_key(f, NK_KEY_TEXT_START, body);
        REQUIRE(r.caret.has_value());
        const auto shown = shown_caret_fill(f);
        REQUIRE(shown.has_value());
        CHECK(same_pixel(shown->x, r.caret->x));

        // The wheel over the field scrolls its text: the first line, with the cursor, goes out of view above
        const int x = static_cast<int>(r.bounds.x + r.bounds.w / 2);
        const int y = static_cast<int>(r.bounds.y + r.bounds.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_scroll(c, nk_vec2(0, -10));
        }, body);
        f.run(no_input, body);
        CHECK(r.focused);
        CHECK(editor.native().scrollbar.y > 2 * (12 + f.ctx.style.edit.row_padding));
        CHECK_FALSE(r.caret.has_value());
        CHECK_FALSE(shown_caret_fill(f).has_value());
    }

    TEST_CASE("a multi-line field's text area leaves its scroll bar out: a caret over the bar is none, as Nuklear shows "
              "none") {
        frames f;
        mark_caret(f.ctx);
        f.ctx.style.edit.scrollbar_size.x = 24; // wider than a glyph and the caret
        nkx::text_editor editor;
        bool focus = true;
        nkx::edit_result r{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 80, 1) {
                r = nkx::edit(ctx, {.flags = nkx::edit_box | nkx::edit_flags::no_horizontal_scroll, .focus = focus},
                              editor);
            }
        };
        f.run(no_input, body);
        focus = false;
        const struct nk_style_edit& s = f.ctx.style.edit;
        const float area_w = r.bounds.w - 2 * s.padding.x - 2 * s.border - s.scrollbar_size.x;
        // The shortest line ending past the text area (8-pixel glyphs): its end is over the scroll bar
        editor.set_text(std::string(static_cast<std::size_t>(area_w / 8.0f) + 1, 'x'));
        f.run(no_input, body);
        CHECK(r.focused);
        CHECK_FALSE(r.caret.has_value());
        CHECK_FALSE(shown_caret_fill(f).has_value());

        // The longest line ending inside it: shown where Nuklear draws it
        editor.set_text(std::string(static_cast<std::size_t>((area_w - 1.0f) / 8.0f), 'x'));
        f.run(no_input, body);
        REQUIRE(r.caret.has_value());
        const auto shown = shown_caret_fill(f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*r.caret, *shown));
    }

    TEST_CASE("a caret after multi-byte glyphs is where Nuklear measures them, inside the text and at its end") {
        std::string text = "a\xC3\xA9\xE2\x82\xAC" "b"; // a, é, €, b: 1, 2, 3 and 1 bytes; the font: 8 pixels a byte
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        mark_caret(t.f.ctx);
        t.click();
        t.key(NK_KEY_TEXT_END);
        const nkx::edit_result end = t.frame(no_input);
        const struct nk_vec2 origin = text_origin(t.f.ctx, t.bounds);
        REQUIRE(end.caret.has_value());
        CHECK(end.caret->x == doctest::Approx(origin.x + 56));
        auto shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*end.caret, *shown));

        // Before the €: Nuklear highlights it, a cell from the caret's x as wide as the glyph
        t.key(NK_KEY_LEFT);
        t.key(NK_KEY_LEFT);
        const nkx::edit_result inside = t.frame(no_input);
        REQUIRE(inside.caret.has_value());
        CHECK(inside.caret->x == doctest::Approx(origin.x + 24));
        shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_pixel(shown->x, inside.caret->x));
        CHECK(shown->w == doctest::Approx(24));
    }

    TEST_CASE("a multi-line field's caret at a CRLF line's end, and after a closing '\\r', is where Nuklear draws it") {
        frames f;
        mark_caret(f.ctx);
        nkx::text_editor editor{"ab\r\ncd"};
        bool focus = true;
        nkx::edit_result r{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 80, 1) { r = nkx::edit(ctx, {.flags = nkx::edit_box, .focus = focus}, editor); }
        };
        f.run(no_input, body);
        focus = false;
        editor.native().cursor = 3; // the first line's end: after "ab\r", before the '\n'
        f.run(no_input, body);
        REQUIRE(r.caret.has_value());
        const struct nk_vec2 origin = text_origin(f.ctx, nk_rect(r.bounds.x, r.bounds.y, r.bounds.w, r.bounds.h));
        const float row = 12 + f.ctx.style.edit.row_padding;
        CHECK(r.caret->x == doctest::Approx(origin.x + 16)); // Nuklear measures the '\r' as nothing there
        CHECK(r.caret->y == doctest::Approx(origin.y + row / 2 - 6));
        auto shown = shown_caret_fill(f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*r.caret, *shown));

        // A text ending in '\r', the cursor at its end: Nuklear's sum of the line's glyphs counts the '\r'
        editor.set_text("ab\r");
        f.run(no_input, body);
        REQUIRE(r.caret.has_value());
        CHECK(r.caret->x == doctest::Approx(origin.x + 24));
        shown = shown_caret_fill(f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*r.caret, *shown));
    }

    TEST_CASE("a cursor inside a multi-line field's line: the caret before the glyph Nuklear highlights") {
        frames f;
        mark_caret(f.ctx);
        nkx::text_editor editor{"ab\ncde"};
        bool focus = true;
        nkx::edit_result r{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 80, 1) { r = nkx::edit(ctx, {.flags = nkx::edit_box, .focus = focus}, editor); }
        };
        f.run(no_input, body);
        focus = false;
        editor.native().cursor = 4; // after "ab\nc"
        f.run(no_input, body);
        REQUIRE(r.caret.has_value());
        const struct nk_vec2 origin = text_origin(f.ctx, nk_rect(r.bounds.x, r.bounds.y, r.bounds.w, r.bounds.h));
        const float row = 12 + f.ctx.style.edit.row_padding;
        CHECK(r.caret->x == doctest::Approx(origin.x + 8));
        CHECK(r.caret->y == doctest::Approx(origin.y + row + row / 2 - 6)); // the second line
        // Nuklear highlights the 'd': its cell, a row tall, from the caret's x on the caret's row
        const auto shown = shown_caret_fill(f);
        REQUIRE(shown.has_value());
        CHECK(same_pixel(shown->x, r.caret->x));
        CHECK(same_pixel(shown->y, origin.y + row));
        CHECK(shown->w == doctest::Approx(8));
    }

    TEST_CASE("a cursor left past a text the application shortened goes to its end: the caret where Nuklear draws "
              "it, and typing goes there") {
        std::string text = "hello";
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        mark_caret(t.f.ctx);
        t.click();
        t.key(NK_KEY_TEXT_END);
        text = "hi"; // the field's cursor was after the fifth glyph
        const nkx::edit_result r = t.frame(no_input);
        REQUIRE(r.caret.has_value());
        CHECK(r.caret->x > text_origin(t.f.ctx, t.bounds).x);
        const auto shown = shown_caret_fill(t.f);
        REQUIRE(shown.has_value());
        CHECK(same_place(*r.caret, *shown));
        t.type("!");
        CHECK(text == "hi!");
    }

    TEST_CASE("focus = true gives a field the keyboard without a click") {
        std::string text;
        bool focus = true;
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, {.focus = focus}, text); });
        focus = false;
        t.type("hi");
        CHECK(text == "hi");
    }

    // =========================================================================
    // Password fields
    // =========================================================================

    TEST_CASE("unmask: one deleted range and/or one inserted run") {
        using nkx::detail::unmask;
        using state = nkx::detail::edit_focus_state;
        const auto text_of = [](const std::optional<nkx::detail::unmasked_text>& u) {
            return u ? std::optional<std::string>(u->text) : std::nullopt;
        };
        // append at the end: cursor at 2 before
        CHECK(text_of(unmask("ab", "**c", state{true, 2, 2, 2}, state{true, 3, 3, 3})) == "abc");
        // insert in the middle, and a typed '*' is kept
        CHECK(text_of(unmask("ab", "*x**", state{true, 1, 1, 1}, state{true, 3, 3, 3})) == "ax*b");
        // backspace in the middle: cursor 2 -> 1
        CHECK(text_of(unmask("abc", "**", state{true, 2, 2, 2}, state{true, 1, 1, 1})) == "ac");
        // delete key: cursor stays at 0
        CHECK(text_of(unmask("abc", "**", state{true, 0, 0, 0}, state{true, 0, 0, 0})) == "bc");
        // replace a selection [1, 3) with "z"
        CHECK(text_of(unmask("abcd", "*z*", state{true, 3, 1, 3}, state{true, 2, 2, 2})) == "azd");
        // multi-byte characters
        CHECK(text_of(unmask("\xC3\xA9t\xC3\xA9", "**\xE2\x82\xAC*", state{true, 2, 2, 2}, state{true, 3, 3, 3})) ==
              "\xC3\xA9t\xE2\x82\xAC\xC3\xA9");
        // an insertion away from the cursor can't be explained: dropped
        CHECK_FALSE(text_of(unmask("ab", "x**", state{true, 2, 2, 2}, state{true, 1, 1, 1})).has_value());
    }

    TEST_CASE("a password field shows stars and keeps the real text") {
        std::string secret;
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.click();
        t.type("pa*");
        CHECK(secret == "pa*");
        t.frame(no_input);
        CHECK(t.f.drew("***"));
        CHECK_FALSE(t.f.drew("pa*"));

        CHECK(t.key(NK_KEY_BACKSPACE).changed);
        CHECK(secret == "pa");

        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.type("new");
        CHECK(secret == "new");
    }

    // =========================================================================
    // Fixed buffers
    // =========================================================================

    TEST_CASE("a char array: typing stays null-terminated and stops at N - 1 bytes") {
        char name[6] = "ab";
        auto t = make_typing([&name](nkx::context_ref ctx) { return nkx::edit(ctx, name); });
        t.click();
        CHECK(t.type("cd").changed);
        CHECK(std::strcmp(name, "abcd") == 0);
        t.type("efgh");
        CHECK(std::strcmp(name, "abcde") == 0); // 5 bytes + the terminator
        t.key(NK_KEY_BACKSPACE);
        CHECK(std::strcmp(name, "abcd") == 0);
    }

    TEST_CASE("a std::array, with max_length below its size") {
        std::array<char, 16> code{};
        auto t = make_typing([&code](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.filter = nkx::filter::hex, .max_length = 4}, code);
        });
        t.click();
        t.type("12zz3456");
        CHECK(std::strcmp(code.data(), "1234") == 0);
    }

    TEST_CASE("a span with a separate length: nothing is written past the text, no terminator") {
        std::array<char, 8> storage{};
        storage.fill('#');
        std::size_t length = 0;
        auto t = make_typing([&](nkx::context_ref ctx) { return nkx::edit(ctx, std::span<char>(storage), length); });
        t.click();
        t.type("abcdefghij");
        CHECK(length == 7); // size - 1: Nuklear keeps one byte spare
        CHECK(std::string_view(storage.data(), length) == "abcdefg");
    }

    TEST_CASE("a password field over a char array") {
        char secret[16] = "";
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.click();
        t.type("hunter2");
        CHECK(std::strcmp(secret, "hunter2") == 0);
        t.frame(no_input);
        CHECK(t.f.drew("*******"));
        t.key(NK_KEY_BACKSPACE);
        CHECK(std::strcmp(secret, "hunter") == 0);
    }

    // =========================================================================
    // nkx::text_editor
    // =========================================================================

    TEST_CASE("text_editor: text from code and from typing, and undo") {
        nkx::text_editor editor{"hello"};
        CHECK(editor.text() == "hello");
        editor.undo(); // (the initial text isn't in the history)
        CHECK(editor.text() == "hello");
        editor.set_text("start");
        CHECK(editor.text() == "start");

        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        const auto typed = t.type("!");
        CHECK(typed.changed);
        CHECK(editor.text() == "start!");

        editor.undo();
        CHECK(editor.text() == "start");
        editor.redo();
        CHECK(editor.text() == "start!");

        editor.select_all();
        CHECK(editor.cut());
        CHECK(editor.text().empty());
        CHECK(editor.paste("again"));
        CHECK(editor.text() == "again");
    }

    TEST_CASE("text_editor: multi-byte text from code goes in whole, and one undo takes a paste out whole") {
        nkx::text_editor editor{"\xE2\x82\xAC\xE2\x82\xAC"}; // "€€": 6 bytes, 2 glyphs
        CHECK(editor.text() == "\xE2\x82\xAC\xE2\x82\xAC");
        CHECK(editor.native().cursor == 2);
        editor.set_text("ab");
        CHECK(editor.paste("\xC3\xA9\xE2\x82\xAC")); // "é€"
        CHECK(editor.text() == "ab\xC3\xA9\xE2\x82\xAC");
        CHECK(editor.native().cursor == 4);
        editor.undo();
        CHECK(editor.text() == "ab");
        CHECK(editor.native().cursor == 2);
        editor.redo();
        CHECK(editor.text() == "ab\xC3\xA9\xE2\x82\xAC");
        // As Nuklear decodes it: a byte that starts no character is a glyph, a character cut short at the end is out
        editor.set_text("x\xFF");
        CHECK(editor.text() == "x\xFF");
        CHECK(editor.native().cursor == 2);
        editor.set_text("y\xE2\x82");
        CHECK(editor.text() == "y");
        CHECK(editor.native().cursor == 1);
    }

    TEST_CASE("a paste into a fixed buffer is cut, at a glyph, to the room left; when no glyph fits nothing changes") {
        std::array<char, 16> memory{};
        nk_text_edit ed;
        nk_textedit_init_fixed(&ed, memory.data(), memory.size());
        ed.mode = NK_TEXT_EDIT_MODE_INSERT;
        const auto text = [&ed] {
            return std::string(static_cast<const char*>(ed.string.buffer.memory.ptr), ed.string.buffer.allocated);
        };
        REQUIRE(nkx::detail::paste_utf8(ed, "0123456789"));
        // Nuklear keeps a byte spare: 5 bytes of room, one '€' of two
        ed.cursor = 2;
        CHECK(nkx::detail::paste_utf8(ed, "\xE2\x82\xAC\xE2\x82\xAC"));
        CHECK(text() == "01\xE2\x82\xAC" "23456789");
        CHECK(ed.cursor == 3);
        // 2 bytes left: no '€', but "ab"
        const int undo_point = ed.undo.undo_point;
        CHECK_FALSE(nkx::detail::paste_utf8(ed, "\xE2\x82\xAC"));
        CHECK(text() == "01\xE2\x82\xAC" "23456789");
        CHECK(ed.cursor == 3);
        CHECK(ed.undo.undo_point == undo_point);
        CHECK(nkx::detail::paste_utf8(ed, "abc"));
        CHECK(text() == "01\xE2\x82\xAC" "ab23456789");
        CHECK(ed.cursor == 5);
        CHECK_FALSE(nkx::detail::paste_utf8(ed, "x")); // full
        // The selection's bytes are room: "01" (2 bytes) gives way to "xy"
        ed.select_start = 0;
        ed.select_end = 2;
        CHECK(nkx::detail::paste_utf8(ed, "xyz"));
        CHECK(text() == "xy\xE2\x82\xAC" "ab23456789");
        CHECK(ed.cursor == 2);
        // Every step undoes, in order
        nk_textedit_undo(&ed);
        CHECK(text() == "\xE2\x82\xAC" "ab23456789");
        nk_textedit_undo(&ed);
        CHECK(text() == "01\xE2\x82\xAC" "ab23456789");
        nk_textedit_undo(&ed);
        CHECK(text() == "01\xE2\x82\xAC" "23456789");
        nk_textedit_undo(&ed);
        CHECK(text() == "0123456789");
    }

    TEST_CASE("a std::string field: a paste longer than the room it may grow by is cut to it") {
        std::string text = "abc";
        auto t = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, {.max_length = 8}, text); });
        t.f.ctx.clip.paste = [](nk_handle, struct nk_text_edit* edit) {
            (void) nkx::detail::paste_utf8(*edit, "defghijkl");
        };
        t.click();
        t.key(NK_KEY_TEXT_END);
        CHECK(t.key(NK_KEY_PASTE).changed);
        CHECK(text == "abcdefgh");
        t.key(NK_KEY_BACKSPACE); // (the cursor is after the paste)
        CHECK(text == "abcdefg");
    }

    TEST_CASE("a paste next to bytes that are no character goes in, though Nuklear counts the glyphs again") {
        std::array<char, 16> memory{};
        nk_text_edit ed;
        nk_textedit_init_fixed(&ed, memory.data(), memory.size());
        ed.mode = NK_TEXT_EDIT_MODE_INSERT;
        REQUIRE(nkx::detail::paste_utf8(ed, "\xE2x")); // a '€' cut short, then 'x': two glyphs
        ed.cursor = 1;
        ed.select_start = ed.select_end = 1;
        // The rest of the '€' completes it: the text is two glyphs again, not four
        CHECK(nkx::detail::paste_utf8(ed, "\x82\xAC"));
        CHECK(std::string(static_cast<const char*>(ed.string.buffer.memory.ptr), ed.string.buffer.allocated) ==
              "\xE2\x82\xACx");
    }

    TEST_CASE("a std::string field the application shortened: a copy of the old selection takes the text there is") {
        static std::string copied;
        copied.clear();
        std::string text(300, 'a');
        auto t = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        t.f.ctx.clip.copy = [](nk_handle, const char* from, int glyphs) {
            copied.assign(from, nkx::detail::glyph_bytes(from, glyphs));
        };
        t.click();
        t.key(NK_KEY_TEXT_SELECT_ALL);
        text = "ab";                           // the application's, between frames
        t.key(NK_KEY_COPY);
        CHECK(copied == "ab");
    }

    TEST_CASE("a password field the application cleared or shortened while it has the keyboard: typing goes on at "
              "the text's end") {
        std::string secret = "secret";
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        secret.clear();                        // the application's: a failed login
        t.type("n");
        t.type("e");
        t.type("w");
        CHECK(secret == "new");
        t.key(NK_KEY_TEXT_END);
        secret = "ab";                         // shortened, the cursor past its end
        t.type("x");
        t.type("y");
        CHECK(secret == "abxy");
        // One star per character: stray continuation bytes ride with the 'a' (two stars, not four)
        t.key(NK_KEY_TEXT_END);
        secret = "a\x80\x80" "b";
        t.type("z");
        CHECK(secret == "a\x80\x80" "bz");
    }

    TEST_CASE("a password field that is not selectable: a selection Nuklear made in it is none (no star is typed "
              "into the text)") {
        std::string secret = "abc";
        auto t = make_typing([&secret](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_simple, .password = true}, secret);
        });
        t.click();
        t.key(NK_KEY_TEXT_END);
        // Ctrl+A's press selects for a frame; the field does not use it, and types at the cursor
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_SELECT_ALL, nk_true); });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_SELECT_ALL, nk_false);
            nk_input_char(c, 'x');
        });
        CHECK(secret == "abcx");
    }

    namespace {
        std::string g_copied;

        void copy_glyphs(nk_handle, const char* from, int glyphs) {
            g_copied.assign(from, nkx::detail::glyph_bytes(from, glyphs));
        }
    }

    TEST_CASE("a text_editor field: a selection a change through native() left past the text is cut to it; a copy "
              "takes the text there is") {
        g_copied.clear();
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("abcSECRET");
        t.key(NK_KEY_TEXT_SELECT_ALL);
        nk_str_delete_chars(&editor.native().string, 3, 6); // the application shortens the text to "abc"
        editor.clear_history();
        t.key(NK_KEY_COPY);
        CHECK(g_copied == "abc");
    }

    TEST_CASE("a text_editor field: Ctrl+Z and a copy in one frame: the undo comes first, and the copy takes the "
              "selection it puts back") {
        g_copied = "unchanged";
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("ab ");                         // a typing run, ended by its space
        t.type("cd");
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
            nk_input_key(c, NK_KEY_COPY, nk_true);
        });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
            nk_input_key(c, NK_KEY_COPY, nk_false);
        });
        REQUIRE(editor.text() == "ab ");
        CHECK(g_copied.empty());               // (no selection before "cd" was typed)
    }

    TEST_CASE("a text_editor field that is not selectable: typing after the application's select_all() goes in at "
              "the cursor, and undo takes it back") {
        nkx::text_editor editor{"ad"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_simple}, editor);
        });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        editor.select_all();                   // the field does not use a selection
        t.type("bc");
        CHECK(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "ad");
    }

    /// Presses and releases @p key with Shift held, a frame each.
    template<typename Typing>
    void shift_key(Typing& t, nk_keys key) {
        t.frame([key](nk_context* c) {
            nk_input_key(c, NK_KEY_SHIFT, nk_true);
            nk_input_key(c, key, nk_true);
        });
        t.frame([key](nk_context* c) {
            nk_input_key(c, NK_KEY_SHIFT, nk_false);
            nk_input_key(c, key, nk_false);
        });
    }

    TEST_CASE("a text_editor field: Ctrl+Z puts back the text a typed character replaced, selected as it was; Ctrl+Y "
              "puts the caret after the character, and the field draws") {
        nkx::text_editor editor{"hello world"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        for (int i = 0; i < 5; ++i) {
            shift_key(t, NK_KEY_LEFT);         // "world" selected, the caret before it
        }
        const nk_text_edit& ed = editor.native();
        REQUIRE(ed.cursor == 6);
        t.type("X");
        REQUIRE(editor.text() == "hello X");
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(editor.text() == "hello world");
        CHECK(ed.cursor == 6);
        CHECK(std::min(ed.select_start, ed.select_end) == 6);
        CHECK(std::max(ed.select_start, ed.select_end) == 11);
        t.key(NK_KEY_TEXT_REDO);
        CHECK(editor.text() == "hello X");
        CHECK(ed.cursor == 7);
        CHECK(ed.select_start == ed.select_end);
        t.frame(no_input);
    }

    TEST_CASE("a text_editor field: a redo of the text under a selection puts the caret after it, with no selection, "
              "and the field draws") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("ab");
        t.type("cd");
        t.key(NK_KEY_BACKSPACE);
        t.key(NK_KEY_TEXT_UNDO);               // "abcd" again, the caret after it
        shift_key(t, NK_KEY_LEFT);             // "d" selected
        t.key(NK_KEY_TEXT_REDO);               // the Backspace again: the selection would run past the text
        const nk_text_edit& ed = editor.native();
        CHECK(editor.text() == "abc");
        CHECK(ed.cursor == 3);
        CHECK(ed.select_start == ed.select_end);
        t.frame(no_input);
    }

    TEST_CASE("a text_editor field: Ctrl+Z and typing in one frame: the undo first, then the typing, a step of its "
              "own") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("hello");
        t.key(NK_KEY_BACKSPACE);
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.key(NK_KEY_RIGHT);
        shift_key(t, NK_KEY_TEXT_END);         // "ll" selected, the caret at the end
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true); // the Backspace undone (the caret after "hello"), then 'x'
            nk_input_char(c, 'x');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false); });
        REQUIRE(editor.text() == "hellox");
        editor.undo();
        CHECK(editor.text() == "hello");
        editor.undo();
        CHECK(editor.text().empty());          // (the typing run of "hello")
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("a text_editor field that takes no keys (read-only, or its widgets disabled) keeps its selection on "
              "Ctrl+Z") {
        nkx::text_editor editor{"hel"};
        REQUIRE(editor.paste("lo"));           // a step to undo
        bool disable = false;
        nkx::flags<nkx::edit_flags> flags = nkx::edit_field | nkx::edit_flags::read_only;
        auto t = make_typing([&](nkx::context_ref ctx) {
            const nkx::disabled block(ctx, disable);
            return nkx::edit(ctx, {.flags = flags, .focus = true}, editor);
        });
        const nk_text_edit& ed = editor.native();
        t.frame(no_input);
        editor.select_all();
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(ed.select_start == 0);
        CHECK(ed.select_end == 5);
        disable = true;
        flags = nkx::edit_field;
        t.frame(no_input);
        editor.select_all();
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(ed.select_start == 0);
        CHECK(ed.select_end == 5);
    }

    namespace {
        /// Two windows with a text_editor field each, B begun first: a click on B makes it the top window before A
        /// begins, so A is read-only (ROM) for Nuklear while its field keeps its window's keyboard.
        struct two_windows {
            frames f;
            nkx::text_editor a;
            nkx::text_editor b;
            nkx::edit_result ra{};
            nkx::edit_result rb{};

            template<typename Input>
            void frame(Input&& input) {
                nk_input_begin(&f.ctx);
                input(&f.ctx);
                nk_input_end(&f.ctx);
                if (nk_begin(&f.ctx, "B", nk_rect(220, 0, 200, 100), 0)) {
                    nkx_row(nkx::context_ref(&f.ctx), 30, 1) { rb = nkx::edit(nkx::context_ref(&f.ctx), b); }
                }
                nk_end(&f.ctx);
                if (nk_begin(&f.ctx, "A", nk_rect(0, 0, 200, 100), 0)) {
                    nkx_row(nkx::context_ref(&f.ctx), 30, 1) { ra = nkx::edit(nkx::context_ref(&f.ctx), a); }
                }
                nk_end(&f.ctx);
                nk_clear(&f.ctx);
            }

            void click(struct nk_rect r) {
                const int x = static_cast<int>(r.x + r.w / 2);
                const int y = static_cast<int>(r.y + r.h / 2);
                frame([=](nk_context* c) {
                    nk_input_motion(c, x, y);
                    nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
                });
                frame([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); });
            }

            void key(nk_keys k) {
                frame([k](nk_context* c) { nk_input_key(c, k, nk_true); });
                frame([k](nk_context* c) { nk_input_key(c, k, nk_false); });
            }
        };
    }

    TEST_CASE("a text_editor field in a window Nuklear made read-only (ROM) keeps its selection on Ctrl+Z") {
        two_windows w;
        w.frame(no_input);
        w.frame(no_input);
        w.click(w.ra.bounds);
        w.frame([](nk_context* c) { nk_input_char(c, 'x'); }); // a step to undo
        w.key(NK_KEY_TEXT_SELECT_ALL);
        w.click(w.rb.bounds);
        const nk_text_edit& ea = w.a.native();
        REQUIRE(w.ra.focused);
        REQUIRE(ea.select_start != ea.select_end);
        w.key(NK_KEY_TEXT_UNDO);                // B's: Nuklear sends A no keys
        CHECK(w.a.text() == "x");
        CHECK(ea.select_start != ea.select_end);
    }

    TEST_CASE("an edit_box text_editor: Enter or Tab alone before the end is a step of its own") {
        nkx::text_editor editor{"abcd"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("e");
        t.key(NK_KEY_TEXT_START);              // (the caret moved: the run of the 'e' ended)
        t.key(NK_KEY_ENTER);
        REQUIRE(editor.text() == "\nabcde");
        t.key(NK_KEY_TAB);
        REQUIRE(editor.text() == "\n    abcde");
        editor.undo();
        CHECK(editor.text() == "\nabcde");
        editor.undo();
        CHECK(editor.text() == "abcde");
        editor.undo();
        CHECK(editor.text() == "abcd");
    }

    TEST_CASE("a text_editor field: typing in the frame of Ctrl+Y with nothing to redo is a step") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_REDO, nk_true);
            nk_input_char(c, 'x');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_REDO, nk_false); });
        REQUIRE(editor.text() == "xabc");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a text_editor field: a caret move and typing in one frame are a step, undone where the text went") {
        nkx::text_editor editor{"abcd"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.key(NK_KEY_RIGHT);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_LEFT, nk_true);
            nk_input_char(c, 'X');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_LEFT, nk_false); });
        REQUIRE(editor.text() == "aXbcd");
        editor.undo();
        CHECK(editor.text() == "abcd");
        CHECK(editor.native().cursor == 2);    // (where it was before the frame)
    }

    TEST_CASE("a text_editor field: a change drops the redo steps") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("d");
        t.key(NK_KEY_TEXT_UNDO);               // "abc"; the 'd' could be redone
        REQUIRE(editor.text() == "abc");
        REQUIRE(editor.can_redo());
        t.key(NK_KEY_TEXT_START);
        t.type("x");
        REQUIRE(editor.text() == "xabc");
        CHECK_FALSE(editor.can_redo());
        editor.redo();                         // nothing to redo
        CHECK(editor.text() == "xabc");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a text_editor field: typing in the frame after Escape or Replace changed the mode is recorded") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_RESET_MODE, nk_true); });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_RESET_MODE, nk_false);
            nk_input_char(c, 'x');
        });
        REQUIRE(editor.text() == "xabc");
        editor.undo();
        CHECK(editor.text() == "abc");
        t.key(NK_KEY_TEXT_START);
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_REPLACE_MODE, nk_true); });
        REQUIRE(editor.native().mode == NK_TEXT_EDIT_MODE_REPLACE); // (the next frame inserts again: always insert)
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_REPLACE_MODE, nk_false);
            nk_input_char(c, 'y');
        });
        REQUIRE(editor.text() == "yabc");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a text_editor field: typing after an undo and a redo is a step") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("d");
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);
        REQUIRE(editor.text() == "abcd");
        t.key(NK_KEY_TEXT_START);
        t.type("x");
        REQUIRE(editor.text() == "xabcd");
        editor.undo();
        CHECK(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a text_editor field: a frame that changes nothing records nothing") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter,
                                   .filter = nk_filter_decimal}, editor);
        });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("1");
        CHECK(t.key(NK_KEY_ENTER).committed);  // commits, inserts nothing
        t.type("x");                           // the filter refuses it
        REQUIRE(editor.text() == "abc1");
        editor.undo();
        CHECK(editor.text() == "abc");
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("an edit_box text_editor: a typing run is one step, ended by a space, a line break or a tab") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        for (const char* c : {"h", "e", "l", "l", "o", " ", "w", "o", "r", "l", "d"}) {
            t.type(c);                         // a frame each
        }
        t.key(NK_KEY_ENTER);
        t.type("t");
        t.type("o");
        t.key(NK_KEY_TAB);
        t.type("x");
        REQUIRE(editor.text() == "hello world\nto    x");
        editor.undo();
        CHECK(editor.text() == "hello world\nto    ");
        editor.undo();
        CHECK(editor.text() == "hello world\n");
        editor.undo();
        CHECK(editor.text() == "hello ");
        editor.undo();
        CHECK(editor.text().empty());
        CHECK_FALSE(editor.can_undo());
        editor.redo();
        CHECK(editor.text() == "hello ");
        CHECK(editor.native().cursor == 6);
    }

    TEST_CASE("a text_editor field: moving the caret, or the field losing the keyboard, ends a typing run") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("a");
        t.type("b");
        t.key(NK_KEY_LEFT);
        t.type("X");
        REQUIRE(editor.text() == "aXb");
        t.key(NK_KEY_TEXT_END);
        t.type("c");
        t.frame([](nk_context* c) {            // a click outside the field takes the keyboard
            nk_input_motion(c, 5, 200);
            nk_input_button(c, NK_BUTTON_LEFT, 5, 200, nk_true);
        });
        t.frame([](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, 5, 200, nk_false); });
        REQUIRE_FALSE(t.frame(no_input).focused);
        t.click();                             // back, the caret at the end again
        REQUIRE(editor.native().cursor == 4);
        t.type("d");
        REQUIRE(editor.text() == "aXbcd");
        editor.undo();
        CHECK(editor.text() == "aXbc");
        editor.undo();
        CHECK(editor.text() == "aXb");
        editor.undo();
        CHECK(editor.text() == "ab");
        editor.undo();
        CHECK(editor.text().empty());
    }

    TEST_CASE("a text_editor field: a run of Backspaces, or of Deletes, is one step; typing after it another") {
        nkx::text_editor editor{"abcdef"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        for (int i = 0; i < 3; ++i) {
            t.key(NK_KEY_BACKSPACE);
        }
        REQUIRE(editor.text() == "abc");
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_DEL);
        t.key(NK_KEY_DEL);
        REQUIRE(editor.text() == "c");
        t.type("Z");
        REQUIRE(editor.text() == "Zc");
        editor.undo();
        CHECK(editor.text() == "c");
        editor.undo();
        CHECK(editor.text() == "abc");
        CHECK(editor.native().cursor == 0);    // (before the Deletes)
        editor.undo();
        CHECK(editor.text() == "abcdef");
        CHECK(editor.native().cursor == 6);    // (before the Backspaces)
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("a text_editor field: typing in replace mode is a run, whose undo puts back what it typed over") {
        nkx::text_editor editor{"abcdef"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, editor); // (not always inserting)
        });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_TEXT_REPLACE_MODE);
        REQUIRE(editor.native().mode == NK_TEXT_EDIT_MODE_REPLACE);
        t.type("X");
        t.type("Y");
        REQUIRE(editor.text() == "XYcdef");
        editor.undo();
        CHECK(editor.text() == "abcdef");
        CHECK(editor.native().cursor == 0);
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("a field without always-insert mode keeps the mode its Insert and Escape keys choose: a std::string "
              "field, and a text_editor field (nk_edit_buffer doesn't keep it)") {
        const auto modes = [](auto& t, const auto& text) {
            t.click();
            t.key(NK_KEY_TEXT_END);
            t.type("x");                       // the "view" mode a click starts in: nothing typed
            CHECK(text() == "ab");
            t.key(NK_KEY_TEXT_INSERT_MODE);
            t.type("c");
            t.type("d");                       // (frames after the key's)
            CHECK(text() == "abcd");
            t.key(NK_KEY_TEXT_RESET_MODE);
            t.type("e");
            CHECK(text() == "abcd");
        };
        std::string line = "ab";
        auto s = make_typing([&line](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, line);
        });
        modes(s, [&line] { return line; });

        nkx::text_editor editor{"ab"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, editor);
        });
        modes(t, [&editor] { return std::string(editor.text()); });
    }

    TEST_CASE("text_editor: history_limits: the most steps, the most bytes, and the newest step kept whatever its "
              "size") {
        SUBCASE("steps") {
            nkx::text_editor editor{nkx::history_limits{.steps = 3}};
            for (const char* s : {"a", "b", "c", "d", "e"}) {
                editor.paste(s);
            }
            editor.undo();
            editor.undo();
            editor.undo();
            CHECK(editor.text() == "ab");
            CHECK_FALSE(editor.can_undo());
            editor.redo();
            editor.redo();
            editor.redo();
            CHECK(editor.text() == "abcde");
        }
        SUBCASE("bytes") {
            nkx::text_editor editor{nkx::history_limits{.bytes = 10}};
            editor.paste("123456");
            editor.paste("abcdef");            // 12 bytes: the oldest step goes
            editor.undo();
            CHECK(editor.text() == "123456");
            CHECK_FALSE(editor.can_undo());
        }
        SUBCASE("a step larger than the bytes") {
            nkx::text_editor editor{nkx::history_limits{.bytes = 4}};
            editor.paste("0123456789");
            editor.undo();
            CHECK(editor.text().empty());
            editor.redo();
            CHECK(editor.text() == "0123456789");
        }
        SUBCASE("no history") {
            nkx::text_editor editor{"x", nkx::history_limits{.steps = 0}};
            editor.paste("y");
            CHECK_FALSE(editor.can_undo());
            editor.undo();
            CHECK(editor.text() == "xy");
        }
    }

    TEST_CASE("text_editor: can_undo, can_redo and clear_history") {
        nkx::text_editor editor;
        CHECK_FALSE(editor.can_undo());
        CHECK_FALSE(editor.can_redo());
        editor.paste("a");
        CHECK(editor.can_undo());
        CHECK_FALSE(editor.can_redo());
        editor.undo();
        CHECK_FALSE(editor.can_undo());
        CHECK(editor.can_redo());
        editor.redo();
        editor.clear_history();
        CHECK_FALSE(editor.can_undo());
        CHECK_FALSE(editor.can_redo());
        CHECK(editor.text() == "a");
    }

    TEST_CASE("text_editor: a change through native() is not recorded; one of the text's length empties the history, "
              "one that keeps it stops the undo that no longer fits") {
        nkx::text_editor editor{"abc"};
        editor.paste("def");
        nk_str_append_str_char(&editor.native().string, "g");
        CHECK_FALSE(editor.can_undo());
        editor.undo();
        CHECK(editor.text() == "abcdefg");

        editor.native().cursor = 6;
        editor.paste("xyz");
        REQUIRE(editor.text() == "abcdefxyzg");
        static_cast<char*>(editor.native().string.buffer.memory.ptr)[7] = 'Y';
        CHECK(editor.can_undo());              // (the length tells nothing)
        editor.undo();                         // the "xyz" isn't there: nothing undone, and the history goes
        CHECK(editor.text() == "abcdefxYzg");
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("text_editor: a paste replacing the selection is one step, whose undo selects the text again") {
        nkx::text_editor editor{"abcdef"};
        nk_text_edit& ed = editor.native();
        ed.select_start = 1;
        ed.select_end = 3; // "bc"
        CHECK(editor.paste("\xE2\x82\xACx")); // "€x"
        CHECK(editor.text() == "a\xE2\x82\xACxdef");
        CHECK(ed.cursor == 3);
        editor.undo();
        CHECK(editor.text() == "abcdef");
        CHECK(ed.select_start == 1);
        CHECK(ed.select_end == 3);
        editor.redo();
        CHECK(editor.text() == "a\xE2\x82\xACxdef");
        CHECK(ed.cursor == 3);
        CHECK(ed.select_start == ed.select_end);
    }

    TEST_CASE("text_editor: a paste of any length is one step, undone and redone whole") {
        nkx::text_editor editor{"ab"};
        const std::string many(40000, 'x');
        CHECK(editor.paste(many));
        CHECK(editor.paste("c"));
        editor.undo();
        editor.undo();
        CHECK(editor.text() == "ab");
        editor.redo();
        CHECK(editor.text() == "ab" + many);
        CHECK(editor.native().cursor == 40002);
        editor.redo();
        CHECK(editor.text() == "ab" + many + "c");
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z, Ctrl+Y and Ctrl+Z of a long paste undo it") {
        nkx::text_editor editor;
        editor.paste(std::string(5000, 'a'));
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);
        REQUIRE(editor.text() == std::string(5000, 'a'));
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(editor.text().empty());
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z with Ctrl+Y, Delete or Backspace in the same frame: the undo first") {
        nkx::text_editor editor;
        editor.paste("ab");
        editor.paste(std::string(1000, 'x'));
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        const auto together = [&t](nk_keys key) {
            t.frame([key](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
                nk_input_key(c, key, nk_true);
            });
            t.frame([key](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
                nk_input_key(c, key, nk_false);
            });
        };
        SUBCASE("Ctrl+Y: the undo, then the redo") {
            together(NK_KEY_TEXT_REDO);
            CHECK(editor.text() == "ab" + std::string(1000, 'x'));
            CHECK(t.key(NK_KEY_TEXT_UNDO).changed);
            CHECK(editor.text() == "ab");
        }
        SUBCASE("Delete: at the caret the undo put back, after \"ab\", where it deletes nothing") {
            together(NK_KEY_DEL);
            CHECK(editor.text() == "ab");
            CHECK(editor.can_redo());
        }
        SUBCASE("Backspace: a step of its own, after the undo") {
            together(NK_KEY_BACKSPACE);
            CHECK(editor.text() == "a");
            CHECK_FALSE(editor.can_redo());
            editor.undo();
            CHECK(editor.text() == "ab");
            editor.undo();
            CHECK(editor.text().empty());
        }
    }

    TEST_CASE("a single-line text_editor field: Ctrl+Z and Ctrl+Y bring the caret into view") {
        nkx::text_editor editor{"tail"};
        nk_text_edit& ed = editor.native();
        ed.cursor = 0;
        editor.paste(std::string(1000, 'P'));
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        REQUIRE(ed.scrollbar.x > 0);
        const nkx::edit_result undone = t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == "tail");
        CHECK(ed.cursor == 0);
        CHECK(ed.scrollbar.x == 0);
        CHECK(undone.caret.has_value());
        const nkx::edit_result redone = t.key(NK_KEY_TEXT_REDO);
        REQUIRE(ed.cursor == 1000);
        CHECK(ed.scrollbar.x > 0);
        CHECK(redone.caret.has_value());
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z scrolls the field up to the caret's row") {
        std::string lines;
        for (int i = 0; i < 40; ++i) {
            lines += "line\n";
        }
        nkx::text_editor editor{lines};
        nk_text_edit& ed = editor.native();
        ed.cursor = 0;
        editor.paste("top ");
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        ed.scrollbar.y = 300;                  // (scrolled down, away from the caret)
        t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == lines);
        CHECK(ed.scrollbar.y == 0);
    }

    TEST_CASE("a text_editor's undo() from code scrolls its field to the caret when the field is next placed") {
        nkx::text_editor editor{"tail"};
        nk_text_edit& ed = editor.native();
        ed.cursor = 0;
        editor.paste(std::string(1000, 'P'));
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        REQUIRE(ed.scrollbar.x > 0);
        editor.undo();                         // an Edit > Undo item
        t.frame(no_input);
        CHECK(editor.text() == "tail");
        CHECK(ed.scrollbar.x == 0);
    }

    TEST_CASE("a std::string field keeps no undo history: Ctrl+Z undoes nothing, not a Backspace of its own frame "
              "either") {
        std::string text = "abc";
        auto t = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_true);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true); // (Nuklear's own undo, after the Backspace, took it back)
        });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_false);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
        });
        CHECK(text == "ab");
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(text == "ab");
    }

    TEST_CASE("typing in the frame of the click that gives a field the keyboard is a change, and a text_editor's "
              "history records it") {
        const auto click_and_type = [](auto& t) {
            const int x = static_cast<int>(t.bounds.x + t.bounds.w / 2);
            const int y = static_cast<int>(t.bounds.y + t.bounds.h / 2);
            const nkx::edit_result r = t.frame([=](nk_context* c) {
                nk_input_motion(c, x, y);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
                nk_input_char(c, 'x');
            });
            t.frame([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); });
            return r;
        };
        std::string text;
        auto s = make_typing([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        const nkx::edit_result typed = click_and_type(s);
        REQUIRE(text == "x");
        CHECK(typed.focus_gained);
        CHECK(typed.changed);

        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        const nkx::edit_result r = click_and_type(t);
        REQUIRE(editor.text() == "x");
        CHECK(r.changed);
        editor.undo();
        CHECK(editor.text().empty());
    }

    namespace {
        /// A history with steps to undo and one to redo: "one ", "two " and "three" pasted, the last undone.
        /// Returns the text with all three.
        std::string with_redo_step(nkx::text_editor& editor) {
            editor.paste("one ");
            editor.paste("two ");
            editor.paste("three");
            std::string full(editor.text());
            editor.undo();
            return full;
        }
    }

    TEST_CASE("a text_editor field that gets no keys in the frame of Ctrl+Z keeps its text, selection and history") {
        nkx::text_editor editor;
        const std::string full = with_redo_step(editor);
        bool clipped = false;
        bool read_only = false;
        bool focus = true;
        frames f;
        const auto body = [&](nkx::context_ref ctx) {
            if (clipped) {
                nkx_row(ctx, 2000, 1) { nk_spacer(ctx.native()); }
            }
            nkx_row(ctx, 30, 1) {
                nkx::edit_options o{.flags = nkx::edit_box, .focus = focus};
                if (read_only) {
                    o.flags = o.flags | nkx::edit_flags::read_only;
                }
                (void) nkx::edit(ctx, o, editor);
            }
            focus = false;
        };
        f.run(no_input, body);
        bool click = false;
        SUBCASE("it goes out of view in that frame") {
            clipped = true;
        }
        SUBCASE("a click outside it takes the keyboard in that frame") {
            click = true;
        }
        SUBCASE("it is read-only") {
            read_only = true;
        }
        nk_text_edit& ed = editor.native();
        ed.select_start = 2;
        ed.select_end = 6;
        f.run([=](nk_context* c) {
            if (click) {
                nk_input_motion(c, 20, 300);
                nk_input_button(c, NK_BUTTON_LEFT, 20, 300, nk_true);
            }
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
        }, body);
        CHECK(ed.select_start == 2);
        CHECK(ed.select_end == 6);
        f.run([=](nk_context* c) {
            if (click) {
                nk_input_button(c, NK_BUTTON_LEFT, 20, 300, nk_false);
            }
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
        }, body);
        REQUIRE(editor.text() == "one two ");
        editor.redo();
        CHECK(editor.text() == full);
    }

    TEST_CASE("a text_editor field first on a grid's next line: Ctrl+Z with a click on its edge, or just past it") {
        // (a group a quarter of the window wide: the line's offset has a fraction, which nk_widget_bounds would
        // take into the field's width)
        nkx::text_editor editor;
        const std::string full = with_redo_step(editor);
        bool measure = true;
        bool focus = true;
        struct nk_rect cell{};
        frames f;
        const auto body = [&](nkx::context_ref ctx) {
            nk_layout_row_dynamic(ctx.native(), 200, 4);
            if (nk_group_begin(ctx.native(), "Group", 0)) {
                nkx_grid(ctx, 30, nkx::px(40), nkx::fill) {
                    nk_spacer(ctx.native());
                    nk_spacer(ctx.native());
                    if (measure) {
                        (void) nk_widget(&cell, ctx.native()); // (where Nuklear places it)
                    } else {
                        (void) nkx::edit(ctx, {.flags = nkx::edit_box, .focus = focus}, editor);
                        focus = false;
                    }
                }
                nk_group_end(ctx.native());
            }
        };
        f.run(no_input, body);
        measure = false;
        f.run(no_input, body);
        nk_text_edit& ed = editor.native();
        ed.select_start = 2;
        ed.select_end = 6;
        const int y = static_cast<int>(cell.y + cell.h / 2);
        int x = 0;
        bool keys = false;
        SUBCASE("on its last pixel column: the field keeps the keyboard and undoes") {
            x = static_cast<int>(cell.x + cell.w - 1);
            keys = true;
        }
        SUBCASE("on the pixel past it: the click takes the keyboard") {
            x = static_cast<int>(cell.x + cell.w);
        }
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
        }, body);
        f.run([=](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
        }, body);
        if (keys) {
            REQUIRE(editor.text() == "one ");
            editor.redo();
            CHECK(editor.text() == "one two ");
        } else {
            CHECK(ed.select_start == 2);
            CHECK(ed.select_end == 6);
            REQUIRE(editor.text() == "one two ");
        }
        editor.redo();
        CHECK(editor.text() == full);
    }

    TEST_CASE("an edit_box text_editor of more than 32767 characters: Ctrl+Z in a frame without keys is not taken") {
        const std::string base(33000, 'a');
        nkx::text_editor editor{base};
        editor.native().cursor = 0;
        editor.paste("xyz\n");
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        const int x = static_cast<int>(t.bounds.x + 4);
        const int y = static_cast<int>(t.bounds.y + t.bounds.h + 20); // (in the window, below the field)
        const int cursor = editor.native().cursor;
        const nkx::edit_result r = t.frame([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
        });
        CHECK_FALSE(r.changed);
        CHECK(editor.text() == "xyz\n" + base);
        CHECK(editor.native().cursor == cursor);
        const auto& drawn = t.f.texts;         // (the frame draws the text as it stays)
        CHECK(std::any_of(drawn.begin(), drawn.end(), [](const auto& d) { return d.text == "xyz"; }));
        editor.undo();
        CHECK(editor.text() == base);
        editor.redo();
        CHECK(editor.text() == "xyz\n" + base);
    }

    TEST_CASE("an edit_box text_editor of more than 32767 characters: Backspace or Delete with Ctrl+Z in one frame") {
        const auto together = [](auto& t, nk_keys key) {
            t.frame([key](nk_context* c) {
                nk_input_key(c, key, nk_true);
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
            });
            t.frame([key](nk_context* c) {
                nk_input_key(c, key, nk_false);
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
            });
        };
        SUBCASE("nothing to undo: the Backspace") {
            nkx::text_editor editor{std::string(40000, 'a')};
            auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
            t.click();
            t.key(NK_KEY_TEXT_END);
            together(t, NK_KEY_BACKSPACE);     // (Nuklear's own undo took the Backspace back and cut the cursor)
            CHECK(editor.text().size() == 39999);
            CHECK(editor.native().cursor == 39999);
        }
        SUBCASE("a step to undo: the field's undo, then the Backspace") {
            nkx::text_editor editor{std::string(40000, 'a')};
            editor.native().cursor = 0;
            editor.paste("x");
            auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
            t.click();
            t.key(NK_KEY_TEXT_END);
            together(t, NK_KEY_BACKSPACE);     // the 'x' goes, the cursor to 0, where Backspace deletes nothing
            CHECK(editor.text() == std::string(40000, 'a'));
            CHECK(editor.native().cursor == 0);
        }
        SUBCASE("Delete at 35000") {
            nkx::text_editor editor{std::string(40000, 'a')};
            auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
            t.click();
            editor.native().cursor = 35000;
            together(t, NK_KEY_DEL);
            CHECK(editor.text().size() == 39999);
            CHECK(editor.native().cursor == 35000);
        }
    }

    TEST_CASE("a text_editor: an undo past character 32767 leaves the cursor after the step's text") {
        nkx::text_editor editor{std::string(40000, 'a')};
        editor.paste("x");
        editor.undo();
        CHECK(editor.text().size() == 40000);
        CHECK(editor.native().cursor == 40000);
        editor.paste("y");
        CHECK(editor.text().size() == 40001);
        CHECK(editor.text().back() == 'y');
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z past character 32767 undoes, draws, and the application still sees "
              "the key") {
        nkx::text_editor editor{std::string(40000, 'a')};
        bool undo_seen = false;
        auto t = make_typing([&](nkx::context_ref ctx) {
            const nkx::edit_result r = nkx::edit(ctx, {.flags = nkx::edit_box}, editor);
            undo_seen = undo_seen || nk_input_is_key_pressed(&ctx.native()->input, NK_KEY_TEXT_UNDO) != 0;
            return r;
        });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("x");
        REQUIRE(editor.text().size() == 40001);
        CHECK(t.key(NK_KEY_TEXT_UNDO).changed); // (Nuklear's own undo cut the cursor to a short)
        CHECK(undo_seen);
        CHECK(editor.text().size() == 40000);
        CHECK(editor.native().cursor == 40000);
        t.type("y");
        CHECK(editor.text().size() == 40001);
        CHECK(editor.text().back() == 'y');
        t.key(NK_KEY_TEXT_REDO);
        CHECK(editor.text().size() == 40001);  // (typing dropped the redo step)
    }

    TEST_CASE("a text_editor field: typing in the frame of Ctrl+Z with nothing to undo is a step") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
            nk_input_char(c, 'x');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false); });
        REQUIRE(editor.text() == "xabc");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("settle_text_edit puts a no-cursor field's cursor at the end, as nk_edit_buffer adopts it") {
        nkx::text_editor editor{"abc"};
        nk_text_edit& ed = editor.native();
        ed.cursor = 1;
        frames f;
        f.run(no_input, [&ed](nkx::context_ref ctx) {
            (void) ctx;
            nkx::detail::settle_text_edit(ed, NK_EDIT_NO_CURSOR | NK_EDIT_SELECTABLE, true);
        });
        CHECK(ed.cursor == 3);
    }

    TEST_CASE("a no-cursor field (NK_EDIT_NO_CURSOR) types at the end, whatever its cursor was: a password field, "
              "and a text_editor's typing undoes") {
        const auto no_cursor = nkx::flags<nkx::edit_flags>(static_cast<nk_flags>(NK_EDIT_NO_CURSOR |
                                                                                  NK_EDIT_ALWAYS_INSERT_MODE));
        std::string secret = "abc";
        auto t = make_typing([&secret, no_cursor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = no_cursor, .password = true}, secret);
        });
        t.click();
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_LEFT, nk_true); });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_LEFT, nk_false);
            nk_input_char(c, 'x');
        });
        CHECK(secret == "abcx");

        nkx::text_editor editor{"ad"};
        auto u = make_typing([&editor, no_cursor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = no_cursor}, editor);
        });
        u.click();
        u.frame([](nk_context* c) { nk_input_key(c, NK_KEY_LEFT, nk_true); });
        editor.select_all();
        u.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_LEFT, nk_false);
            nk_input_char(c, 'x');
        });
        REQUIRE(editor.text() == "adx");
        editor.undo();
        CHECK(editor.text() == "ad");
    }

    TEST_CASE("a password field: stray continuation bytes at the start go with the first character, alone they are "
              "one") {
        std::string secret = "\x80" "ab";
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.click();
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_BACKSPACE);
        CHECK(secret.empty());
        secret = "\x80\x80";
        t.key(NK_KEY_TEXT_END);
        t.key(NK_KEY_BACKSPACE);
        CHECK(secret.empty());
        CHECK(nkx::detail::utf8_length("\x80" "ab") == 2);
        CHECK(nkx::detail::utf8_offset("\x80" "ab", 0) == 0);
        CHECK(nkx::detail::utf8_offset("\x80" "ab", 1) == 2);
        CHECK(nkx::detail::utf8_length("\x80\x80") == 1);
    }

    TEST_CASE("a password field drops an edit in a frame that also moves the caret: the stars can't tell where it "
              "went") {
        std::string secret = "abcdef";
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        // Backspace, then Home (Nuklear's order): not the first character deleted
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_true);
            nk_input_key(c, NK_KEY_TEXT_START, nk_true);
        });
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_false);
            nk_input_key(c, NK_KEY_TEXT_START, nk_false);
        });
        CHECK(secret == "abcdef");
        // A selection, then Left (which ends it) and typing: not the selection replaced by stars
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_LEFT, nk_true);
            nk_input_char(c, 'x');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_LEFT, nk_false); });
        CHECK(secret == "abcdef");
        // Alone, each goes in
        t.key(NK_KEY_TEXT_END);
        t.key(NK_KEY_BACKSPACE);
        CHECK(secret == "abcde");
        t.type("x");
        CHECK(secret == "abcdex");
    }

    TEST_CASE("a password field takes a paste that starts with stray continuation bytes, anywhere; the caret stays "
              "after it") {
        std::string secret = "abc";
        auto t = make_typing([&secret](nkx::context_ref ctx) { return nkx::edit(ctx, {.password = true}, secret); });
        t.f.ctx.clip.paste = [](nk_handle, nk_text_edit* ed) { (void) nkx::detail::paste_utf8(*ed, "\x80\x80" "de"); };
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        CHECK(t.key(NK_KEY_PASTE).changed);
        CHECK(secret == "a" "\x80\x80" "debc");
        // (the strays join 'a' among the stars: Nuklear's caret, after 'e' in its glyphs, is after the third star)
        t.type("z");
        CHECK(secret == "a" "\x80\x80" "dezbc");
    }

    TEST_CASE("star_at: a glyph boundary of the masked text among the rebuilt text's stars") {
        using state = nkx::detail::edit_focus_state;
        const std::string masked = "*" "\x80\x80" "de**"; // "abc", "\x80\x80de" pasted after 'a'
        const auto u = nkx::detail::unmask("abc", masked, state{true, 1, 1, 1}, state{true, 5, 5, 5});
        REQUIRE(u.has_value());
        CHECK(u->text == "a" "\x80\x80" "debc");
        CHECK(nkx::detail::star_at(*u, masked, 0) == 0);
        CHECK(nkx::detail::star_at(*u, masked, 1) == 1);
        CHECK(nkx::detail::star_at(*u, masked, 2) == 1); // (between the strays: in 'a''s character)
        CHECK(nkx::detail::star_at(*u, masked, 3) == 1);
        CHECK(nkx::detail::star_at(*u, masked, 4) == 2);
        CHECK(nkx::detail::star_at(*u, masked, 5) == 3);
        CHECK(nkx::detail::star_at(*u, masked, 6) == 4);
        CHECK(nkx::detail::star_at(*u, masked, 7) == 5);
        // Pasted at the start: the strays go with the first character there
        const std::string first = "\x80\x80" "de***";
        const auto v = nkx::detail::unmask("abc", first, state{true, 0, 0, 0}, state{true, 4, 4, 4});
        REQUIRE(v.has_value());
        CHECK(v->text == "\x80\x80" "deabc");
        CHECK(nkx::detail::star_at(*v, first, 4) == 2);
        CHECK(nkx::detail::star_at(*v, first, 7) == 5);
    }

    TEST_CASE("filter::ascii takes the characters below U+0080 only (Nuklear's own takes U+0080 too)") {
        CHECK(nkx::filter::ascii(nullptr, 'a'));
        CHECK(nkx::filter::ascii(nullptr, 0x7F));
        CHECK_FALSE(nkx::filter::ascii(nullptr, 0x80));
        CHECK_FALSE(nkx::filter::ascii(nullptr, 0x430));
        CHECK(nk_filter_ascii(nullptr, 0x80));  // (why nkx has its own)
    }

    TEST_CASE("a text_editor field: Ctrl+Z puts back the selection the step had before; Ctrl+A and a copy take the "
              "text there is") {
        g_copied = "unchanged";
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("ab ");
        t.type("cd");
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == "ab ");
        t.key(NK_KEY_COPY);
        CHECK(g_copied.empty());               // (no selection before "cd" was typed)
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_COPY);
        CHECK(g_copied == "ab ");
    }

    TEST_CASE("clamp_text_edit moves the cursor and selection inside the text, as Nuklear's own clamp") {
        nkx::text_editor editor("abc");
        nk_text_edit& ed = editor.native();
        ed.select_start = 1;
        ed.select_end = 9;
        ed.cursor = 9;
        nkx::detail::clamp_text_edit(ed);
        CHECK(ed.select_start == 1);
        CHECK(ed.select_end == 3);
        CHECK(ed.cursor == 3);
        ed.select_start = 5;                   // a selection wholly past the end is emptied there
        ed.select_end = 7;
        ed.cursor = 0;
        nkx::detail::clamp_text_edit(ed);
        CHECK(ed.select_start == ed.select_end);
        CHECK(ed.cursor == 3);
    }

    TEST_CASE("glyph_bytes: a glyph count in bytes, decoded as Nuklear decodes its strings") {
        CHECK(nkx::detail::glyph_bytes("\xC3\xA9\xA9" "b", 1) == 2); // "é", then a byte that starts nothing
        CHECK(nkx::detail::glyph_bytes("\xC3\xA9\xA9" "b", 2) == 3);
        CHECK(nkx::detail::glyph_bytes("\xE2\x82" "B", 1) == 2); // a '€' cut short by 'B' is a glyph
        // A selection that ends the text: nothing after it is read
        const std::array<char, 4> euro_a{'\xE2', '\x82', '\xAC', 'a'};
        CHECK(nkx::detail::glyph_bytes(euro_a.data(), 2) == 4);
    }

    TEST_CASE("text_editor: typing before the end is a step; the history survives the field losing and regaining "
              "the keyboard") {
        nkx::text_editor editor{"ad"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.type("bc"); // (between 'a' and 'd')
        CHECK(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "ad");
        editor.redo();
        CHECK(editor.text() == "abcd");
        t.key(NK_KEY_TEXT_END);
        t.type("e");
        CHECK(editor.text() == "abcde");
        // A click elsewhere takes the keyboard away; a click on the field gives it back
        t.frame([](nk_context* c) {
            nk_input_motion(c, 5, 200);
            nk_input_button(c, NK_BUTTON_LEFT, 5, 200, nk_true);
        });
        t.frame([](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, 5, 200, nk_false); });
        CHECK_FALSE(t.frame(no_input).focused);
        t.click();
        CHECK(t.frame(no_input).focused);
        editor.undo();
        CHECK(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "ad");
    }

    TEST_CASE("typed_pieces: a frame's typing cut after each run of spaces, tabs and line breaks but its last") {
        using nkx::detail::text_change;
        const auto pieces = [](text_change c) { return nkx::detail::typed_pieces(std::move(c)); };
        const nkx::detail::text_selection caret{3, 3, 3};

        const auto whole = pieces(text_change{3, "", "abc", caret});
        REQUIRE(whole.size() == 1);
        CHECK(whole[0].inserted == "abc");
        CHECK(pieces(text_change{3, "", "ab ", caret}).size() == 1); // (ending in a space: the run just ends)

        const auto cut = pieces(text_change{3, "", "a  \tb\nc", caret});
        REQUIRE(cut.size() == 3);
        CHECK(cut[0].inserted == "a  \t");     // (a run of them stays with what it ends)
        CHECK(cut[1].inserted == "b\n");
        CHECK(cut[2].inserted == "c");
        CHECK(cut[0].at == 3);
        CHECK(cut[1].at == 7);
        CHECK(cut[2].at == 9);
        CHECK(cut[1].before.cursor == 7);
        CHECK(cut[1].before.select_start == 7);
        CHECK(cut[1].before.select_end == 7);
        CHECK(cut[2].before.cursor == 9);

        // In replace mode each piece takes as many glyphs of what was typed over as it types
        const auto over = pieces(text_change{0, "\xC3\xA9" "bcd", "x y\xE2\x82\xAC", nkx::detail::text_selection{}});
        REQUIRE(over.size() == 2);
        CHECK(over[0].inserted == "x ");
        CHECK(over[0].removed == "\xC3\xA9" "b");
        CHECK(over[1].at == 2);
        CHECK(over[1].inserted == "y\xE2\x82\xAC");
        CHECK(over[1].removed == "cd");
        CHECK(over[1].before.cursor == 2);
        // Typing past the text's end types over less: the pieces past it take nothing
        const auto past = pieces(text_change{0, "ab", "x yz", nkx::detail::text_selection{}});
        REQUIRE(past.size() == 2);
        CHECK(past[0].removed == "ab");
        CHECK(past[1].removed.empty());
        CHECK(past[1].inserted == "yz");
    }

    TEST_CASE("a text_editor field: a run of Backspaces through a doubled letter is one step; a redo of one puts "
              "the caret where it deleted") {
        nkx::text_editor editor{"hello"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        for (int i = 0; i < 3; ++i) {
            t.key(NK_KEY_RIGHT);               // hel|lo
        }
        for (int i = 0; i < 3; ++i) {
            t.key(NK_KEY_BACKSPACE);           // (the first deletes an 'l' before an 'l')
        }
        REQUIRE(editor.text() == "lo");
        editor.undo();
        CHECK(editor.text() == "hello");
        CHECK_FALSE(editor.can_undo());

        nkx::text_editor repeated{"aaaa"};
        auto u = make_typing([&repeated](nkx::context_ref ctx) { return nkx::edit(ctx, repeated); });
        u.click();
        u.key(NK_KEY_TEXT_START);
        u.key(NK_KEY_RIGHT);
        u.key(NK_KEY_RIGHT);
        u.key(NK_KEY_BACKSPACE);
        REQUIRE(repeated.native().cursor == 1);
        repeated.undo();
        CHECK(repeated.native().cursor == 2);
        repeated.redo();
        CHECK(repeated.text() == "aaa");
        CHECK(repeated.native().cursor == 1);
    }

    TEST_CASE("a text_editor field: typing over the same character in replace mode carries the run on") {
        nkx::text_editor editor{"abcd"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, editor);
        });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_TEXT_REPLACE_MODE);
        t.type("X");
        t.type("b");                           // over the 'b': the text stays, the caret moves on
        t.type("Y");
        REQUIRE(editor.text() == "XbYd");
        editor.undo();
        CHECK(editor.text() == "abcd");
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("a text_editor field: a space typed inside a frame's typing ends the run there") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("ab");
        t.type("c d");                         // (several characters a frame: a slow frame, or events between)
        t.type("e");
        REQUIRE(editor.text() == "abc de");
        editor.undo();
        CHECK(editor.text() == "abc ");
        CHECK(editor.native().cursor == 4);
        editor.undo();
        CHECK(editor.text().empty());
        CHECK_FALSE(editor.can_undo());
        editor.redo();
        editor.redo();
        CHECK(editor.text() == "abc de");
    }

    TEST_CASE("a text_editor field: losing the keyboard ends the typing run, whether or not Nuklear reports it") {
        nkx::text_editor editor;
        bool unfocus = false;
        bool focus = false;
        auto t = make_typing([&](nkx::context_ref ctx) {
            if (unfocus) {
                nkx::unfocus_edit(ctx);        // (no DEACTIVATED event: the field just isn't the one any more)
            }
            return nkx::edit(ctx, {.focus = focus}, editor);
        });
        t.click();
        t.type("ab");
        unfocus = true;
        t.frame(no_input);
        unfocus = false;
        REQUIRE_FALSE(t.frame(no_input).focused);
        focus = true;
        t.frame(no_input);
        focus = false;
        REQUIRE(t.frame(no_input).focused);
        t.type("cd");
        REQUIRE(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "ab");
    }

    TEST_CASE("a text_editor field: Ctrl+Z and Ctrl+Y in one frame leave the text as it was, and no change") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("ab");
        const nkx::edit_result r = t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
            nk_input_key(c, NK_KEY_TEXT_REDO, nk_true);
        });
        CHECK(editor.text() == "ab");
        CHECK_FALSE(r.changed);
    }

    TEST_CASE("text_editor: a step made through the class is found around the selection and the caret: a redo puts "
              "the caret after it in repeated text, and the step keeps only what changed") {
        nkx::text_editor repeated{"aaa"};
        REQUIRE(repeated.paste("a"));
        repeated.undo();
        CHECK(repeated.native().cursor == 3);
        repeated.redo();
        CHECK(repeated.text() == "aaaa");
        CHECK(repeated.native().cursor == 4);

        nkx::text_editor twice{"abcabc"};
        twice.native().select_start = 3;
        twice.native().select_end = 6;
        REQUIRE(twice.cut());
        twice.undo();
        CHECK(twice.text() == "abcabc");
        twice.redo();
        CHECK(twice.text() == "abc");
        CHECK(twice.native().cursor == 3);

        // Each one-byte paste into a long text is a step of a byte or so: the byte limit keeps both
        nkx::text_editor long_text{std::string(1000, 'x'), nkx::history_limits{.steps = 100, .bytes = 2500}};
        REQUIRE(long_text.paste("y"));
        REQUIRE(long_text.paste("z"));
        long_text.undo();
        REQUIRE(long_text.can_undo());
        long_text.undo();
        CHECK(long_text.text() == std::string(1000, 'x'));

        // set_text keeps only what differs, around the caret: two steps of 10 and 2 bytes fit a history of 12 (the
        // whole texts, 22 bytes a step, would keep only the newest)
        nkx::text_editor replaced{"hello world", nkx::history_limits{.steps = 100, .bytes = 12}};
        replaced.set_text("hello there");
        replaced.set_text("hello thera");
        replaced.undo();
        CHECK(replaced.text() == "hello there");
        REQUIRE(replaced.can_undo());
        replaced.undo();
        CHECK(replaced.text() == "hello world");
        replaced.redo();
        CHECK(replaced.text() == "hello there");
    }

    TEST_CASE("text_editor: its text is all of the buffer's bytes, a lone lead byte cut short by the end included; "
              "the history keeps them") {
        nkx::text_editor editor{"\xC3" "a"};       // (0xC3 cut short by 'a': a glyph of its own)
        REQUIRE(editor.text() == "\xC3" "a");
        editor.native().select_start = 1;
        editor.native().select_end = 2;
        REQUIRE(editor.cut());
        CHECK(editor.text() == "\xC3");            // (Nuklear counts no glyph in it, but it is there)
        editor.undo();
        CHECK(editor.text() == "\xC3" "a");
        editor.redo();
        CHECK(editor.text() == "\xC3");
        // set_text and clear replace it too (Nuklear's selection has no glyph to take there)
        editor.set_text("hello");
        CHECK(editor.text() == "hello");
        CHECK(editor.native().cursor == 5);
        editor.clear();
        CHECK(editor.text().empty());
        editor.undo();
        CHECK(editor.text() == "hello");
        editor.undo();
        CHECK(editor.text() == "\xC3");
    }

    TEST_CASE("text_editor: a redo puts the caret after a lead byte that ends what it put back, a glyph of its own") {
        nkx::text_editor editor{"\xE2XA"};    // (0xE2 cut short by 'X': a glyph)
        REQUIRE(editor.native().string.len == 3);
        editor.native().select_start = 1;
        editor.native().select_end = 2;        // "X"
        REQUIRE(editor.cut());
        REQUIRE(editor.native().cursor == 1);
        editor.undo();
        editor.redo();
        CHECK(editor.text() == "\xE2" "A");
        CHECK(editor.native().cursor == 1);
    }

    TEST_CASE("a text_editor field out of view leaves the window's edit mode alone: the field with the keyboard keeps "
              "the mode its keys choose") {
        frames f;
        nkx::text_editor editor{"e"};
        std::string other = "f";
        float editor_x = 10;
        const auto body = [&](nkx::context_ref ctx) {
            nk_context* c = ctx.native();
            nk_layout_space_begin(c, NK_STATIC, 200, 2);
            nk_layout_space_push(c, nk_rect(editor_x, 10, 150, 30));
            (void) nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, editor);
            nk_layout_space_push(c, nk_rect(10, 60, 150, 30));
            (void) nkx::edit(ctx, {.flags = nkx::edit_flags::selectable}, other);
            nk_layout_space_end(c);
        };
        const auto click = [&](int x, int y) {
            f.run([=](nk_context* c) {
                nk_input_motion(c, x, y);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            }, body);
            f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        };
        f.run(no_input, body);
        const int pad = static_cast<int>(f.ctx.style.window.padding.y);
        click(50, 25 + pad);
        REQUIRE(editor.native().active == 1);
        REQUIRE(editor.native().mode == NK_TEXT_EDIT_MODE_VIEW); // (a click starts a field in view mode)
        editor_x = -1000;                      // out of view, with the keyboard
        f.run(no_input, body);
        click(50, 75 + pad);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_INSERT_MODE, nk_true); }, body);
        f.run([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_INSERT_MODE, nk_false); }, body);
        f.run([](nk_context* c) { nk_input_char(c, '3'); }, body);
        CHECK(other.find('3') != std::string::npos);
    }

    TEST_CASE("text_editor: an undo or a redo allocates nothing (it puts back a text the buffer held); where the text "
              "can't grow, set_text and a field that can't make room for the frame's typing throw std::bad_alloc and "
              "change nothing") {
        const auto failing = [](nk_handle, void*, nk_size) -> void* { return nullptr; };
        SUBCASE("an undo and a redo") {
            nkx::text_editor editor{std::string(3000, 'A')};
            editor.set_text(std::string(3000, 'B'));
            editor.select_all();
            REQUIRE(editor.paste("C"));
            nk_buffer& b = editor.native().string.buffer;
            const nk_plugin_alloc alloc = b.pool.alloc;
            b.pool.alloc = failing;
            editor.undo();
            CHECK(editor.text() == std::string(3000, 'B'));
            editor.undo();
            CHECK(editor.text() == std::string(3000, 'A'));
            editor.redo();
            editor.redo();
            CHECK(editor.text() == "C");
            b.pool.alloc = alloc;
        }
        SUBCASE("set_text") {
            nkx::text_editor editor{"world"};
            REQUIRE(editor.paste("x"));
            nk_buffer& b = editor.native().string.buffer;
            const nk_plugin_alloc alloc = b.pool.alloc;
            b.pool.alloc = failing;
            CHECK_THROWS_AS(editor.set_text(std::string(2 * b.size, 'z')), std::bad_alloc);
            b.pool.alloc = alloc;
            CHECK(editor.text() == "worldx");
            REQUIRE(editor.can_undo());
            editor.undo();
            CHECK(editor.text() == "world");
        }
        SUBCASE("a field") {
            nkx::text_editor editor;
            int thrown = 0;
            auto t = make_typing([&](nkx::context_ref ctx) {
                try {
                    return nkx::edit(ctx, editor);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                    return nkx::edit_result{};
                }
            });
            t.click();
            const struct nk_rect field = t.bounds;
            nk_buffer& b = editor.native().string.buffer;
            REQUIRE(editor.paste(std::string(b.size - b.allocated - 4, 'x'))); // (room for 4 bytes)
            const std::string text(editor.text());
            const nk_plugin_alloc alloc = b.pool.alloc;
            b.pool.alloc = failing;
            t.type("y");
            b.pool.alloc = alloc;
            CHECK(thrown == 1);
            CHECK(editor.text().size() == text.size());
            CHECK(editor.text() == text);
            t.bounds = field;                  // (the failed frame's result had none)
            t.click();                         // (the field missed a frame, so Nuklear took the keyboard back)
            t.type("y");
            CHECK(thrown == 1);
            CHECK(editor.text().size() == text.size() + 1);
        }
    }

    TEST_CASE("text_editor: Nuklear's deletion at the end of a full buffer reads past the text, inside the block") {
        // nk_str_delete_runes decodes a glyph after what it deletes as if the text went on: text_block_alloc keeps
        // NK_UTF_SIZE zeroed bytes past each block. (A sanitizer build checks the read.)
        nkx::text_editor editor;
        nk_buffer& b = editor.native().string.buffer;
        REQUIRE(editor.paste(std::string(b.size, 'x')));
        REQUIRE(b.allocated == b.size);        // full
        nk_str_delete_runes(&editor.native().string, editor.native().string.len - 1, 1);
        CHECK(b.allocated == b.size - 1);
        void* block = nkx::detail::text_block_alloc(nk_handle{}, nullptr, 16);
        REQUIRE(block != nullptr);
        const auto* bytes = static_cast<const unsigned char*>(block);
        CHECK(std::all_of(bytes, bytes + 16 + NK_UTF_SIZE, [](unsigned char c) { return c == 0; }));
        nkx::detail::text_block_free(nk_handle{}, block);
    }

    TEST_CASE("a single-line text_editor field: an undo that leaves the caret in the field's last caret width "
              "scrolls it into view, as Nuklear's own scrolling would") {
        nkx::text_editor editor{"x"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.style.edit.cursor_size = 8;
        t.click();
        const nk_style_edit& s = t.f.ctx.style.edit;
        const float area = t.bounds.w - 2 * s.padding.x - 2 * s.border;
        // A caret at k * 8 pixels (the test font's glyphs are 8 wide), within the last caret width of the area
        auto k = static_cast<int>(std::ceil((area - 8) / 8));
        if (8.0f * static_cast<float>(k) >= area) {
            --k;
        }
        REQUIRE(8.0f * static_cast<float>(k) >= area - 8);
        editor.set_text(std::string(static_cast<std::size_t>(k), 'a'));
        t.key(NK_KEY_TEXT_START);
        REQUIRE(editor.native().scrollbar.x == 0);
        editor.native().cursor = k;
        (void) editor.paste("Z");
        editor.native().cursor = 0;
        editor.undo();                         // the caret back at k
        const nkx::edit_result r = t.frame(no_input);
        REQUIRE(r.caret.has_value());
        CHECK(r.caret->w == doctest::Approx(8)); // all of it shows
        const float scrolled = editor.native().scrollbar.x;
        t.key(NK_KEY_SHIFT);                   // (a key Nuklear handles: it follows the caret by its own rule)
        CHECK(editor.native().scrollbar.x == scrolled);
    }

    namespace {
        /// What the fuzzed field's clipboard pastes next
        std::string g_paste;

        void paste_text(nk_handle, nk_text_edit* ed) { (void) nkx::detail::paste_utf8(*ed, g_paste); }

        /**
         * The texts between the steps of a frame that only typed, at glyph @p caret of @p before: its typing is cut
         * after each run of spaces, tabs and line breaks but the last, as typed a frame each. Tried as an insertion
         * and as typing over what follows (replace mode), as either explains @p after.
         */
        void add_typing_cuts(std::set<std::string>& seen, const std::string& before, const std::string& after,
                             int caret) {
            const std::size_t at = nkx::detail::glyph_offset(before, caret);
            if (at > after.size() || after.compare(0, at, before, 0, at) != 0) {
                return;
            }
            const std::string_view rest = std::string_view(before).substr(at);
            const auto replaced = [&rest](std::string_view typed) {
                return nkx::detail::glyph_offset(rest, nk_utf_len(typed.data(), static_cast<int>(typed.size())));
            };
            for (std::size_t length = 1; at + length <= after.size(); ++length) {
                const std::string_view typed(after.data() + at, length);
                for (const bool over : {false, true}) {
                    const std::size_t gone = over ? replaced(typed) : 0;
                    if (after.size() - at - length != rest.size() - gone ||
                        after.compare(at + length, std::string::npos, before, at + gone, std::string::npos) != 0) {
                        continue;
                    }
                    for (std::size_t k = 1; k < length; ++k) {
                        if (nkx::detail::ends_typing_run(typed[k - 1]) && !nkx::detail::ends_typing_run(typed[k])) {
                            const std::string_view head = typed.substr(0, k);
                            seen.insert(before.substr(0, at) + std::string(head) +
                                        std::string(rest.substr(over ? replaced(head) : 0)));
                        }
                    }
                }
            }
        }

        /// The caret and the selection lie in the text (an empty selection is none, wherever Nuklear left it)
        [[nodiscard]] bool selection_in_text(const nk_text_edit& ed) {
            const int n = ed.string.len;
            const auto in = [n](int at) { return at >= 0 && at <= n; };
            return in(ed.cursor) && (ed.select_start == ed.select_end || (in(ed.select_start) && in(ed.select_end)));
        }
    }

    TEST_CASE("a text_editor field, fuzzed: each undo gives back a text the field had, undoing all the first one, and "
              "redoing all the last") {
        static constexpr std::array k_keys{
            NK_KEY_DEL, NK_KEY_ENTER, NK_KEY_TAB, NK_KEY_BACKSPACE, NK_KEY_COPY, NK_KEY_CUT, NK_KEY_PASTE, NK_KEY_UP,
            NK_KEY_DOWN, NK_KEY_LEFT, NK_KEY_RIGHT, NK_KEY_TEXT_INSERT_MODE, NK_KEY_TEXT_REPLACE_MODE,
            NK_KEY_TEXT_RESET_MODE, NK_KEY_TEXT_LINE_START, NK_KEY_TEXT_LINE_END, NK_KEY_TEXT_START, NK_KEY_TEXT_END,
            NK_KEY_TEXT_UNDO, NK_KEY_TEXT_REDO, NK_KEY_TEXT_SELECT_ALL, NK_KEY_TEXT_WORD_LEFT, NK_KEY_TEXT_WORD_RIGHT,
            NK_KEY_TEXT_UNDO, NK_KEY_TEXT_UNDO, NK_KEY_TEXT_REDO, NK_KEY_BACKSPACE, NK_KEY_DEL}; // (some weigh more)
        static const std::array<std::string, 7> k_pastes{"P", "\xC3\xA9\xE2\x82\xAC", "two\nlines", "  ", "x y",
                                                         std::string(40, 'w'), "\xE2\x82"}; // (a '€' cut short)
        static constexpr std::array<nk_rune, 4> k_runes{0xE9, 0x20AC, 0x1F600, 'q'};
        static const std::string k_typed = "abc  \n\t xyz";
        static const std::string k_typed_with_keys = "abcxyz"; // (no whitespace: see add_typing_cuts)
        const std::string start = "start\nof the text";
        for (unsigned seed = 1; seed <= 24; ++seed) {
            CAPTURE(seed);
            std::mt19937 rng(seed);
            const auto pick = [&rng](std::size_t n) {
                return std::uniform_int_distribution<std::size_t>(0, n - 1)(rng);
            };
            const auto chance = [&](int percent) { return static_cast<int>(pick(100)) < percent; };
            // Half the seeds keep the mode their keys choose (not always inserting)
            const nkx::flags<nkx::edit_flags> field_flags = seed % 2 == 0
                ? nkx::edit_box
                : nkx::flags<nkx::edit_flags>(static_cast<nk_flags>(NK_EDIT_SELECTABLE | NK_EDIT_MULTILINE |
                                                                     NK_EDIT_CLIPBOARD | NK_EDIT_ALLOW_TAB));
            nkx::text_editor editor{start, nkx::history_limits{.steps = 1000000, .bytes = std::size_t{1} << 30}};
            auto t = make_typing([&](nkx::context_ref ctx) {
                return nkx::edit(ctx, {.flags = field_flags}, editor);
            });
            t.f.ctx.clip.copy = copy_glyphs;
            t.f.ctx.clip.paste = paste_text;
            t.click();
            t.key(NK_KEY_TEXT_INSERT_MODE);
            std::set<std::string> seen{std::string(editor.text())};
            for (int i = 0; i < 250; ++i) {
                std::vector<nk_keys> keys;
                const std::size_t count = 1 + pick(chance(15) ? 3 : 1);
                for (std::size_t k = 0; k < count; ++k) {
                    keys.push_back(k_keys[pick(k_keys.size())]);
                }
                std::string typed;
                std::vector<nk_rune> runes;
                if (chance(55)) {
                    keys.clear();              // (mostly typing alone)
                }
                const bool shift = chance(20);
                std::optional<std::pair<int, int>> press;
                if (chance(6)) {
                    const auto inside = [&pick](float from, float size) {
                        return static_cast<int>(from) + 2 + static_cast<int>(pick(static_cast<std::size_t>(size) - 4));
                    };
                    press = std::pair{inside(t.bounds.x, t.bounds.w), inside(t.bounds.y, t.bounds.h)};
                }
                // Typing alone may hold spaces: the steps it makes are cut after them, and add_typing_cuts knows the
                // texts between. With keys or a click, which may undo or move first, it holds none.
                const bool typing_alone = keys.empty() && !press;
                const std::string& chars = typing_alone ? k_typed : k_typed_with_keys;
                if (keys.empty() || chance(20)) {
                    const std::size_t n = 1 + pick(chance(10) ? 4 : 1);
                    for (std::size_t c = 0; c < n; ++c) {
                        if (chance(15)) {
                            runes.push_back(k_runes[pick(k_runes.size())]);
                        } else {
                            typed += chars[pick(chars.size())];
                        }
                    }
                }
                g_paste = k_pastes[pick(k_pastes.size())];
                const std::string before(editor.text());
                const int caret = editor.native().cursor;
                const nkx::edit_result r = t.frame([&](nk_context* c) {
                    if (shift) {
                        nk_input_key(c, NK_KEY_SHIFT, nk_true);
                    }
                    if (press) {
                        nk_input_motion(c, press->first, press->second);
                        nk_input_button(c, NK_BUTTON_LEFT, press->first, press->second, nk_true);
                    }
                    for (const nk_keys k : keys) {
                        nk_input_key(c, k, nk_true);
                    }
                    for (const char ch : typed) {
                        nk_input_char(c, ch);
                    }
                    for (const nk_rune rune : runes) {
                        nk_input_unicode(c, rune);
                    }
                });
                if (std::string(editor.text()) != before) {
                    CHECK(r.changed);
                }
                CHECK(selection_in_text(editor.native()));
                seen.insert(std::string(editor.text()));
                if (typing_alone) {
                    add_typing_cuts(seen, before, std::string(editor.text()), caret);
                }
                const std::string between(editor.text());
                t.frame([&](nk_context* c) {
                    if (shift) {
                        nk_input_key(c, NK_KEY_SHIFT, nk_false);
                    }
                    if (press) {
                        nk_input_button(c, NK_BUTTON_LEFT, press->first, press->second, nk_false);
                    }
                    for (const nk_keys k : std::set<nk_keys>(keys.begin(), keys.end())) {
                        nk_input_key(c, k, nk_false); // (once: a key down twice is a repeat, released once)
                    }
                });
                REQUIRE(editor.text() == between); // (a frame of releases changes nothing)
                if (chance(5) && editor.can_undo()) {
                    editor.undo();             // and back: the same text
                    editor.redo();
                    REQUIRE(editor.text() == between);
                }
            }
            const std::string last(editor.text());
            int undone = 0;
            while (editor.can_undo()) {
                editor.undo();
                ++undone;
                REQUIRE(seen.contains(std::string(editor.text())));
                REQUIRE(selection_in_text(editor.native()));
            }
            CHECK(editor.text() == start);
            for (int i = 0; i < undone; ++i) {  // (as many: steps the field undid may follow)
                REQUIRE(editor.can_redo());
                editor.redo();
                REQUIRE(selection_in_text(editor.native()));
            }
            CHECK(editor.text() == last);
            t.frame(no_input);                 // (the field draws what the undos and redos left)
        }
    }

    TEST_CASE("a focus request with focus_window for a window under another: the typing reaches it") {
        test_support::frames f; // (its context only: two windows of our own)
        std::string under = "u", over = "o";
        bool focus = false;
        const auto frame = [&](auto&& input) {
            nk_input_begin(&f.ctx);
            input(&f.ctx);
            nk_input_end(&f.ctx);
            const nkx::context_ref ctx(&f.ctx);
            if (focus) {
                (void)nkx::focus_window(ctx, "Under"); // (typing goes to the active window: Under, on top)
            }
            nkx_window(ctx, "Under", nkx::rect(0, 0, 200, 100), nkx::window_flags::title) {
                nkx_row(ctx, 30, 1) { (void)nkx::edit(ctx, {.focus = focus}, under); }
            }
            nkx_window(ctx, "Over", nkx::rect(50, 50, 200, 100), nkx::window_flags::title) {
                nkx_row(ctx, 30, 1) { (void)nkx::edit(ctx, over); }
            }
            nk_clear(&f.ctx);
        };
        frame(no_input);
        frame(no_input);
        focus = true;
        frame(no_input);
        focus = false;
        frame([](nk_context* c) { nk_input_char(c, 'x'); });
        frame(no_input);
        CHECK(under == "xu"); // (Nuklear starts a requested field with the cursor at the start)
        CHECK(over == "o");
    }

    TEST_CASE("a field without the keyboard still reports hover and entered") {
        std::string text = "abc";
        auto w = test_support::make_widget([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
        const int x = w.x_at(0.5f);
        const int y = w.y_mid();
        const auto idle = w.idle();
        CHECK_FALSE(idle.hovered);
        CHECK_FALSE(idle.focused);
        const auto over = w.frame([x, y](nk_context* c) { nk_input_motion(c, x, y); });
        CHECK(over.hovered);
        CHECK(over.entered);
        CHECK_FALSE(over.focused);
        const auto still = w.idle();
        CHECK(still.hovered);
        CHECK_FALSE(still.entered);
    }
}

TEST_SUITE("nuklearpp_edit") {
    TEST_CASE("text_editor: an empty text is nothing, not a crash (§28.5)") {
        nkx::text_editor editor{"hello"};
        editor.clear();
        CHECK(editor.text().empty());
        editor.set_text("");
        CHECK(editor.text().empty());
        CHECK_FALSE(editor.paste(""));
        CHECK_FALSE(editor.paste(std::string_view{})); // (no characters at all: Nuklear would assert)
        nkx::text_editor empty{std::string_view{}};
        CHECK(empty.text().empty());
        CHECK(empty.paste("ab"));
        CHECK(empty.text() == "ab");
    }
}

namespace {
    /// A press and a release on the middle of `r`, a frame each
    template<typename Body>
    void click_on(frames& f, struct nk_rect r, Body& body) {
        const int x = static_cast<int>(r.x + r.w / 2);
        const int y = static_cast<int>(r.y + r.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
    }
}

TEST_SUITE("nuklearpp_edit focus_lost") {
    TEST_CASE("a click on a field placed before the focused one: the focused one tells focus_lost in that frame") {
        frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        int lost_b = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { ra = nkx::edit(ctx, a); }
            nkx_row(ctx, 30, 1) {
                rb = nkx::edit(ctx, b);
                lost_b += rb.focus_lost ? 1 : 0;
            }
        };
        f.run(no_input, body);
        click_on(f, rb.bounds, body);
        REQUIRE(rb.focused);
        const struct nk_rect at = ra.bounds;
        const int x = static_cast<int>(at.x + at.w / 2);
        const int y = static_cast<int>(at.y + at.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        CHECK(ra.focus_gained);
        CHECK_FALSE(rb.focused);
        CHECK(rb.focus_lost); // (Nuklear's own report misses it: the click went to a field before it)
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        f.run(no_input, body);
        CHECK(lost_b == 1);
    }

    TEST_CASE("a request after the focused field (a later field's focus, unfocus_edit): told in its next frame, once") {
        frames f;
        std::string a = "a";
        std::string b = "b";
        nkx::edit_result ra;
        nkx::edit_result rb;
        bool focus_b = false;
        bool unfocus = false;
        int lost_a = 0;
        int lost_b = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                ra = nkx::edit(ctx, a);
                lost_a += ra.focus_lost ? 1 : 0;
            }
            nkx_row(ctx, 30, 1) {
                rb = nkx::edit(ctx, {.focus = focus_b}, b);
                lost_b += rb.focus_lost ? 1 : 0;
            }
            if (unfocus) {
                nkx::unfocus_edit(ctx);
            }
        };
        f.run(no_input, body);
        click_on(f, ra.bounds, body);
        REQUIRE(ra.focused);
        // b takes the keyboard by request, after a was placed: a tells it the next frame
        focus_b = true;
        f.run(no_input, body);
        focus_b = false;
        CHECK(ra.focused); // (as it was when placed)
        CHECK_FALSE(ra.focus_lost);
        CHECK(rb.focused);
        CHECK_FALSE(rb.focus_gained); // (a request: not Nuklear's)
        f.run(no_input, body);
        CHECK_FALSE(ra.focused);
        CHECK(ra.focus_lost);
        f.run(no_input, body);
        CHECK(lost_a == 1);
        // unfocus_edit after both: b tells it the next frame
        unfocus = true;
        f.run(no_input, body);
        unfocus = false;
        CHECK(rb.focused);
        f.run(no_input, body);
        CHECK(rb.focus_lost);
        f.run(no_input, body);
        CHECK(lost_b == 1);
        CHECK(lost_a == 1);
    }

    TEST_CASE("a text_editor field and a password field tell focus_lost for a click on a field placed before them") {
        frames f;
        std::string a = "a";
        nkx::text_editor editor{"text"};
        std::string secret = "pw";
        nkx::edit_result ra;
        nkx::edit_result re;
        nkx::edit_result rp;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { ra = nkx::edit(ctx, a); }
            nkx_row(ctx, 30, 1) { re = nkx::edit(ctx, editor); }
            nkx_row(ctx, 30, 1) { rp = nkx::edit(ctx, {.password = true}, secret); }
        };
        f.run(no_input, body);
        click_on(f, re.bounds, body);
        REQUIRE(re.focused);
        const int x = static_cast<int>(ra.bounds.x + ra.bounds.w / 2);
        const int y = static_cast<int>(ra.bounds.y + ra.bounds.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        CHECK(re.focus_lost);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        click_on(f, rp.bounds, body);
        REQUIRE(rp.focused);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        CHECK(rp.focus_lost);
    }

    TEST_CASE("a field scrolled out of view lets the keyboard go: it tells focus_lost, and the next field keeps its "
              "own identity and keys") {
        frames f;
        std::string a = "a";
        std::string b = "b";
        std::string c = "c";
        nkx::edit_result ra;
        nkx::edit_result rb;
        struct nk_scroll scroll{0, 0};
        int lost_a = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 80, 1) {
                if (nk_group_scrolled_begin(ctx, &scroll, "fields", NK_WINDOW_NO_SCROLLBAR) != 0) {
                    nkx_row(ctx, 30, 1) {
                        ra = nkx::edit(ctx, a);
                        lost_a += ra.focus_lost ? 1 : 0;
                    }
                    nkx_row(ctx, 30, 1) { rb = nkx::edit(ctx, b); }
                    nkx_row(ctx, 30, 1) { (void) nkx::edit(ctx, c); }
                    nk_group_scrolled_end(ctx);
                }
            }
        };
        f.run(no_input, body);
        click_on(f, ra.bounds, body);
        REQUIRE(ra.focused);
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, body);
        REQUIRE(a == "ax");
        // Scrolled so that a is out of view and b in it, typing in the same frame and the next
        scroll.y = 45;
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'y'); }, body);
        CHECK(ra.focus_lost);
        CHECK_FALSE(rb.focused);
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'z'); }, body);
        CHECK(a == "ax");
        CHECK(b == "b");
        CHECK(c == "c");
        CHECK_FALSE(rb.focused);
        // Back in view: the keyboard is gone
        scroll.y = 0;
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'w'); }, body);
        f.run(no_input, body);
        CHECK_FALSE(ra.focused);
        CHECK(a == "ax");
        CHECK(lost_a == 1);
    }

    TEST_CASE("fields in popups taking turns in one window keep their records in the window: no table page is "
              "lost with a popup's window") {
        // Nuklear zeroes the window of a blocking popup to open another popup of its parent in it, its table pages
        // lost: the records of a popup's fields are in the parent's
        const auto in_use = [](const nk_context& ctx) {
            unsigned handed = 0;
            for (const struct nk_page* page = ctx.pool.pages; page != nullptr; page = page->next) {
                handed += page->size;
            }
            unsigned free = 0;
            for (const struct nk_page_element* e = ctx.freelist; e != nullptr; e = e->next) {
                ++free;
            }
            return handed - free;
        };
        frames f;
        std::string a = "a";
        std::string b = "b";
        int turn = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nk_spacer(ctx); }
            if (nk_popup_begin(ctx, NK_POPUP_STATIC, turn % 2 != 0 ? "B" : "A", 0, nk_rect(0, 0, 200, 100)) != 0) {
                nk_layout_row_dynamic(ctx, 30, 1);
                (void) nkx::edit(ctx, {.focus = true}, turn % 2 != 0 ? b : a);
                nk_popup_close(ctx);
                nk_popup_end(ctx);
            }
        };
        const auto rounds = [&](int n) {
            for (int i = 0; i < n; ++i) {
                f.run(no_input, body);
                ++turn;
            }
        };
        rounds(10);
        const unsigned after_10 = in_use(f.ctx);
        rounds(100);
        CHECK(in_use(f.ctx) == after_10);
    }

    TEST_CASE("fields of two blocking popups taking turns are told apart: the one never focused loses nothing") {
        frames f;
        std::string a = "a";
        std::string b = "b";
        int lost_b = 0;
        int turn = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nk_spacer(ctx); }
            const bool is_b = turn % 2 != 0;
            if (nk_popup_begin(ctx, NK_POPUP_STATIC, is_b ? "B" : "A", 0, nk_rect(0, 0, 200, 100)) != 0) {
                nk_layout_row_dynamic(ctx, 30, 1);
                const nkx::edit_result r = nkx::edit(ctx, {.focus = !is_b}, is_b ? b : a); // (A's asks)
                lost_b += is_b && r.focus_lost ? 1 : 0;
                nk_popup_close(ctx);
                nk_popup_end(ctx);
            }
        };
        for (int i = 0; i < 20; ++i) {
            f.run(no_input, body);
            ++turn;
        }
        CHECK(lost_b == 0);
    }

    TEST_CASE("a tooltip asked for while a blocking popup is open leaves the popup's fields their records: a loss in "
              "the next frame is told") {
        // Nuklear's tooltip, failing as the popup is open, sets the parent's popup type all the same
        frames f;
        std::string c = "c";
        nkx::edit_result rc;
        int lost = 0;
        bool focus = true;
        bool unfocus = false;
        bool tip = false;
        const auto body = [&](nkx::context_ref ctx) {
            nk_layout_row_dynamic(ctx, 30, 1);
            nk_label(ctx, "x", NK_TEXT_LEFT);
            if (nk_popup_begin(ctx, NK_POPUP_STATIC, "X", 0, nk_rect(10, 40, 200, 150)) != 0) {
                nk_layout_row_dynamic(ctx, 30, 1);
                if (unfocus) {
                    nk_edit_unfocus(ctx);
                }
                rc = nkx::edit(ctx, {.focus = focus}, c);
                lost += rc.focus_lost ? 1 : 0;
                nk_popup_end(ctx);
            }
            if (tip) {
                nk_layout_row_dynamic(ctx, 30, 1);
                nk_tooltip(ctx, "tip");
            }
        };
        f.run(no_input, body);
        focus = false;
        f.run(no_input, body);
        REQUIRE(rc.focused);
        tip = true;
        f.run(no_input, body);
        REQUIRE(rc.focused);
        lost = 0;
        unfocus = true;
        f.run(no_input, body);
        CHECK_FALSE(rc.focused);
        CHECK(lost == 1);
    }

    TEST_CASE("a field in a combo or a contextual menu and the window's own field with its identity are told apart") {
        // The window's first combo has the identity 0 in it, and a contextual menu has no name in it: its parent's
        // popup name is another popup's
        for (const bool contextual : {false, true}) {
            CAPTURE(contextual);
            frames f;
            std::string a = "a";
            std::string c = "c";
            nkx::edit_result ra;
            nkx::edit_result rc;
            struct nk_rect trigger{};
            int lost_a = 0;
            int lost_c = 0;
            bool open = false;
            bool focus_a = false;
            bool drop_a = false;
            const auto body = [&](nkx::context_ref ctx) {
                if (drop_a) {
                    nk_edit_unfocus(ctx);
                }
                nkx_row(ctx, 30, 1) {
                    ra = nkx::edit(ctx, {.focus = focus_a}, a);
                    lost_a += ra.focus_lost ? 1 : 0;
                }
                nk_layout_row_dynamic(ctx, 30, 1);
                trigger = nkx::next_widget_bounds(ctx);
                open = contextual ? nk_contextual_begin(ctx, 0, nk_vec2(200, 200), trigger) != 0
                                  : nk_combo_begin_label(ctx, "pick", nk_vec2(200, 200)) != 0;
                if (!contextual && !open) {
                    return;
                }
                if (contextual && !open) {
                    nk_spacer(ctx);
                    return;
                }
                nk_layout_row_dynamic(ctx, 30, 1);
                rc = nkx::edit(ctx, c);
                lost_c += rc.focus_lost ? 1 : 0;
                if (contextual) {
                    nk_contextual_end(ctx);
                } else {
                    nk_combo_end(ctx);
                }
            };
            f.run(no_input, body);
            f.run(no_input, body);
            const auto open_popup = [&] {
                if (contextual) {
                    const int x = static_cast<int>(trigger.x + 10);
                    const int y = static_cast<int>(trigger.y + trigger.h / 2);
                    f.run([=](nk_context* x_) {
                        nk_input_motion(x_, x, y);
                        nk_input_button(x_, NK_BUTTON_RIGHT, x, y, nk_true);
                    }, body);
                    f.run([=](nk_context* x_) { nk_input_button(x_, NK_BUTTON_RIGHT, x, y, nk_false); }, body);
                } else {
                    click_on(f, nk_rect(trigger.x, trigger.y, 20, trigger.h), body);
                }
                REQUIRE(open);
            };
            // The popup's field has the keyboard: the window's, which never had it, loses nothing
            open_popup();
            click_on(f, rc.bounds, body);
            REQUIRE(rc.focused);
            REQUIRE_FALSE(ra.focused);
            lost_a = 0;
            lost_c = 0;
            for (int i = 0; i < 4; ++i) {
                f.run([](nk_context* x_) { nk_input_char(x_, 'q'); }, body);
            }
            CHECK(open);
            CHECK(rc.focused);
            CHECK(c == "cqqqq");
            CHECK(lost_c == 0);
            CHECK(lost_a == 0);
            // The popup closed and opened again, the window's field has the keyboard, the popup's, which never had
            // it, loses nothing; the window's field, let go, loses it
            click_on(f, nk_rect(0, 0, 4, 4), body); // (a click outside closes it)
            REQUIRE_FALSE(open);
            focus_a = true; // (while the popup opens: a click outside a field takes it the keyboard)
            open_popup();
            f.run(no_input, body);
            focus_a = false;
            REQUIRE(ra.focused);
            lost_a = 0;
            lost_c = 0;
            for (int i = 0; i < 4; ++i) {
                f.run(no_input, body);
            }
            CHECK(open);
            CHECK(ra.focused);
            CHECK(lost_c == 0);
            CHECK(lost_a == 0);
            drop_a = true;
            f.run(no_input, body);
            CHECK_FALSE(ra.focused);
            CHECK(lost_a == 1);
        }
    }

    TEST_CASE("a property typed into takes the keys: no field takes them (Nuklear marks the window's field state "
              "active naming none)") {
        frames f;
        std::string a = "a";
        int value = 5;
        nkx::edit_result ra;
        struct nk_rect at{};
        int lost = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                ra = nkx::edit(ctx, a);
                lost += ra.focus_lost ? 1 : 0;
            }
            nkx_row(ctx, 30, 1) { at = nkx::property(ctx, "#v", value, 0, 1000, 1).bounds; }
        };
        f.run(no_input, body);
        for (const bool field_first : {false, true}) {
            CAPTURE(field_first);
            a = "a";
            value = 5;
            lost = 0;
            if (field_first) {
                click_on(f, ra.bounds, body);
                REQUIRE(ra.focused);
            }
            // A click on the value types into it (it ends a padding before the right arrow, a font height wide)
            const struct nk_style_property& style = f.ctx.style.property;
            const float right = at.x + at.w - (f.font.height + style.padding.x);
            click_on(f, nk_rect(right - style.padding.x - 3.0f, at.y, 2.0f, at.h), body);
            f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
            CHECK_FALSE(ra.focused);
            f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_true); }, body);
            f.run([](nk_context* c) { nk_input_key(c, NK_KEY_ENTER, nk_false); }, body);
            f.run(no_input, body);
            CHECK(a == "a");
            CHECK(value == 59);
            CHECK(lost == (field_first ? 1 : 0));
        }
    }

    TEST_CASE("a click on a field ends a property being typed into and gives the field the keys: the field placed "
              "before the property or after it") {
        // Ending, nk_property marks the window's text field state inactive, whosever: a field placed before it,
        // which took the keys in the frame, kept them only to the property's call
        for (const bool field_before : {true, false}) {
            CAPTURE(field_before);
            frames f;
            std::string a = "a";
            int value = 5;
            nkx::edit_result ra;
            struct nk_rect at{};
            int lost = 0;
            const auto field = [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) {
                    ra = nkx::edit(ctx, a);
                    lost += ra.focus_lost ? 1 : 0;
                }
            };
            const auto body = [&](nkx::context_ref ctx) {
                if (field_before) {
                    field(ctx);
                }
                nkx_row(ctx, 30, 1) { at = nkx::property(ctx, "#v", value, 0, 1000, 1).bounds; }
                if (!field_before) {
                    field(ctx);
                }
            };
            f.run(no_input, body);
            const struct nk_style_property& style = f.ctx.style.property;
            const float right = at.x + at.w - (f.font.height + style.padding.x);
            click_on(f, nk_rect(right - style.padding.x - 3.0f, at.y, 2.0f, at.h), body);
            f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
            REQUIRE_FALSE(ra.focused);
            click_on(f, ra.bounds, body);
            CHECK(ra.focused);
            CHECK(value == 59); // (the property's text, taken as it ended)
            f.run([](nk_context* c) { nk_input_char(c, 'x'); }, body);
            CHECK(ra.focused);
            CHECK(value == 59);
            CHECK(a.find('x') != std::string::npos);
            CHECK(lost == 0);
        }
    }

    TEST_CASE("a field that asks for the keyboard ends a property being typed into, its text committed: the field "
              "alone takes the keys then, placed before the property or after it") {
        for (const bool field_before : {true, false}) {
            CAPTURE(field_before);
            frames f;
            std::string a = "a";
            int value = 5;
            nkx::edit_result ra;
            struct nk_rect at{};
            bool focus = false;
            const auto field = [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) { ra = nkx::edit(ctx, {.focus = focus}, a); }
            };
            const auto body = [&](nkx::context_ref ctx) {
                if (field_before) {
                    field(ctx);
                }
                nkx_row(ctx, 30, 1) { at = nkx::property(ctx, "#v", value, 0, 1000, 1).bounds; }
                if (!field_before) {
                    field(ctx);
                }
            };
            const auto typing = [&f] { return f.ctx.begin->property.active != 0; };
            f.run(no_input, body);
            const struct nk_style_property& style = f.ctx.style.property;
            const float right = at.x + at.w - (f.font.height + style.padding.x);
            click_on(f, nk_rect(right - style.padding.x - 3.0f, at.y, 2.0f, at.h), body);
            f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
            REQUIRE(typing());
            REQUIRE(value == 5);
            focus = true;
            f.run(no_input, body);
            focus = false;
            CHECK(ra.focused);
            f.run([](nk_context* c) { nk_input_char(c, '8'); }, body);
            f.run(no_input, body);
            CHECK_FALSE(typing());
            CHECK(value == 59);
            CHECK(ra.focused);
            CHECK(a.find('8') != std::string::npos);
        }
    }

    TEST_CASE("a raw Nuklear property typed into stays typed into: the field Nuklear wakes for it doesn't end it") {
        // nk_property marks the window's field state active naming none: the window's first field wakes, and takes
        // the keys too (Nuklear's, with its raw calls; nkx::property names none). Neither clicked nor asked to, the
        // field doesn't end the property
        frames f;
        std::string a = "a";
        int value = 5;
        struct nk_rect at{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void) nkx::edit(ctx, a); }
            nk_layout_row_dynamic(ctx, 30, 1);
            at = nk_widget_bounds(ctx);
            nk_property_int(ctx, "#v", 0, &value, 1000, 1, 1);
        };
        f.run(no_input, body);
        const struct nk_style_property& style = f.ctx.style.property;
        const float right = at.x + at.w - (f.font.height + style.padding.x);
        click_on(f, nk_rect(right - style.padding.x - 3.0f, at.y, 2.0f, at.h), body);
        f.run([](nk_context* c) { nk_input_char(c, '9'); }, body);
        f.run(no_input, body);
        f.run(no_input, body);
        CHECK(f.ctx.begin->property.active != 0);
        CHECK(value == 5);
    }

    TEST_CASE("a field not placed for a frame forgets it had the keyboard: the field placed later in its place tells "
              "no loss") {
        frames f;
        std::string a = "a";
        std::string d = "d";
        nkx::edit_result ra;
        nkx::edit_result rd;
        int shown = 0; // 0: a, 1: none, 2: d
        const auto body = [&](nkx::context_ref ctx) {
            // (a group every frame: its scroll offset keeps the window's table, where the field's record is, alive
            // while the field isn't placed)
            nkx_row(ctx, 30, 1) {
                if (nk_group_begin(ctx, "kept", NK_WINDOW_NO_SCROLLBAR) != 0) {
                    nk_group_end(ctx);
                }
            }
            nkx_row(ctx, 30, 1) {
                if (shown == 0) {
                    ra = nkx::edit(ctx, a);
                } else if (shown == 2) {
                    rd = nkx::edit(ctx, d);
                } else {
                    nk_spacer(ctx);
                }
            }
        };
        f.run(no_input, body);
        click_on(f, ra.bounds, body);
        REQUIRE(ra.focused);
        shown = 1;
        f.run(no_input, body);
        shown = 2;
        f.run(no_input, body);
        CHECK_FALSE(rd.focused);
        CHECK_FALSE(rd.focus_lost);
    }
}
