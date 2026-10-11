/**
 * @file test_ui_tree.cc
 * @brief Unit tests for the toolkit's tree view: expanding, selecting, activating, the keyboard
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>

#include <string>

#include <vector>

#include "nuklearpp/ui/internals.hh"
#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    void hit(nkx::ui::context& ui, K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
        ui.key_event(k, true, mods, ch);
        ui.key_event(k, false, mods, ch);
    }

    /// Assets: Textures (stone, wood), Sounds (rain); Readme
    struct assets {
        nkx::ui::tree_state state;
        bool textures_built = false;
        void operator()(nkx::ui::context& ui) {
            textures_built = false;
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "assets", state, {.height = 250, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "Textures", {.icon = {}, .leaf = false, .initially_expanded = true}) {
                        textures_built = true;
                        nkx_ui_tree_node(ui, "stone", {.leaf = true}) {}
                        nkx_ui_tree_node(ui, "wood", {.leaf = true}) {}
                    }
                    nkx_ui_tree_node(ui, "Sounds") {
                        nkx_ui_tree_node(ui, "rain", {.leaf = true}) {}
                    }
                    nkx_ui_tree_node(ui, "Readme", {.leaf = true}) {}
                }
            }
        }
    };

    const nkx::id textures = nkx::ui::tree_node_id({}, "Textures");
    const nkx::id sounds = nkx::ui::tree_node_id({}, "Sounds");
    const nkx::id stone = nkx::ui::tree_node_id(textures, "stone");
    const nkx::id rain = nkx::ui::tree_node_id(sounds, "rain");
}

TEST_SUITE("ui::tree") {
    TEST_CASE("initially expanded nodes build their children; a click on the expander toggles (the selection kept), on "
              "the row selects") {
        menu_frames f;
        assets a;
        f.run(move(0, 0), std::ref(a));
        CHECK(a.textures_built);
        CHECK(f.where("stone").has_value());
        CHECK_FALSE(f.where("rain").has_value());

        const auto snd = f.where("Sounds");
        REQUIRE(snd.has_value());
        f.run(press_at(*snd), std::ref(a)); // on the label: selects
        f.run(release_at(*snd), std::ref(a));
        CHECK(a.state.selected == sounds);
        CHECK_FALSE(a.state.is_expanded(sounds));
        const struct nk_vec2 expander{snd->x - 20, snd->y}; // one indent left of the label
        f.run(press_at(expander), std::ref(a));
        f.run(release_at(expander), std::ref(a));
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.is_expanded(sounds));
        CHECK(f.where("rain").has_value());
        // The expander of another node: toggled, the selection left where it is
        const auto tex = f.where("Textures");
        REQUIRE(tex.has_value());
        const struct nk_vec2 other{tex->x - 20, tex->y};
        const bool was = a.state.is_expanded(textures);
        f.run(press_at(other), std::ref(a));
        f.run(release_at(other), std::ref(a));
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.is_expanded(textures) != was);
        CHECK(a.state.selected == sounds);
    }

    TEST_CASE("a double click toggles and activates") {
        menu_frames f;
        assets a;
        f.run(move(0, 0), std::ref(a));
        const auto tex = f.where("Textures");
        REQUIRE(tex.has_value());
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(tex->x), static_cast<int>(tex->y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(tex->x), static_cast<int>(tex->y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(tex->x), static_cast<int>(tex->y), nk_true);
        }, std::ref(a));
        CHECK(a.state.activated == textures);
        CHECK_FALSE(a.state.is_expanded(textures));
        f.run(release_at(*tex), std::ref(a));
        CHECK(a.state.activated.empty()); // an event lasts one frame
    }

    TEST_CASE("keys: Down and Up move, Right expands then enters, Left collapses then goes to the parent, Enter activates") {
        menu_frames f;
        assets a;
        f.run(move(0, 0), std::ref(a));
        hit(*f.ui, K::tab); // the tree takes the focus
        f.run(move(0, 0), std::ref(a));
        hit(*f.ui, K::home);
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.selected == textures);
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.selected == stone);
        hit(*f.ui, K::left); // a leaf: to its parent
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.selected == textures);
        hit(*f.ui, K::left); // expanded: collapses
        f.run(move(0, 0), std::ref(a));
        CHECK_FALSE(a.state.is_expanded(textures));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.selected == sounds);
        hit(*f.ui, K::right); // expands
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.is_expanded(sounds));
        hit(*f.ui, K::right); // to the first child
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.selected == rain);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(a));
        CHECK(a.state.activated == rain);
    }

    TEST_CASE("the keyboard's selection scrolls into view") {
        menu_frames f;
        nkx::ui::tree_state state;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "long", state, {.height = 100, .row_height = 20}) {
                    for (int i = 0; i < 30; ++i) {
                        nkx_ui_tree_node(ui, "item " + std::to_string(i), {.leaf = true}) {}
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        hit(*f.ui, K::end);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("item 29").has_value());
        CHECK_FALSE(f.where("item 0").has_value());
    }

    TEST_CASE("a node built with an identity is it: the state's selection and activation are the caller's key (§24.4)") {
        menu_frames f;
        nkx::ui::tree_state state;
        const std::vector<std::string> files{"alpha", "beta", "gamma"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "files", state, {.height = 200, .row_height = 20}) {
                    for (std::size_t i = 0; i < files.size(); ++i) {
                        nkx_ui_tree_node(ui, files[i], {.leaf = true, .identity = 100 + i}) {}
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        const auto beta = f.where("beta");
        REQUIRE(beta.has_value());
        f.run(press_at(*beta), body);
        f.run(release_at(*beta), body);
        CHECK(state.selected == 101);
        const auto gamma = f.where("gamma");
        REQUIRE(gamma.has_value());
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(gamma->x), static_cast<int>(gamma->y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(gamma->x), static_cast<int>(gamma->y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(gamma->x), static_cast<int>(gamma->y), nk_true);
        }, body);
        CHECK(state.activated == 102);
        f.run(release_at(*gamma), body);
    }
}

TEST_SUITE("ui::tree") {
    TEST_CASE("a node keyed 0 is a node: selected, and its children's parent (§28.13)") {
        menu_frames f;
        nkx::ui::tree_state state;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "keyed", state, {.height = 200, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "zero", {.initially_expanded = true, .identity = 0}) {
                        nkx_ui_tree_node(ui, "child", {.leaf = true, .identity = 5}) {}
                    }
                    nkx_ui_tree_node(ui, "one", {.leaf = true, .identity = 1}) {}
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(state.selected.empty());
        const auto child = f.where("child");
        REQUIRE(child.has_value());
        f.run(press_at(*child), body);
        f.run(release_at(*child), body);
        REQUIRE(state.selected == nkx::id{5});
        hit(*f.ui, K::left); // to its parent, the node keyed 0
        f.run(move(0, 0), body);
        CHECK(state.selected == nkx::id{0});
        CHECK_FALSE(state.selected.empty());
        hit(*f.ui, K::left); // collapses it
        f.run(move(0, 0), body);
        hit(*f.ui, K::left); // at the top: stays
        f.run(move(0, 0), body);
        CHECK(state.selected == nkx::id{0});
        const auto one = f.where("one");
        REQUIRE(one.has_value());
        f.run(press_at(*one), body);
        f.run(release_at(*one), body);
        hit(*f.ui, K::left); // at the top too: not to the node keyed 0
        f.run(move(0, 0), body);
        CHECK(state.selected == nkx::id{1});
    }
}

TEST_SUITE("ui::tree") {
    TEST_CASE("kept states' out-of-line members are callable from a program linking the shared toolkit (§28.17)") {
        nkx::ui::tree_state tree;
        tree.expand(textures, true);
        CHECK(tree.is_expanded(textures));
        tree.expand(textures, false);
        CHECK_FALSE(tree.is_expanded(textures));
        nkx::ui::list_state list;
        list.select_only(2);
        CHECK(list.selected(2));
        CHECK_FALSE(list.selected(1));
        const nkx::ui::theme base{.menu_text = nk_rgb(1, 2, 3)};
        CHECK(base.merged({}).menu_text.has_value());
    }
}

namespace {
    template<typename P>
    concept names_parent = requires(P p) { nkx::ui::tree_node_id(p, "src"); };
    template<typename N>
    concept expands_by = requires(nkx::ui::tree_state s, N n) { s.expand(n); };
    template<typename N>
    concept asks_by = requires(const nkx::ui::tree_state s, N n) { s.is_expanded(n); };
}

TEST_SUITE("ui::tree") {
    TEST_CASE("a child of the node keyed 0 isn't a top-level node of its label; a label isn't an identity (§28 review)") {
        CHECK(nkx::ui::tree_node_id({}, "a") != nkx::ui::tree_node_id(nkx::id{0}, "a"));
        static_assert(!names_parent<const char*>);
        static_assert(!expands_by<const char*>);
        static_assert(!asks_by<std::string>);
        static_assert(expands_by<nkx::id>); // a name as one: id{"Project"}
        static_assert(names_parent<nkx::id>);
        menu_frames f;
        nkx::ui::tree_state state;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "keyed", state, {.height = 200, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "zero", {.initially_expanded = true, .identity = 0}) {
                        nkx_ui_tree_node(ui, "a", {.leaf = true}) {}
                    }
                    nkx_ui_tree_node(ui, "a", {.leaf = true}) {}
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto rows = nkx::ui::internal_access::rows(state);
        REQUIRE(rows.size() == 3);
        CHECK(rows[1].id != rows[2].id); // the inner "a" and the top one are two
        CHECK(rows[2].id == nkx::ui::tree_node_id({}, "a").value);
    }
}
