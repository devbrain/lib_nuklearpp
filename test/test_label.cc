/**
 * @file test_label.cc
 * @brief Unit tests for nkx::label, nkx::label_wrap, nkx::fixed and text formatting
 */

#include <doctest/doctest.h>
#include <nuklearpp/label.hh>
#include <nuklearpp/image.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/rule.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

#include <cstdint>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {
    nk_user_font make_font() {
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
        float y;
        float w;
        struct nk_color color;
    };

    // Runs one frame with one 408x600 window, calls `body` inside it and returns the text that was drawn
    template<typename Body>
    std::vector<drawn_text> draw(Body&& body) {
        nk_user_font font = make_font();
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        if (nk_begin(&ctx, "Labels", nk_rect(0, 0, 408, 600), 0)) {
            body(nkx::context_ref(&ctx));
        }
        nk_end(&ctx);

        std::vector<drawn_text> result;
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &ctx) {
            if (cmd->type == NK_COMMAND_TEXT) {
                const auto* t = reinterpret_cast<const struct nk_command_text*>(cmd);
                result.push_back({std::string(t->string, static_cast<std::size_t>(t->length)),
                                  static_cast<float>(t->x), static_cast<float>(t->y), static_cast<float>(t->w),
                                  t->foreground});
            }
        }
        nk_free(&ctx);
        return result;
    }

    bool same_color(struct nk_color a, struct nk_color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    // Leaves the stream in hex, as a careless operator<< might
    struct leaky {
        int value;
    };

    std::ostream& operator<<(std::ostream& os, const leaky& l) {
        return os << std::hex << l.value;
    }

    struct my_color {
        std::uint8_t r, g, b, a;
    };
}

namespace label_test {
    enum class mode { a, b };
    inline std::ostream& operator<<(std::ostream& os, mode m) { return os << (m == mode::a ? "A" : "B"); }
}

