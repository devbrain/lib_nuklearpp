/**
 * @file test_callback_failure.cc
 * @brief An allocation failing in a callback Nuklear calls (the SDL clipboard's copy and paste): the nkx call whose
 * field did it throws std::bad_alloc once Nuklear's call has returned, the text as it was.
 *
 * Its own executable: it replaces the global operator new with one that fails blocks of one size while armed.
 */

#include <doctest/doctest.h>
#include <nuklearpp/backend/sdlpp_input.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/window.hh>

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <string>
#include <utility>

#include <sdlpp/core/core.hh>
#include <sdlpp/system/clipboard.hh>

#include "widget_frames.hh"

using namespace test_support;

namespace {
    /// While not 0, operator new throws std::bad_alloc for blocks of this many bytes
    std::atomic<std::size_t> g_failing_size{0};

    /// Fails allocations of @p size bytes while it lives
    class failing_allocations {
        public:
            explicit failing_allocations(std::size_t size) noexcept { g_failing_size = size; }
            ~failing_allocations() { g_failing_size = 0; }
            failing_allocations(const failing_allocations&) = delete;
            failing_allocations& operator=(const failing_allocations&) = delete;
    };

    /// The clipboard's text: 776 bytes, so a copy of it takes a block of 777, which nothing else in a frame takes
    constexpr std::size_t k_text_size = 776;
    constexpr std::size_t k_block = k_text_size + 1;
}

