/**
 * @file test_ui_file_selector.cc
 * @brief Unit tests for the toolkit's file selector: listing, filtering, directories, choosing
 */

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "ui_frames.hh"

using namespace ui_test;
namespace fs = std::filesystem;

namespace {
    /// a.txt, b.png, sub/c.txt in a fresh directory
    struct sandbox {
        fs::path root;
        sandbox() {
            root = fs::temp_directory_path() /
                   ("nkx_file_selector_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            fs::create_directories(root / "sub");
            std::ofstream(root / "a.txt") << "a";
            std::ofstream(root / "b.png") << "b";
            std::ofstream(root / "sub" / "c.txt") << "c";
        }
        ~sandbox() {
            std::error_code ec;
            fs::remove_all(root, ec);
        }
    };

    void double_click(menu_frames& f, struct nk_vec2 p, auto& body) {
        f.run(at(p), body);
        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(p.x), static_cast<int>(p.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(p.x), static_cast<int>(p.y), nk_true);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(p.x), static_cast<int>(p.y), nk_true);
        }, body);
        f.run([&](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(p.x), static_cast<int>(p.y), nk_false);
            nk_input_button(c, NK_BUTTON_DOUBLE, static_cast<int>(p.x), static_cast<int>(p.y), nk_false);
        }, body);
    }
}

