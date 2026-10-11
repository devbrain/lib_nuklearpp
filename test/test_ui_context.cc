/**
 * @file test_ui_context.cc
 * @brief Unit tests for the toolkit's context: frames, the state store and its lifetimes, the theme
 */

#include <doctest/doctest.h>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>

#include "widget_frames.hh"

namespace {
    /// A context with a toolkit context; each run() is one whole frame (input, the toolkit frame, nk_clear)
    struct ui_frames {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        std::unique_ptr<nkx::ui::context> ui;

        ui_frames() {
            nk_init_default(&ctx, &font);
            ui = std::make_unique<nkx::ui::context>(nkx::context_ref(&ctx));
        }
        ~ui_frames() {
            ui.reset();
            nk_free(&ctx);
        }
        ui_frames(const ui_frames&) = delete;
        ui_frames& operator=(const ui_frames&) = delete;

        template<typename Body>
        void run(Body&& body) {
            nk_input_begin(&ctx);
            nk_input_end(&ctx);
            nkx_ui_frame(*ui) {
                body(*ui);
            }
            nk_clear(&ctx);
        }
    };

    const struct nk_rect bounds = nk_rect(0, 0, 200, 200);
    constexpr auto flags = nkx::window_flags::no_scrollbar;
}

TEST_SUITE("ui::context") {
    TEST_CASE("frames: begin and end around the windows; core macros take the toolkit context") {
        ui_frames f;
        CHECK_FALSE(f.ui->in_frame());
        bool inside = false;
        f.run([&](nkx::ui::context& ui) {
            inside = ui.in_frame();
            nkx_window(ui, "A", bounds, flags) {
                nkx_row(ui, 20, 1) { nkx::label(ui, "core, through the toolkit context"); }
            }
        });
        CHECK(inside);
        CHECK_FALSE(f.ui->in_frame());
        CHECK(f.ui->frame_number() == 1);
    }

    TEST_CASE("window lifetime: kept while the window lives, even when not asked for; dropped with the window") {
        ui_frames f;
        f.run([](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) { ui.state<int>("tab") = 3; }
            nkx_window(ui, "B", bounds, flags) { ui.state<int>("tab") = 7; }
        });
        // Two frames with the windows but without their state (a hidden tab page, a collapsed section)
        for (int i = 0; i < 2; ++i) {
            f.run([](nkx::ui::context& ui) {
                nkx_window(ui, "A", bounds, flags) {}
                nkx_window(ui, "B", bounds, flags) {}
            });
        }
        int a = 0, b = 0;
        f.run([&](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) { a = ui.state<int>("tab"); }
            nkx_window(ui, "B", bounds, flags) { b = ui.state<int>("tab"); } // same name, another window
        });
        CHECK(a == 3);
        CHECK(b == 7);

        // A isn't begun: Nuklear frees it at that frame's nk_clear, and the next frame sweeps its state
        f.run([](nkx::ui::context& ui) { nkx_window(ui, "B", bounds, flags) {} });
        f.run([](nkx::ui::context& ui) { nkx_window(ui, "B", bounds, flags) {} });
        CHECK(f.ui->state_count() == 1);
        f.run([&](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) { a = ui.state<int>("tab"); } // fresh
        });
        CHECK(a == 0);
    }

    TEST_CASE("frame lifetime: dropped at the first frame it isn't asked for") {
        ui_frames f;
        f.run([](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) {
                ui.state<int>(nkx::id{42}, nkx::ui::lifetime::frame) = 5;
                ui.state<int>("kept") = 1;
            }
        });
        int row = 0;
        f.run([&](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) { row = ui.state<int>(nkx::id{42}, nkx::ui::lifetime::frame); }
        });
        CHECK(row == 5); // asked for every frame: kept
        f.run([](nkx::ui::context& ui) { nkx_window(ui, "A", bounds, flags) {} });
        CHECK(f.ui->state_count() == 1); // only "kept"
    }

    TEST_CASE("pinned state outlives windows until forgotten") {
        ui_frames f;
        f.run([](nkx::ui::context& ui) {
            nkx_window(ui, "Open", bounds, flags) { ui.keep<std::string>("last directory") = "/home"; }
        });
        f.run([](nkx::ui::context&) {});
        f.run([](nkx::ui::context&) {}); // the dialog's window is long gone
        std::string dir;
        f.run([&](nkx::ui::context& ui) {
            nkx_window(ui, "Save", bounds, flags) { dir = ui.keep<std::string>("last directory"); }
        });
        CHECK(dir == "/home");
        f.ui->forget("last directory");
        CHECK(f.ui->state_count() == 0);
    }

    TEST_CASE("a Nuklear popup's state belongs to its window") {
        ui_frames f;
        f.run([](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) {
                if (nk_popup_begin(ui.native(), NK_POPUP_STATIC, "p", 0, nk_rect(10, 10, 100, 100))) {
                    ui.state<int>("in popup") = 9;
                    nk_popup_end(ui.native());
                }
            }
        });
        int v = 0;
        f.run([&](nkx::ui::context& ui) {
            nkx_window(ui, "A", bounds, flags) { v = ui.state<int>("in popup"); }
        });
        CHECK(v == 9);
    }

    TEST_CASE("theme: derived from the current style; overrides on top, scoped ones undone") {
        ui_frames f;
        const struct nk_style_button& item = f.ctx.style.contextual_button;
        nkx::ui::resolved_theme t = f.ui->current_theme();
        CHECK(nk_color_u32(t.menu_text) == nk_color_u32(item.text_normal));
        CHECK(nk_color_u32(t.menu_highlight_text) == nk_color_u32(item.text_hover));
        CHECK(nk_color_u32(t.disabled_text) == nk_color_u32(nk_rgb_factor(item.text_normal, item.disabled_factor)));
        CHECK(nk_color_u32(t.separator) == nk_color_u32(f.ctx.style.window.border_color));
        CHECK(t.menu_item_height == doctest::Approx(12.0f + item.padding.y * 2.0f));

        // Derived when asked: a style change shows at once
        f.ctx.style.window.border_color = nk_rgb(1, 2, 3);
        CHECK(nk_color_u32(f.ui->current_theme().separator) == nk_color_u32(nk_rgb(1, 2, 3)));

        f.ui->set_theme_overrides({.menu_highlight = nk_rgb(0, 0, 128)});
        f.run([](nkx::ui::context& ui) {
            nkx_ui_theme_override(ui, {.separator = nk_rgb(255, 0, 0), .menu_item_height = 18.0f}) {
                const nkx::ui::resolved_theme in = ui.current_theme();
                CHECK(nk_color_u32(in.separator) == nk_color_u32(nk_rgb(255, 0, 0)));
                CHECK(nk_color_u32(in.menu_highlight) == nk_color_u32(nk_rgb(0, 0, 128))); // the application's
                CHECK(in.menu_item_height == doctest::Approx(18.0f));
            }
            CHECK(nk_color_u32(ui.current_theme().separator) == nk_color_u32(nk_rgb(1, 2, 3)));
        });
    }
}