void* operator new(std::size_t size) {
    if (size != 0 && size == g_failing_size.load(std::memory_order_relaxed)) {
        throw std::bad_alloc();
    }
    if (void* p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }

void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {
    /// A press and a release of @p key, a frame each, with @p body placing the widgets
    template<typename Body>
    void press(frames& f, nk_keys key, Body&& body) {
        f.run([key](nk_context* c) { nk_input_key(c, key, nk_true); }, body);
        f.run([key](nk_context* c) { nk_input_key(c, key, nk_false); }, body);
    }

}

TEST_SUITE("nuklearpp_callback_failure") {
    TEST_CASE("a paste whose allocation fails: a std::string field throws std::bad_alloc after Nuklear's call, its text "
              "as it was; the next paste goes in") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        std::string text = "abc";
        bool focus = true;
        int thrown = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                try {
                    (void) nkx::edit(ctx, {.flags = nkx::edit_field, .focus = std::exchange(focus, false)}, text);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        REQUIRE(sdlpp::clipboard::set_text(std::string(k_text_size, 'x')).has_value());
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_PASTE, body);
        }
        CHECK(thrown == 1);
        CHECK(text == "abc");
        press(f, NK_KEY_PASTE, body);
        CHECK(thrown == 1);
        CHECK(text.size() == 3 + k_text_size);
    }

    TEST_CASE("a copy whose allocation fails: the field throws std::bad_alloc after Nuklear's call; the clipboard keeps "
              "what it had") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        // Two lines: Nuklear draws each (which the frames copy), and the copy takes both, k_text_size bytes
        const std::string first = "first\n";
        std::string text = first + std::string(k_text_size - first.size(), 'y');
        bool focus = true;
        int thrown = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) {
                try {
                    (void) nkx::edit(ctx, {.flags = nkx::edit_box, .focus = std::exchange(focus, false)}, text);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        REQUIRE(sdlpp::clipboard::set_text("before").has_value());
        press(f, NK_KEY_TEXT_SELECT_ALL, body);
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_COPY, body);
        }
        CHECK(thrown == 1);
        CHECK(sdlpp::clipboard::get_text() == "before");
        CHECK(text.size() == k_text_size);
        press(f, NK_KEY_COPY, body);
        CHECK(thrown == 1);
        CHECK(sdlpp::clipboard::get_text() == text);
    }

    TEST_CASE("a cut whose copy fails: the field throws std::bad_alloc after Nuklear's call and keeps its text; the "
              "clipboard keeps what it had") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        const std::string first = "first\n";      // (two lines: see the copy's test)
        const std::string original = first + std::string(k_text_size - first.size(), 'y');
        std::string text = original;
        bool focus = true;
        int thrown = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) {
                try {
                    (void) nkx::edit(ctx, {.flags = nkx::edit_box, .focus = std::exchange(focus, false)}, text);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        REQUIRE(sdlpp::clipboard::set_text("before").has_value());
        press(f, NK_KEY_TEXT_SELECT_ALL, body);
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_CUT, body);
        }
        CHECK(thrown == 1);
        CHECK(sdlpp::clipboard::get_text() == "before");
        CHECK(text == original);
        press(f, NK_KEY_CUT, body);               // (the selection as it was)
        CHECK(thrown == 1);
        CHECK(sdlpp::clipboard::get_text() == original);
        CHECK(text.empty());
    }

    TEST_CASE("a cut whose copy fails in a text_editor field: it throws once, keeping its text and its history, and "
              "records nothing; the next frame throws nothing") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        // The cut text is k_text_size bytes: copying it, and recording it, take a block of k_block
        const std::string first = "first\n";
        nkx::text_editor editor{first + std::string(k_text_size - first.size(), 'y') + "\n"};
        REQUIRE(editor.paste("z"));
        const std::string before(editor.text());
        bool focus = true;
        int thrown = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) {
                try {
                    (void) nkx::edit(ctx, {.flags = nkx::edit_box, .focus = std::exchange(focus, false)}, editor);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        f.run(no_input, body);
        editor.native().select_start = 0;
        editor.native().select_end = static_cast<int>(k_text_size);
        REQUIRE(sdlpp::clipboard::set_text("before").has_value());
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_CUT, body);
        }
        CHECK(thrown == 1);
        CHECK(sdlpp::clipboard::get_text() == "before");
        CHECK(editor.text() == before);
        f.run(no_input, body);
        CHECK(thrown == 1);                       // (nothing kept from the failed frame)
        REQUIRE(editor.can_undo());
        editor.undo();                            // the paste, as it was the last step
        CHECK(editor.text() == before.substr(0, before.size() - 1));
        CHECK_FALSE(editor.can_undo());
    }

    TEST_CASE("a paste whose allocation fails: a text_editor field throws std::bad_alloc after Nuklear's call, its text "
              "and history as they were") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        nkx::text_editor editor{"abc"};
        editor.paste("d");
        bool focus = true;
        int thrown = 0;
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                try {
                    (void) nkx::edit(ctx, {.flags = nkx::edit_field, .focus = std::exchange(focus, false)}, editor);
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        REQUIRE(sdlpp::clipboard::set_text(std::string(k_text_size, 'x')).has_value());
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_PASTE, body);
        }
        CHECK(thrown == 1);
        CHECK(editor.text() == "abcd");
        press(f, NK_KEY_PASTE, body);
        CHECK(thrown == 1);
        CHECK(editor.text().size() == 4 + k_text_size);
        editor.undo();
        CHECK(editor.text() == "abcd");
        editor.undo();
        CHECK(editor.text() == "abc");
    }

    TEST_CASE("a paste whose allocation fails in a property's text: nkx::property throws std::bad_alloc after "
              "Nuklear's call, the value as it was") {
        const sdlpp::init sdl(sdlpp::init_flags::video); // (the clipboard is the video subsystem's)
        frames f;
        nkx::sdlpp::use_sdl_clipboard(&f.ctx);
        int value = 5;
        int thrown = 0;
        struct nk_rect bounds{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                try {
                    bounds = nkx::property(ctx, "#v", value, 0, 1000000, 1).bounds;
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        // A click on the value types into it: it ends a padding before the right arrow, a font height wide
        const struct nk_style_property& style = f.ctx.style.property;
        const float right = bounds.x + bounds.w - (f.font.height + style.padding.x);
        const int x = static_cast<int>(right - style.padding.x - 2.0f);
        const int y = static_cast<int>(bounds.y + bounds.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        REQUIRE(sdlpp::clipboard::set_text(std::string(k_text_size, '7')).has_value());
        {
            const failing_allocations failing(k_block);
            press(f, NK_KEY_PASTE, body);
        }
        CHECK(thrown == 1);
        CHECK(value == 5);
        REQUIRE(sdlpp::clipboard::set_text("12").has_value());
        press(f, NK_KEY_TEXT_SELECT_ALL, body);
        press(f, NK_KEY_PASTE, body);
        press(f, NK_KEY_ENTER, body);
        CHECK(thrown == 1);
        CHECK(value == 12);
    }

    TEST_CASE("a cut whose copy fails in a property's text: nkx::property throws, the frame changing nothing: the text "
              "stays, and Enter in the same frame commits nothing") {
        frames f;
        f.ctx.clip.copy = [](nk_handle, const char*, int) {
            try {
                throw std::bad_alloc();
            } catch (...) {
                nkx::detail::keep_callback_failure();
            }
        };
        int value = 12345;
        int thrown = 0;
        struct nk_rect bounds{};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) {
                try {
                    bounds = nkx::property(ctx, "#v", value, 0, 1000000, 1).bounds;
                } catch (const std::bad_alloc&) {
                    ++thrown;
                }
            }
        };
        f.run(no_input, body);
        // A click on the value types into it (see above)
        const struct nk_style_property& style = f.ctx.style.property;
        const float right = bounds.x + bounds.w - (f.font.height + style.padding.x);
        const int x = static_cast<int>(right - style.padding.x - 2.0f);
        const int y = static_cast<int>(bounds.y + bounds.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        press(f, NK_KEY_TEXT_SELECT_ALL, body);
        // The cut and Enter in one frame
        f.run([](nk_context* c) {
            nk_input_key(c, NK_KEY_CUT, nk_true);
            nk_input_key(c, NK_KEY_ENTER, nk_true);
        }, body);
        f.run([](nk_context* c) {
            nk_input_key(c, NK_KEY_CUT, nk_false);
            nk_input_key(c, NK_KEY_ENTER, nk_false);
        }, body);
        CHECK(thrown == 1);
        CHECK(value == 12345);
        // The cut alone, then Enter: the text, still typed into, is the value's
        press(f, NK_KEY_CUT, body);
        CHECK(thrown == 2);
        press(f, NK_KEY_ENTER, body);
        CHECK(thrown == 2);
        CHECK(value == 12345);
        // (still the field it was: a digit typed replaces nothing selected, and goes in)
        press(f, NK_KEY_TEXT_SELECT_ALL, body);
    }
}
