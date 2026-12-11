/**
 * @file test_edit.cc
 * @brief Unit tests for nkx::edit (std::string and nkx::text_editor), password fields and the unmasking logic
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/style.hh>

#include "widget_frames.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <span>
#include <string>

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
        // append at the end: cursor at 2 before
        CHECK(unmask("ab", "**c", state{true, 2, 2, 2}, state{true, 3, 3, 3}) == "abc");
        // insert in the middle, and a typed '*' is kept
        CHECK(unmask("ab", "*x**", state{true, 1, 1, 1}, state{true, 3, 3, 3}) == "ax*b");
        // backspace in the middle: cursor 2 -> 1
        CHECK(unmask("abc", "**", state{true, 2, 2, 2}, state{true, 1, 1, 1}) == "ac");
        // delete key: cursor stays at 0
        CHECK(unmask("abc", "**", state{true, 0, 0, 0}, state{true, 0, 0, 0}) == "bc");
        // replace a selection [1, 3) with "z"
        CHECK(unmask("abcd", "*z*", state{true, 3, 1, 3}, state{true, 2, 2, 2}) == "azd");
        // multi-byte characters
        CHECK(unmask("\xC3\xA9t\xC3\xA9", "**\xE2\x82\xAC*", state{true, 2, 2, 2}, state{true, 3, 3, 3}) ==
              "\xC3\xA9t\xE2\x82\xAC\xC3\xA9");
        // an insertion away from the cursor can't be explained: dropped
        CHECK_FALSE(unmask("ab", "x**", state{true, 2, 2, 2}, state{true, 1, 1, 1}).has_value());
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

    TEST_CASE("a paste replaces the selection; Nuklear records the deletion and the insertion as two undo steps") {
        nkx::text_editor editor{"abcdef"};
        nk_text_edit& ed = editor.native();
        ed.select_start = 1;
        ed.select_end = 3; // "bc"
        CHECK(editor.paste("\xE2\x82\xACx")); // "€x"
        CHECK(editor.text() == "a\xE2\x82\xACxdef");
        CHECK(ed.cursor == 3);
        editor.undo();
        CHECK(editor.text() == "adef");
        editor.undo();
        CHECK(editor.text() == "abcdef");
        editor.redo();
        editor.redo();
        CHECK(editor.text() == "a\xE2\x82\xACxdef");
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

    TEST_CASE("a text_editor field: a selection the application's undo left past the text is cut to it; a copy "
              "takes the text there is") {
        g_copied.clear();
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("abc");
        REQUIRE(editor.paste("SECRET"));
        t.key(NK_KEY_TEXT_SELECT_ALL);
        editor.undo();                         // an Edit > Undo item: the text is "abc" again
        t.key(NK_KEY_COPY);
        CHECK(g_copied == "abc");
    }

    TEST_CASE("a text_editor field: an undo and a copy in one frame: the undo ends the selection, and no undone text "
              "is copied") {
        g_copied.clear();
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("ab");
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
        REQUIRE(editor.text().size() < 4);    // the undo took typing back
        CHECK(g_copied.empty());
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

    TEST_CASE("a text_editor field: the field's undo of the text under a selection ends the selection, and the "
              "field draws") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("ab");
        t.type("cd");
        shift_key(t, NK_KEY_LEFT);             // "d" selected
        t.key(NK_KEY_TEXT_UNDO);               // takes "d" back: the selection would run past the text (Nuklear asserted)
        const nk_text_edit& ed = editor.native();
        CHECK(editor.text() == "abc");
        CHECK(ed.select_start == ed.select_end);
        CHECK(ed.cursor <= ed.string.len);
        t.key(NK_KEY_TEXT_REDO);               // and a redo
        CHECK(editor.text() == "abcd");
        CHECK(ed.select_start == ed.select_end);
        t.frame(no_input);
    }

    TEST_CASE("a text_editor field: a redo of the text under a selection ends the selection, and the field draws") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("ab");
        t.type("cd");
        t.key(NK_KEY_BACKSPACE);
        t.key(NK_KEY_TEXT_UNDO);               // "abcd" again
        shift_key(t, NK_KEY_LEFT);             // "d" selected
        t.key(NK_KEY_TEXT_REDO);               // the Backspace again: the selection would run past the text
        const nk_text_edit& ed = editor.native();
        CHECK(editor.text() == "abc");
        CHECK(ed.select_start == ed.select_end);
        t.frame(no_input);
    }

    TEST_CASE("a text_editor field: an undo and typing in one frame leave a history that matches the text") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.type("hello");
        t.key(NK_KEY_BACKSPACE);
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.key(NK_KEY_RIGHT);
        shift_key(t, NK_KEY_TEXT_END);         // "ll" selected, the cursor at the end
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true); // the Backspace undone, then 'x' at the end
            nk_input_char(c, 'x');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false); });
        REQUIRE(editor.text() == "hellox");
        editor.undo();
        CHECK(editor.text() == "hello");
        editor.undo();
        CHECK(editor.text() == "hell");
        for (int i = 0; i < 4; ++i) {
            editor.undo();                     // (a history that did not match the text asserted here)
        }
        CHECK(editor.text().empty());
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

    TEST_CASE("a text_editor field: typing before the end is recorded with a full history (its oldest step goes), "
              "and every step undoes") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT + 1; ++i) {
            t.type("x");                       // at the end: Nuklear's steps, the history full at the last
        }
        t.key(NK_KEY_TEXT_START);
        t.type("y");                           // before the end: the field's step
        const std::string typed = std::string(editor.text());
        REQUIRE(typed.size() == NK_TEXTEDIT_UNDOSTATECOUNT + 2);
        REQUIRE(typed.front() == 'y');
        editor.undo();
        CHECK(editor.text() == typed.substr(1));
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT - 1; ++i) {
            editor.undo();                     // (a duplicate step asserted here)
        }
        CHECK(editor.text().size() == 2u);     // the two oldest steps went
    }

    TEST_CASE("a text_editor field with a full history: a deletion and typing before the end in one frame leave "
              "Nuklear's step on top, not a step of the field's") {
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT + 1; ++i) {
            t.type("x");                       // the history full
        }
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.key(NK_KEY_RIGHT);
        const std::size_t length = editor.text().size();
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_true); // Nuklear's step (its oldest goes; the count stays)
            nk_input_char(c, 'y');
            nk_input_char(c, 'z');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_BACKSPACE, nk_false); });
        REQUIRE(editor.text().size() == length + 1);
        editor.undo();                         // the Backspace's step: the deleted 'x' comes back
        CHECK(editor.text().size() == length + 2);
    }

    TEST_CASE("a text_editor field with a full history of equal steps: a deletion and typing in one frame leave "
              "Nuklear's step on top, though the history's bytes come out the same") {
        nkx::text_editor editor{"ab" + std::string(150, ' ') + "cd"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_RIGHT);
        t.key(NK_KEY_RIGHT);
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT + 5; ++i) {
            t.key(NK_KEY_DEL);                 // a full history of equal steps: a space deleted at 2
        }
        t.key(NK_KEY_RIGHT);
        const std::size_t length = editor.text().size();
        t.frame([](nk_context* c) {
            nk_input_key(c, NK_KEY_BACKSPACE, nk_true); // a space deleted at 2 again: an equal step
            nk_input_char(c, 'X');
            nk_input_char(c, 'Y');
        });
        t.frame([](nk_context* c) { nk_input_key(c, NK_KEY_BACKSPACE, nk_false); });
        REQUIRE(editor.text().size() == length + 1);
        editor.undo();                         // the Backspace's step: the space comes back
        CHECK(editor.text().size() == length + 2);
    }

    TEST_CASE("an edit_box text_editor: Enter or Tab alone before the end is a step of its own") {
        nkx::text_editor editor{"abcd"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("e");                           // Nuklear's step
        t.key(NK_KEY_TEXT_START);
        t.key(NK_KEY_ENTER);
        REQUIRE(editor.text() == "\nabcde");
        t.key(NK_KEY_TAB);
        REQUIRE(editor.text() == "\n    abcde");
        editor.undo();
        CHECK(editor.text() == "\nabcde");
        editor.undo();
        CHECK(editor.text() == "abcde");
        editor.undo();
        CHECK(editor.text() == "abcd");        // (not "abce": Nuklear's step still on the 'e')
    }

    TEST_CASE("a text_editor field: Ctrl+Y with nothing to redo leaves typing before the end recorded") {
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

    TEST_CASE("a text_editor field: a caret move and typing in one frame go unrecorded, never a step at the old "
              "caret") {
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
        editor.undo();                         // nothing to undo (a step at 2 would delete the 'b')
        CHECK(editor.text() == "aXbcd");
    }

    TEST_CASE("a text_editor field: the field's step drops the redo steps, as a new step does") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("d");
        t.key(NK_KEY_TEXT_UNDO);               // "abc"; the 'd' could be redone
        REQUIRE(editor.text() == "abc");
        t.key(NK_KEY_TEXT_START);
        t.type("x");
        REQUIRE(editor.text() == "xabc");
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

    TEST_CASE("a text_editor field: typing before the end after an undo and a redo is a step") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("d");
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);               // the 'd' back; no redo pending, its characters still counted
        REQUIRE(editor.text() == "abcd");
        REQUIRE(editor.native().undo.redo_point == NK_TEXTEDIT_UNDOSTATECOUNT);
        REQUIRE(editor.native().undo.redo_char_point < NK_TEXTEDIT_UNDOCHARCOUNT);
        t.key(NK_KEY_TEXT_START);
        t.type("x");
        REQUIRE(editor.text() == "xabcd");
        editor.undo();
        CHECK(editor.text() == "abcd");        // (not "xabd")
    }

    TEST_CASE("a text_editor field: a frame that inserts nothing before the end leaves the history as it was") {
        nkx::text_editor editor{"abc"};
        auto t = make_typing([&editor](nkx::context_ref ctx) {
            return nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter,
                                   .filter = nk_filter_decimal}, editor);
        });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.type("1");
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);               // (its characters still counted: the history isn't Nuklear's first)
        REQUIRE(editor.text() == "abc1");
        REQUIRE(editor.native().undo.redo_char_point < NK_TEXTEDIT_UNDOCHARCOUNT);
        t.key(NK_KEY_TEXT_START);
        nk_text_undo_state before;
        std::memcpy(&before, &editor.native().undo, sizeof before); // (bytes, padding too: compared as bytes)
        CHECK(t.key(NK_KEY_ENTER).committed);  // commits, inserts nothing
        CHECK(std::memcmp(&before, &editor.native().undo, sizeof before) == 0);
        t.type("x");                           // the filter refuses it
        REQUIRE(editor.text() == "abc1");
        CHECK(std::memcmp(&before, &editor.native().undo, sizeof before) == 0);
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a text_editor field: the field's step in a full history drops the oldest with the characters it "
              "kept") {
        nkx::text_editor editor{"0123456789"};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        t.key(NK_KEY_BACKSPACE);               // the oldest step keeps the '9'
        t.key(NK_KEY_BACKSPACE);               // the next the '8'
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT - 2; ++i) {
            t.type("x");
        }
        const nk_text_undo_state& u = editor.native().undo;
        REQUIRE(u.undo_point == NK_TEXTEDIT_UNDOSTATECOUNT);
        REQUIRE(u.undo_char_point == 2);
        t.key(NK_KEY_TEXT_START);
        t.type("y");                           // the field's step: the '9' step goes
        CHECK(u.undo_char_point == 1);
        CHECK(u.undo_rec[0].char_storage == 0);
        CHECK(u.undo_char[0] == '8');
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT; ++i) {
            editor.undo();
        }
        CHECK(editor.text() == "012345678");
    }

    TEST_CASE("a text_editor: undone pastes past the history's character room are redone whole, in order") {
        nkx::text_editor editor;
        editor.paste(std::string(400, 'a'));
        editor.paste(std::string(400, 'b'));
        editor.paste(std::string(400, 'c'));
        editor.undo();
        editor.undo();                         // (its 400 characters don't fit: the oldest redo step goes)
        editor.undo();
        CHECK(editor.text().empty());
        editor.redo();
        editor.redo();
        CHECK(editor.text() == std::string(400, 'a') + std::string(400, 'b'));
        editor.redo();                         // (the step that went: nothing)
        CHECK(editor.text() == std::string(400, 'a') + std::string(400, 'b'));
    }

    TEST_CASE("a text_editor: an undo that needs the room of the only redo step takes that room and undoes") {
        nkx::text_editor editor;
        editor.paste(std::string(600, 'a'));
        editor.paste(std::string(600, 'b'));
        editor.undo();
        REQUIRE(editor.text() == std::string(600, 'a'));
        editor.undo();                         // (the 'b' redo step goes to make room)
        CHECK(editor.text().empty());
        editor.redo();
        CHECK(editor.text() == std::string(600, 'a'));
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z past the history's character room, then Ctrl+Y, gives back the typing") {
        nkx::text_editor editor{std::string(950, '-')};
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_DEL);                     // a step keeping 950 characters
        std::string typed;
        for (int i = 0; i < 60; ++i) {
            typed += static_cast<char>('a' + i % 26);
            t.type(typed.substr(typed.size() - 1).c_str());
        }
        REQUIRE(editor.text() == typed);
        for (int i = 0; i < 61; ++i) {
            t.key(NK_KEY_TEXT_UNDO);
        }
        CHECK(editor.text() == std::string(950, '-'));
        for (int i = 0; i < 61; ++i) {
            t.key(NK_KEY_TEXT_REDO);
        }
        // Room for 49 redo steps besides the deletion's 950 characters: the first 49 typed come back
        CHECK(editor.text() == typed.substr(0, 49));
    }

    TEST_CASE("a text_editor: undo, redo and undo again of a long paste undoes it (Nuklear's redo kept its room)") {
        nkx::text_editor editor;
        editor.paste(std::string(500, 'a'));
        editor.undo();
        editor.redo();
        editor.undo();
        CHECK(editor.text().empty());
        editor.paste(std::string(400, 'b'));
        for (int i = 0; i < 4; ++i) {
            editor.undo();
            CHECK(editor.text().empty());
            editor.redo();
            CHECK(editor.text() == std::string(400, 'b'));
        }
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z, Ctrl+Y and Ctrl+Z of a long paste undo it") {
        nkx::text_editor editor;
        editor.paste(std::string(500, 'a'));
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);
        REQUIRE(editor.text() == std::string(500, 'a'));
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(editor.text().empty());
    }

    TEST_CASE("a text_editor with a full history: undo, redo and undo of a long paste keep every step") {
        nkx::text_editor editor;
        std::string text;
        for (int i = 0; i < NK_TEXTEDIT_UNDOSTATECOUNT - 1; ++i) {
            text += static_cast<char>('a' + i % 26);
            editor.paste(text.substr(text.size() - 1));
        }
        editor.paste(std::string(500, '-'));
        editor.undo();
        editor.redo();
        editor.undo();
        REQUIRE(editor.text() == text);
        editor.undo();                         // the last one-character paste
        CHECK(editor.text() == text.substr(0, text.size() - 1));
        editor.native().select_start = 0;
        editor.native().select_end = 1;
        CHECK(editor.cut());                   // (a step keeping a character: it was written before the editor)
        editor.undo();
        CHECK(editor.text() == text.substr(0, text.size() - 1));
    }

    TEST_CASE("a text_editor: a redone deletion stays undoable when redoing used the room") {
        std::string base;
        for (int i = 0; i < 1200; ++i) {
            base += static_cast<char>('0' + i % 10);
        }
        nkx::text_editor editor{base};
        nk_text_edit& ed = editor.native();
        ed.select_start = 0;
        ed.select_end = 464;
        REQUIRE(editor.cut());                 // keeps 464 characters
        ed.cursor = 700;
        editor.paste(std::string(388, 'P'));
        ed.select_start = 0;
        ed.select_end = 317;
        REQUIRE(editor.cut());                 // keeps 317
        const std::string edited(editor.text());
        editor.undo();
        editor.undo();                         // the paste's 388 characters kept for its redo
        editor.redo();
        editor.redo();                         // the cut again: its 317 characters kept for its undo
        REQUIRE(editor.text() == edited);
        editor.undo();
        editor.undo();
        editor.undo();
        CHECK(editor.text() == base);
    }

    TEST_CASE("an edit_box text_editor: by keys, a redone deletion stays undoable when redoing used the room") {
        std::string base;
        for (int i = 0; i < 1200; ++i) {
            base += static_cast<char>('0' + i % 10);
        }
        nkx::text_editor editor{base};
        nk_text_edit& ed = editor.native();
        ed.select_start = 0;
        ed.select_end = 464;
        REQUIRE(editor.cut());
        ed.cursor = 700;
        editor.paste(std::string(388, 'P'));
        ed.select_start = 0;
        ed.select_end = 317;
        REQUIRE(editor.cut());
        const std::string edited(editor.text());
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_REDO);
        t.key(NK_KEY_TEXT_REDO);               // (Nuklear's redo, short of the room the first one kept, kept nothing)
        REQUIRE(editor.text() == edited);
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_TEXT_UNDO);
        CHECK(editor.text() == base);
    }

    TEST_CASE("a text_editor: an insertion too long to redo takes the changes undone before it along") {
        nkx::text_editor editor;
        editor.paste(std::string(1000, 'a'));
        editor.paste("bcde");
        editor.undo();
        editor.undo();                         // the 1000 characters can't be kept for a redo
        REQUIRE(editor.text().empty());
        editor.redo();
        editor.redo();                         // ("bcde" would go at 1000, in an empty text)
        CHECK(editor.text().empty());
        editor.undo();
        CHECK(editor.text().empty());
    }

    TEST_CASE("a text_editor: a replacement whose redo can't be kept leaves no redo (a partial one deleted a character)") {
        std::string base;
        for (int i = 0; i < 1100; ++i) {
            base += static_cast<char>('0' + i % 10);
        }
        nkx::text_editor editor{base};
        nk_text_edit& ed = editor.native();
        ed.select_start = 0;
        ed.select_end = 998;
        REQUIRE(editor.cut());                 // keeps 998 characters
        ed.cursor = 5;
        ed.mode = NK_TEXT_EDIT_MODE_REPLACE;
        nk_textedit_text(&ed, "Z", 1);         // keeps the character it replaced: the room is full
        REQUIRE(editor.text() == base.substr(998, 5) + "Z" + base.substr(998 + 6));
        editor.undo();                         // (no room to keep the 'Z' for a redo)
        const std::string undone(editor.text());
        CHECK(undone == base.substr(998));
        editor.redo();
        CHECK(editor.text() == undone);
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Y after an undo that can't be redone does nothing, and Ctrl+Z goes on") {
        nkx::text_editor editor;
        editor.paste("ab");
        editor.paste(std::string(1000, 'x'));  // (too long to keep for a redo)
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == "ab");
        CHECK_FALSE(t.key(NK_KEY_TEXT_REDO).changed);
        CHECK(editor.text() == "ab");
        CHECK(t.key(NK_KEY_TEXT_UNDO).changed); // (an empty step from the partial redo took this one)
        CHECK(editor.text().empty());
    }

    TEST_CASE("an edit_box text_editor: Ctrl+Z in the frame of a click outside the field keeps the redo steps") {
        nkx::text_editor editor{std::string(300, '-')};
        nk_text_edit& ed = editor.native();
        ed.select_start = 0;
        ed.select_end = 300;
        REQUIRE(editor.cut());                 // keeps 300 characters
        editor.paste(std::string(600, 'P'));   // its undo keeps 600 for its redo
        editor.paste(std::string(50, 'b'));
        editor.paste(std::string(60, 'c'));
        const std::string full(editor.text());
        editor.undo();
        editor.undo();                         // two redo steps keeping 110: the next undo would drop one
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        const int x = static_cast<int>(t.bounds.x + 4);
        const int y = static_cast<int>(t.bounds.y + t.bounds.h + 20); // (in the window, below the field)
        t.frame([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
        });
        t.frame([=](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false);
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
        });
        REQUIRE(editor.text() == std::string(600, 'P'));
        editor.redo();
        editor.redo();
        CHECK(editor.text() == full);
    }

    TEST_CASE("a single-line text_editor field: Ctrl+Z of a paste that can't be redone brings the caret into view") {
        nkx::text_editor editor{"tail"};
        nk_text_edit& ed = editor.native();
        ed.cursor = 0;
        editor.paste(std::string(1000, 'P'));  // (too long to keep for a redo)
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.click();
        t.key(NK_KEY_TEXT_END);
        REQUIRE(ed.scrollbar.x > 0);
        const nkx::edit_result undone = t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == "tail");
        CHECK(ed.cursor == 0);
        CHECK(ed.scrollbar.x == 0);            // Nuklear's own undo: the view follows the cursor
        CHECK(undone.caret.has_value());
        CHECK_FALSE(t.key(NK_KEY_TEXT_REDO).changed);
    }

    TEST_CASE("an edit_box text_editor: an undo that can't be redone, with Ctrl+Y or Delete in the same frame") {
        nkx::text_editor editor;
        editor.paste("ab");
        editor.paste(std::string(1000, 'x'));  // (too long to keep for a redo)
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        SUBCASE("Ctrl+Y: nothing to redo, and the next Ctrl+Z goes on") {
            t.frame([](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
                nk_input_key(c, NK_KEY_TEXT_REDO, nk_true);
            });
            t.frame([](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
                nk_input_key(c, NK_KEY_TEXT_REDO, nk_false);
            });
            CHECK(editor.text() == "ab");
            CHECK(t.key(NK_KEY_TEXT_UNDO).changed); // (no empty step left by a redo of a partial one)
            CHECK(editor.text() == "");
        }
        SUBCASE("Delete: after the undo, at its cursor") {
            editor.native().cursor = 1;
            t.frame([](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
                nk_input_key(c, NK_KEY_DEL, nk_true);
            });
            CHECK(editor.text() == "ab");      // (the undo's cursor: after "ab", where Delete deletes nothing)
            editor.undo();
            CHECK(editor.text() == "");
        }
        SUBCASE("Backspace: after the undo, at its cursor") {
            editor.native().cursor = 1;
            t.frame([](nk_context* c) {
                nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
                nk_input_key(c, NK_KEY_BACKSPACE, nk_true);
            });
            CHECK(editor.text() == "a");       // (the undo's cursor: after "ab")
            editor.undo();
            CHECK(editor.text() == "ab");
            editor.undo();
            CHECK(editor.text() == "");
        }
    }

    TEST_CASE("an edit_box text_editor: an undo with exactly the last free character for its redo can't be redone") {
        const std::string base(1100, 'q');
        nkx::text_editor editor{base};
        nk_text_edit& ed = editor.native();
        ed.select_start = 0;
        ed.select_end = 998;
        REQUIRE(editor.cut());                 // keeps 998 characters
        ed.cursor = 3;
        ed.select_start = ed.select_end = 3;
        REQUIRE(editor.paste("x"));            // its redo would need the 999th
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, {.flags = nkx::edit_box}, editor); });
        t.click();
        t.key(NK_KEY_TEXT_UNDO);
        REQUIRE(editor.text() == std::string(102, 'q'));
        CHECK_FALSE(t.key(NK_KEY_TEXT_REDO).changed);
        CHECK(t.key(NK_KEY_TEXT_UNDO).changed); // the cut's undo, no empty step before it
        CHECK(editor.text() == base);
    }

    namespace {
        /// A history whose next undo (of the 600 'P's) drops the "c" redo step to make room; returns the full text
        std::string crowded_redo(nkx::text_editor& editor) {
            nk_text_edit& ed = editor.native();
            editor.set_text(std::string(300, '-'));
            ed.select_start = 0;
            ed.select_end = 300;
            REQUIRE(editor.cut());             // keeps 300 characters
            editor.paste(std::string(600, 'P')); // its undo keeps 600 for its redo
            editor.paste(std::string(50, 'b'));
            editor.paste(std::string(60, 'c'));
            std::string full(editor.text());
            editor.undo();
            editor.undo();
            return full;
        }
    }

    TEST_CASE("a text_editor field that gets no keys in the frame of Ctrl+Z keeps its history") {
        nkx::text_editor editor;
        const std::string full = crowded_redo(editor);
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
        ed.select_start = 5;
        ed.select_end = 9;
        f.run([=](nk_context* c) {
            if (click) {
                nk_input_motion(c, 20, 300);
                nk_input_button(c, NK_BUTTON_LEFT, 20, 300, nk_true);
            }
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_true);
        }, body);
        CHECK(ed.select_start == 5);           // (nor is the selection ended for an undo)
        CHECK(ed.select_end == 9);
        f.run([=](nk_context* c) {
            if (click) {
                nk_input_button(c, NK_BUTTON_LEFT, 20, 300, nk_false);
            }
            nk_input_key(c, NK_KEY_TEXT_UNDO, nk_false);
        }, body);
        REQUIRE(editor.text() == std::string(600, 'P'));
        editor.redo();
        editor.redo();
        CHECK(editor.text() == full);
    }

    TEST_CASE("a text_editor field first on a grid's next line: Ctrl+Z with a click on its edge, or just past it") {
        // (a group a quarter of the window wide: the line's offset has a fraction, which nk_widget_bounds would
        // take into the field's width)
        nkx::text_editor editor;
        const std::string full = crowded_redo(editor);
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
        ed.select_start = 5;
        ed.select_end = 9;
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
            REQUIRE(editor.text().empty());    // (the undo made room by dropping the "c" step's redo)
            editor.redo();
            REQUIRE(editor.text() == std::string(600, 'P'));
            editor.redo();
            CHECK(editor.text() == full.substr(0, 650));
        } else {
            CHECK(ed.select_start == 5);
            CHECK(ed.select_end == 9);
            REQUIRE(editor.text() == std::string(600, 'P'));
            editor.redo();
            editor.redo();
            CHECK(editor.text() == full);
        }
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
            together(t, NK_KEY_BACKSPACE);     // (Nuklear's undo of the Backspace cut the cursor: its drawing asserted)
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
        CHECK(t.key(NK_KEY_TEXT_UNDO).changed); // (Nuklear's undo cut the cursor to a short: its drawing asserted)
        CHECK(undo_seen);
        CHECK(editor.text().size() == 40000);
        CHECK(editor.native().cursor == 40000);
        t.type("y");
        CHECK(editor.text().size() == 40001);
        CHECK(editor.text().back() == 'y');
        t.key(NK_KEY_TEXT_REDO);
        CHECK(editor.text().size() == 40001);  // (typing dropped the redo step)
    }

    TEST_CASE("a text_editor field: Ctrl+Z with nothing to undo leaves typing before the end recorded") {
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
            nkx::detail::settle_text_edit(ctx.native(), ed, NK_EDIT_NO_CURSOR | NK_EDIT_SELECTABLE, true);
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

    TEST_CASE("a text_editor field: after the field's own undo of a selected text nothing is selected; Ctrl+A and a "
              "copy take the text there is") {
        g_copied.clear();
        nkx::text_editor editor;
        auto t = make_typing([&editor](nkx::context_ref ctx) { return nkx::edit(ctx, editor); });
        t.f.ctx.clip.copy = copy_glyphs;
        t.click();
        t.type("ab");
        t.type("cd");
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_TEXT_UNDO);
        t.key(NK_KEY_COPY);
        CHECK(g_copied.empty());
        t.key(NK_KEY_TEXT_SELECT_ALL);
        t.key(NK_KEY_COPY);
        CHECK(g_copied == editor.text());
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

    TEST_CASE("text_editor: a paste of more glyphs than an undo record holds drops the history") {
        nkx::text_editor editor{"ab"};
        CHECK(editor.paste("c"));
        const std::string many(40000, 'x');
        CHECK(editor.paste(many));
        CHECK(editor.text().size() == 3 + many.size());
        CHECK(editor.native().undo.undo_point == 0);
        editor.undo(); // nothing to undo: the text stays
        CHECK(editor.text().size() == 3 + many.size());
        editor.redo();
        CHECK(editor.text().size() == 3 + many.size());
    }

    TEST_CASE("glyph_bytes: a glyph count in bytes, decoded as Nuklear decodes its strings") {
        CHECK(nkx::detail::glyph_bytes("\xC3\xA9\xA9" "b", 1) == 2); // "é", then a byte that starts nothing
        CHECK(nkx::detail::glyph_bytes("\xC3\xA9\xA9" "b", 2) == 3);
        CHECK(nkx::detail::glyph_bytes("\xE2\x82" "B", 1) == 2); // a '€' cut short by 'B' is a glyph
        // A selection that ends the text: nothing after it is read
        const std::array<char, 4> euro_a{'\xE2', '\x82', '\xAC', 'a'};
        CHECK(nkx::detail::glyph_bytes(euro_a.data(), 2) == 4);
    }

    TEST_CASE("text_editor: typing before the end is undone; the history survives the field losing and regaining "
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