TEST_SUITE("nuklearpp_label") {

    // =========================================================================
    // Formatting
    // =========================================================================

    TEST_CASE("format_text joins without separators") {
        CHECK(nkx::detail::format_text("Volume: ", 40.0f) == "Volume: 40");
        CHECK(nkx::detail::format_text(40, "%") == "40%"); // shorter than the previous text: no leftover
        CHECK(nkx::detail::format_text("x=", 3, ", ok=", true) == "x=3, ok=true");
        CHECK(nkx::detail::format_text(std::string("a"), std::string_view("b"), 'c') == "abc");
        CHECK(nkx::detail::format_text("maybe ", std::optional<int>{}) == "maybe nullopt");
        CHECK(nkx::detail::format_text("id ", failsafe::detail::hex(255)) == "id 0xff");
        CHECK(nkx::detail::format_text().empty());
    }

    TEST_CASE("a text argument is its characters among others as alone: a null C string is no text in both") {
        const char* none = nullptr;
        CHECK(nkx::detail::to_text(none).empty());
        CHECK(nkx::detail::format_text("a", none, "b") == "ab");
        const char buffer[8] = {'h', 'i', '\0', 'x'};
        CHECK(nkx::detail::to_text(buffer) == "hi");
        CHECK(nkx::detail::format_text("[", buffer, "]") == "[hi]");
    }

    TEST_CASE("nullptr is no text: format_text prints it as failsafe does, and no text type takes it") {
        static_assert(!nkx::detail::text_like<std::nullptr_t>);
        CHECK(nkx::detail::format_text("p=", nullptr) == "p=nullptr");
    }

    TEST_CASE("byte-sized integers are numbers, char stays a character") {
        const unsigned char u = 200;
        const signed char s = -5;
        const struct nk_color c = nk_rgba(10, 20, 30, 255);
        CHECK(nkx::detail::format_text(u, " ", s, " ", 'A') == "200 -5 A");
        CHECK(nkx::detail::format_text("r=", c.r, " a=", c.a) == "r=10 a=255");
    }

    TEST_CASE("an enum prints through the application's operator<<; an unscoped one without it as its number") {
        enum plain { zero, one };
        CHECK(nkx::detail::format_text("n=", one) == "n=1");
        CHECK(nkx::detail::format_text(label_test::mode::a, label_test::mode::b) == "AB");
    }

    TEST_CASE("custom string types print their characters") {
        const char raw[] = {'h', 'i', '!'};
        const std::span<const char> span(raw, 2);
        CHECK(nkx::detail::format_text("[", span, "]") == "[hi]");
    }

    TEST_CASE("fixed") {
        CHECK(nkx::detail::format_text(nkx::fixed(40.0f, 1)) == "40.0");
        CHECK(nkx::detail::format_text(nkx::fixed(3.14159)) == "3.14");
        CHECK(nkx::detail::format_text(nkx::fixed(2, 0)) == "2");
        CHECK(nkx::detail::format_text(nkx::fixed(2.5, -1)) == "2");
        CHECK(nkx::detail::format_text(1234567.0f) == "1.23457e+06"); // why fixed exists
        CHECK(nkx::detail::format_text(nkx::fixed(1234567.0f, 0)) == "1234567");
        // the stream is restored for the next argument
        CHECK(nkx::detail::format_text(nkx::fixed(1.0, 3), " ", 0.1f) == "1.000 0.1");
    }

    TEST_CASE("each format starts from the default number format") {
        CHECK(nkx::detail::format_text(leaky{255}) == "ff");
        CHECK(nkx::detail::format_text(255) == "255");
    }

    TEST_CASE("a single string is used without copying") {
        const std::string s = "hello";
        CHECK(nkx::detail::to_text(s).data() == s.data());
        CHECK(nkx::detail::to_text(s) == "hello");
        CHECK(nkx::detail::to_text("n=", 1) == "n=1");
    }

    // =========================================================================
    // Alignment
    // =========================================================================

    TEST_CASE("alignment fills a missing axis with left / middle") {
        using nkx::align;
        CHECK(nkx::detail::resolve_align({}) == static_cast<nk_flags>(NK_TEXT_LEFT));
        CHECK(nkx::detail::resolve_align(align::right) == static_cast<nk_flags>(NK_TEXT_RIGHT));
        CHECK(nkx::detail::resolve_align(align::center) == static_cast<nk_flags>(NK_TEXT_CENTERED));
        CHECK(nkx::detail::resolve_align(align::top) == static_cast<nk_flags>(NK_TEXT_ALIGN_LEFT | NK_TEXT_ALIGN_TOP));
        CHECK(nkx::detail::resolve_align(align::center | align::bottom) ==
              static_cast<nk_flags>(NK_TEXT_ALIGN_CENTERED | NK_TEXT_ALIGN_BOTTOM));

        CHECK(nkx::detail::align_valid(align::right | align::top));
        CHECK_FALSE(nkx::detail::align_valid(align::left | align::right));
        CHECK_FALSE(nkx::detail::align_valid(align::top | align::bottom));
    }

    // =========================================================================
    // nkx::label
    // =========================================================================

    TEST_CASE("label draws its text in the next cell") {
        const auto texts = draw([](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                nkx::label(ctx, "Volume: ", 40);
                nkx::label(ctx, "second");
            }
        });
        REQUIRE(texts.size() == 2);
        CHECK(texts[0].text == "Volume: 40");
        CHECK(texts[1].text == "second");
        CHECK(texts[1].x > 200.0f); // the second column
    }

    TEST_CASE("label colors: the style's by default, or the given one") {
        struct nk_color style_color{};
        const auto texts = draw([&style_color](nkx::context_ref ctx) {
            style_color = ctx.native()->style.text.color;
            nkx_row(ctx, 30, 3) {
                nkx::label(ctx, "default");
                nkx::label(ctx, {.color = nk_rgb(255, 200, 90)}, "nk_color");
                nkx::label(ctx, {.color = my_color{1, 2, 3, 255}}, "any color type");
            }
        });
        REQUIRE(texts.size() == 3);
        CHECK(same_color(texts[0].color, style_color));
        CHECK(same_color(texts[1].color, nk_rgb(255, 200, 90)));
        CHECK(same_color(texts[2].color, nk_rgba(1, 2, 3, 255)));
    }

    TEST_CASE("label alignment") {
        const auto texts = draw([](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) { nkx::label(ctx, "left"); }
            nkx_row(ctx, 60, 1) { nkx::label(ctx, {.align = nkx::align::right}, "right"); }
            const nkx::label_options centered{.align = nkx::align::center};
            nkx_row(ctx, 60, 1) { nkx::label(ctx, centered, "center"); } // a named options variable
            nkx_row(ctx, 60, 2) {
                nkx::label(ctx, "middle");                       // the default vertical alignment
                nkx::label(ctx, {.align = nkx::align::top}, "top");
            }
        });
        REQUIRE(texts.size() == 5);
        CHECK(texts[1].x > texts[0].x + 100.0f);
        CHECK(texts[2].x > texts[0].x + 50.0f);
        CHECK(texts[2].x < texts[1].x);
        CHECK(texts[3].y > texts[4].y + 10.0f); // same row: middle sits lower than top
    }

    TEST_CASE("text wider than the cell is cut to one line") {
        const std::string longer(100, 'x');
        const auto texts = draw([&longer](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nkx::label(ctx, longer); }
        });
        REQUIRE(texts.size() == 1);
        CHECK(texts[0].text.size() < longer.size());
        CHECK(texts[0].text.size() > 40u);
    }

    TEST_CASE("an empty label still takes its cell") {
        float second_x = 0.0f;
        const auto texts = draw([&second_x](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                nkx::label(ctx, "");
                second_x = nkx::next_widget_bounds(ctx).x;
                nkx::label(ctx, "after");
            }
        });
        REQUIRE(texts.size() == 1);
        CHECK(texts[0].text == "after");
        CHECK(second_x > 200.0f);
    }

    // =========================================================================
    // nkx::label_wrap
    // =========================================================================

    TEST_CASE("label_wrap breaks at spaces into lines that fit the cell") {
        const auto texts = draw([](nkx::context_ref ctx) {
            nkx_row(ctx, 200, 1) {
                nkx::label_wrap(ctx, {.color = nk_rgb(10, 200, 10)},
                               "one two three four five six seven eight nine ten eleven twelve thirteen fourteen ",
                               "fifteen sixteen seventeen eighteen nineteen twenty");
            }
        });
        REQUIRE(texts.size() > 1);
        std::string joined;
        for (const auto& t : texts) {
            CHECK(t.w <= 408.0f);
            CHECK(same_color(t.color, nk_rgb(10, 200, 10)));
            joined += t.text;
        }
        CHECK(joined.find("one two") == 0);
        CHECK(joined.find("twenty") != std::string::npos);
    }

    TEST_CASE("label_wrap drops the lines that don't fit the cell's height") {
        const std::string text = "one two three four five six seven eight nine ten eleven twelve thirteen fourteen "
                                 "fifteen sixteen seventeen eighteen nineteen twenty";
        const auto tall = draw([&text](nkx::context_ref ctx) {
            nkx_row(ctx, 200, 1) { nkx::label_wrap(ctx, text); }
        });
        const auto short_row = draw([&text](nkx::context_ref ctx) {
            nkx_row(ctx, 20, 1) { nkx::label_wrap(ctx, text); }
        });
        CHECK(short_row.size() < tall.size());
    }

    TEST_CASE("a scoped enum the application prints is text; one it doesn't is a compile error (§25 review)") {
        const auto texts = draw([](nkx::context_ref ctx) {
            nk_layout_row_dynamic(ctx, 30, 1);
            nkx::label(ctx, "Mode: ", label_test::mode::b);
        });
        REQUIRE(texts.size() == 1);
        CHECK(texts[0].text == "Mode: B");
    }

    TEST_CASE("labels, images and rules see the mouse as other widgets do: not in a disabled scope, not through a "
              "window over them (§31.11)") {
        nk_user_font font = make_font();
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        for (const int kind : {0, 1, 2}) {
            CAPTURE(kind);
            for (const int where : {0, 1, 2}) { // plain, disabled, covered
                CAPTURE(where);
                nkx::display_result r{};
                for (int frame = 0; frame < 3; ++frame) {
                    nk_input_begin(&ctx);
                    nk_input_motion(&ctx, 40, 50);
                    nk_input_end(&ctx);
                    if (nk_begin(&ctx, "Back", nk_rect(0, 0, 300, 200), 0)) {
                        nkx::context_ref c(&ctx);
                        nk_layout_row_dynamic(&ctx, 30, 1); // (the first row: under the mouse)
                        nk_layout_row_dynamic(&ctx, 30, 1);
                        const auto show = [&] {
                            switch (kind) {
                                case 0: r = nkx::label(c, "text"); break;
                                case 1: r = nkx::image(c, nk_image_id(1)); break;
                                default: r = nkx::rule(c); break;
                            }
                        };
                        if (where == 1) {
                            nkx_disabled(c) { show(); }
                        } else {
                            show();
                        }
                    }
                    nk_end(&ctx);
                    if (where == 2) {
                        (void)nk_begin(&ctx, "Front", nk_rect(0, 0, 300, 200), 0);
                        nk_end(&ctx);
                    }
                    nk_clear(&ctx);
                }
                REQUIRE(r.bounds.h > 0);
                CHECK(r.hovered == (where == 0));
                nk_free(&ctx);
                nk_init_default(&ctx, &font);
            }
        }
        nk_free(&ctx);
    }
}