TEST_SUITE("ui::file_selector") {
    TEST_CASE("patterns") {
        CHECK(nkx::ui::matches_patterns("*.png;*.jpg", "Photo.JPG"));
        CHECK_FALSE(nkx::ui::matches_patterns("*.png;*.jpg", "notes.txt"));
        CHECK(nkx::ui::matches_patterns("*.*", "README"));
        CHECK(nkx::ui::matches_patterns("note?.txt", "notes.txt"));
    }

    TEST_CASE("it lists the directory filtered, directories first; enters one and comes back up; chooses a file") {
        sandbox box;
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        bool open = true;
        std::optional<fs::path> chosen;
        auto body = [&](nkx::ui::context& ui) {
            if (auto p = nkx::ui::file_selector(ui, "test", open,
                                                {.title = "Open", .filters = {{"Text", "*.txt"}, {"All", "*"}},
                                                 .start = box.root, .root = box.root})) {
                chosen = p;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("[sub]").has_value());
        CHECK(f.where("a.txt").has_value());
        CHECK_FALSE(f.where("b.png").has_value());

        double_click(f, *f.where("[sub]"), body);
        f.run(move(0, 0), body);
        CHECK(f.where("c.txt").has_value());
        CHECK_FALSE(f.where("a.txt").has_value());

        const auto up = f.where("Up");
        REQUIRE(up.has_value());
        f.run(at(*up), body);
        f.run(press_at(*up), body);
        f.run(release_at(*up), body);
        f.run(move(0, 0), body);
        CHECK(f.where("a.txt").has_value());
        // At the root: Up does nothing
        f.run(at(*up), body);
        f.run(press_at(*up), body);
        f.run(release_at(*up), body);
        f.run(move(0, 0), body);
        CHECK(f.where("a.txt").has_value());

        double_click(f, *f.where("a.txt"), body);
        REQUIRE(chosen.has_value());
        CHECK(chosen->filename() == "a.txt");
        CHECK_FALSE(open);
    }

    TEST_CASE("the application's sort order is applied, as a header click's is (§30.7 review)") {
        sandbox box;
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        bool open = true;
        auto body = [&](nkx::ui::context& ui) {
            (void)nkx::ui::file_selector(ui, "test", open, {.title = "Open", .filters = {{"All", "*"}}, .start = box.root});
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(f.where("a.txt").has_value());
        REQUIRE(f.where("b.png").has_value());
        CHECK(f.where("a.txt")->y < f.where("b.png")->y);
        nkx::ui::file_selector_state& s = nkx::ui::file_selector_state_of(*f.ui, "test");
        s.list.sort_column = 0;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("a.txt")->y < f.where("b.png")->y);
        s.list.sort_ascending = false; // (the direction alone)
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("b.png")->y < f.where("a.txt")->y);
    }

    TEST_CASE("the name field follows the row the keyboard selects; a sort keeps the selection on its file; the "
              "modified time is the local date and time (§31.9)") {
        sandbox box;
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        bool open = true;
        auto body = [&](nkx::ui::context& ui) {
            (void)nkx::ui::file_selector(ui, "test", open, {.title = "Open", .filters = {{"All", "*"}}, .start = box.root});
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        nkx::ui::file_selector_state& s = nkx::ui::file_selector_state_of(*f.ui, "test");
        const auto a = f.where("a.txt");
        REQUIRE(a.has_value());
        f.run(at(*a), body);
        f.run(press_at(*a), body);
        f.run(release_at(*a), body);
        f.run(move(0, 0), body);
        CHECK(s.name == "a.txt");
        f.ui->key_event(nkx::ui::key::down);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(s.name == "b.png");
        REQUIRE(s.list.selection.size() == 1);
        const int before = s.list.selection.front();
        s.name = "typed.txt"; // (typed after: a sort doesn't put the file's name back)
        s.list.sort_ascending = false; // [sub], b.png, a.txt
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE(s.list.selection.size() == 1);
        CHECK(s.list.selection.front() != before);
        CHECK(s.list.focus_row == s.list.selection.front());
        CHECK(f.where("b.png")->y < f.where("a.txt")->y);
        CHECK(s.name == "typed.txt");
        // The keyboard goes on from the file it is on: up to [sub], a directory, which leaves the name
        f.ui->key_event(nkx::ui::key::up);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(s.name == "typed.txt");
        // A row the application focuses without selecting it: the name stays
        s.list.selection.clear();
        s.list.focus_row = 2;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(s.name == "typed.txt");
        // The time, as "YYYY-MM-DD HH:MM"
        bool dated = false;
        for (const auto& t : f.texts) {
            dated = dated || (t.s.size() == 16 && t.s[4] == '-' && t.s[7] == '-' && t.s[10] == ' ' && t.s[13] == ':');
        }
        CHECK(dated);
    }

    TEST_CASE("a pattern typed and OK lists its files; a folder picker chooses the directory shown") {
        sandbox box;
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        bool open = true;
        auto body = [&](nkx::ui::context& ui) {
            (void)nkx::ui::file_selector(ui, "typed", open, {.title = "Open", .filters = {{"Text", "*.txt"}},
                                                              .start = box.root, .root = box.root});
        };
        f.run(move(0, 0), body);
        nkx::ui::file_selector_state_of(*f.ui, "typed").name = "*.png";
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(f.where("b.png").has_value());
        CHECK_FALSE(f.where("a.txt").has_value());
        // A name outside the root isn't chosen
        nkx::ui::file_selector_state_of(*f.ui, "typed").name = "../outside.txt";
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), body);
        CHECK(open);

        bool pick = true;
        std::optional<fs::path> folder;
        auto picker = [&](nkx::ui::context& ui) {
            if (auto p = nkx::ui::file_selector(ui, "folder", pick, {.title = "Folder", .directories_only = true,
                                                                     .start = box.root / "sub", .root = box.root})) {
                folder = p;
            }
        };
        f.run(move(0, 0), picker);
        f.run(move(0, 0), picker);
        CHECK_FALSE(f.where("c.txt").has_value()); // directories only
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), picker);
        REQUIRE(folder.has_value());
        CHECK(folder->filename() == "sub");
    }

    TEST_CASE("a non-ASCII name is shown as UTF-8 and chosen from its row or typed") {
        // Cyrillic and Greek together ("файл_λ.txt"): no single Windows ANSI code page holds
        // both. Escapes mean the same characters however the compiler reads the source (MSVC
        // reads a file without a BOM in the ANSI code page unless given /utf-8).
        const auto& name = u8"\u0444\u0430\u0439\u043B_\u03BB.txt";
        const std::string text(std::begin(name), std::end(name) - 1);
        sandbox box;
        const fs::path file = box.root / fs::path(name);
        std::ofstream(file) << "u";

        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 800, 600));
        bool open = true;
        std::optional<fs::path> chosen;
        auto body = [&](nkx::ui::context& ui) {
            if (auto p = nkx::ui::file_selector(ui, "utf8", open, {.title = "Open", .filters = {{"Text", "*.txt"}},
                                                                   .start = box.root, .root = box.root})) {
                chosen = p;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto row = f.where(text);
        REQUIRE(row.has_value());
        double_click(f, *row, body);
        REQUIRE(chosen.has_value());
        CHECK(*chosen == file);

        open = true;
        chosen.reset();
        f.run(move(0, 0), body);
        nkx::ui::file_selector_state_of(*f.ui, "utf8").name = text;
        f.ui->key_event(nkx::ui::key::enter, true);
        f.ui->key_event(nkx::ui::key::enter, false);
        f.run(move(0, 0), body);
        REQUIRE(chosen.has_value());
        CHECK(*chosen == file);
    }
}
