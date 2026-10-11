/**
 * @file test_edit.cc
 * @brief Unit tests for nkx::edit (std::string and nkx::text_editor), password fields and the unmasking logic
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>
#include <nuklearpp/edit.hh>

#include "widget_frames.hh"

#include <array>
#include <cstring>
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
            return nkx::edit(ctx, {.filter = [](const nk_text_edit*, nk_rune c) -> nk_bool { return c != ' '; }}, text);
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