namespace {
    template<typename C>
    concept reaches_parts = requires(C& c) { c.building(); } || requires(C& c) { c.keys(); } ||
                            requires(C& c) { c.windows(); } || requires(C& c) { c.layer(); };
    template<typename S>
    concept shows_rows = requires(S& s) { s.rows; };
}

TEST_SUITE("ui::context") {
    TEST_CASE("the context's parts and the kept states' working members aren't public (§29.7)") {
        static_assert(!reaches_parts<nkx::ui::context>);
        static_assert(!shows_rows<nkx::ui::tree_state>);
        CHECK(true);
    }
}

TEST_SUITE("ui::context") {
    TEST_CASE("the theme's scroll bar slots come from the ones it used, and override alone (§29.6)") {
        nk_context ctx{};
        nk_user_font font = test_support::make_font();
        nk_init_default(&ctx, &font);
        const auto same = [](struct nk_color a, struct nk_color b) {
            return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
        };
        const nkx::ui::resolved_theme r = nkx::ui::resolve({}, nkx::context_ref(&ctx));
        CHECK(same(r.scrollbar_track, r.divider));
        CHECK(same(r.scrollbar_thumb, r.header_background));
        CHECK(same(r.scrollbar_arrow, r.header_text));
        const nkx::ui::resolved_theme o = nkx::ui::resolve({.scrollbar_thumb = nk_rgb(1, 2, 3)}, nkx::context_ref(&ctx));
        CHECK(same(o.scrollbar_thumb, nk_rgb(1, 2, 3)));
        CHECK(same(o.header_background, r.header_background)); // list headers stay
        nk_free(&ctx);
    }
}

TEST_SUITE("ui::context") {
    TEST_CASE("the theme from Nuklear's default style: highlights and the active caption stand out from what they sit "
              "on; inside a framed window the captions are the style's, not the frame's hidden header") {
        ui_frames f;
        const auto apart = [](struct nk_color a, struct nk_color b) {
            const auto d = [](int x, int y) { return std::abs(x - y); };
            return std::max({d(a.r, b.r), d(a.g, b.g), d(a.b, b.b)}) >= 24;
        };
        const nkx::ui::resolved_theme t = f.ui->current_theme();
        CHECK(apart(t.menu_highlight, t.menu_background));
        CHECK(apart(t.selection, f.ctx.style.window.fixed_background.data.color));
        CHECK(apart(t.caption_active, t.caption_inactive));
        nkx::ui::resolved_theme in{};
        f.run([&](nkx::ui::context& ui) {
            nkx_ui_window(ui, "F", {.title = "Frame"}) { in = ui.current_theme(); }
        });
        CHECK(in.caption_inactive.a == 255);
        CHECK(nk_color_u32(in.caption_inactive) == nk_color_u32(t.caption_inactive));
        CHECK(nk_color_u32(in.caption_active) == nk_color_u32(t.caption_active));
    }
}
