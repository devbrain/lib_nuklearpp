/**
 * @file test_image.cc
 * @brief Unit tests for nkx::image and images as icons of buttons, selectables, menus and dropdowns
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/image.hh>
#include <nuklearpp/menu.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/tree.hh>

#include "widget_frames.hh"

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    const struct nk_image k_icon = nk_image_id(42);

    template<typename... Args>
    concept button_callable = requires(nkx::context_ref ctx, const Args&... args) { nkx::button(ctx, args...); };
}

TEST_SUITE("nuklearpp_image") {

    TEST_CASE("an image is an icon wherever a symbol is") {
        static_assert(button_callable<struct nk_image>);
        static_assert(button_callable<struct nk_image, const char*>);
        static_assert(button_callable<const char*, int, struct nk_image>);
        CHECK(true);
    }

    TEST_CASE("nkx::image fills its cell, white by default or tinted") {
        frames f;
        struct nk_rect cell{};
        nkx::display_result plain;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 40, 2) {
                cell = nkx::next_widget_bounds(ctx);
                plain = nkx::image(ctx, k_icon);
                (void)nkx::image(ctx, {.tint = nk_rgba(255, 0, 0, 128)}, k_icon);
            }
        });
        REQUIRE(f.images.size() == 2);
        CHECK(f.images[0].id == 42);
        CHECK(f.images[0].bounds.x == doctest::Approx(cell.x));
        CHECK(f.images[0].bounds.w == doctest::Approx(cell.w));
        CHECK(f.images[0].tint.g == 255);
        CHECK(f.images[1].tint.g == 0);
        CHECK(f.images[1].tint.a == 128);
        CHECK(plain.bounds.w == doctest::Approx(cell.w));
    }

    TEST_CASE("image buttons: image only, image left or right of the text, and they click") {
        auto only = make_widget([](nkx::context_ref ctx) { return nkx::button(ctx, k_icon); });
        (void)only.idle();
        CHECK(only.f.images.size() == 1);
        CHECK(only.click().clicked);

        auto left = make_widget([](nkx::context_ref ctx) { return nkx::button(ctx, k_icon, "Open"); });
        (void)left.idle();
        REQUIRE(left.f.images.size() == 1);
        REQUIRE(left.f.texts.size() == 1);
        CHECK(left.f.images[0].bounds.x < left.f.texts[0].x);
        CHECK(left.click().clicked);

        auto right = make_widget([](nkx::context_ref ctx) { return nkx::button(ctx, "Next ", 2, k_icon); });
        (void)right.idle();
        REQUIRE(right.f.images.size() == 1);
        CHECK(right.f.texts[0].text == "Next 2");
        CHECK(right.f.images[0].bounds.x > right.f.texts[0].x);
    }

    TEST_CASE("image selectables put the image on its side and flip on click") {
        bool on = false;
        auto w = make_widget([&on](nkx::context_ref ctx) { return nkx::selectable(ctx, on, k_icon, "File"); });
        (void)w.idle();
        REQUIRE(w.f.images.size() == 1);
        CHECK(w.f.images[0].bounds.x < w.cell.x + w.cell.w / 2);
        CHECK(w.f.texts[0].x > w.cell.x + w.cell.w / 2); // right-aligned, clear of the image
        CHECK(w.click().changed);
        CHECK(on);
    }

    TEST_CASE("image menu items, menu headers and dropdown headers draw their image") {
        frames f;
        bool open = true;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 2) {
                nkx_menu(ctx, nkx::menu_id{"files"}, k_icon, {120, 200}) {}
                nkx_dropdown(ctx, {120, 200}, k_icon, "Pick") {}
            }
            nkx_popup(ctx, open, "Items", {20, 100, 200, 100}) {
                nkx_row(ctx, 25, 1) { (void)nkx::menu_item(ctx, k_icon, "Copy"); }
            }
        });
        CHECK(f.images.size() == 3);
        CHECK(f.drew("Pick"));
        CHECK(f.drew("Copy"));
    }

    TEST_CASE("a menu header can show an image next to its title") {
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 25, 2) {
                nkx_menu(ctx, k_icon, "Left", {120, 200}) {}
                nkx_menu(ctx, "Right", k_icon, {120, 200}) {}
            }
        });
        REQUIRE(f.images.size() == 2);
        CHECK(f.drew("Left"));
        CHECK(f.drew("Right"));
    }

    TEST_CASE("tree headers draw an image before the title, in all three tree kinds") {
        frames f;
        bool open = true;
        bool selected = false;
        bool tree_open = false;
        bool state_open = false;
        bool element_open = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_tree(ctx, nkx::tree_kind::tab, {.open = true}, k_icon, "Assets ", 3) { tree_open = true; }
            nkx_tree_state(ctx, nkx::tree_kind::node, open, k_icon, "src") { state_open = true; }
            nkx_tree_element(ctx, nkx::tree_kind::node, {.open = true}, selected, k_icon, "main.cc") { element_open = true; }
        });
        CHECK(f.images.size() == 3);
        CHECK(f.drew("Assets 3")); // the text after the image is joined as usual
        CHECK(f.drew("src"));
        CHECK(f.drew("main.cc"));
        CHECK(tree_open);
        CHECK(state_open);
        CHECK(element_open);
        for (const auto& img : f.images) {
            CHECK(img.id == 42);
        }
    }
}
