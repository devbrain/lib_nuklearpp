/**
 * @file test_res.cc
 * @brief The readers of res/: synthetic data always; the real installation when NKX_WIN311_DIR names one
 */

#include "res/installation.hh"
#include "res/system.hh"

#include <doctest/doctest.h>

#include <cstdlib>
#include <string>
#include <vector>

using namespace win311::res;

namespace {
    /// Builds a small .GRP file: a group "Test" with an empty slot and one item whose 8x2 icon has known pixels
    class grp_builder {
        public:
            std::vector<std::uint8_t> build() {
                d.assign(34, 0);
                d[0] = 'P'; d[1] = 'M'; d[2] = 'C'; d[3] = 'C';
                put16(8, 1);                                         // show normally
                put16(10, 5); put16(12, 6); put16(14, 305); put16(16, 206); // normal rectangle
                put16(18, 0xFFFF); put16(20, 0xFFFF);                // minimized: automatic
                put16(24, 32); put16(26, 32); put16(28, 0x0401);     // 32x32, 1 plane, 4 bpp
                put16(32, 2);                                        // two slots
                const std::size_t slots = append_zeros(4);           // slot 0 empty, slot 1 below
                put16(22, append_text("Test"));

                const std::size_t item = append_zeros(24);
                put16(slots + 2, item);
                put16(item, 75); put16(item + 2, 10);                // position
                put16(item + 4, 3);                                  // icon index
                put16(item + 6, 12);
                put16(item + 8, 2);                                  // AND: 1 byte x 2 rows
                put16(item + 10, 8);                                 // XOR: 4 planes x 1 byte x 2 rows
                const std::size_t header = append_zeros(12);
                put16(header + 4, 8); put16(header + 6, 2); put16(header + 8, 1); // 8x2, 1 byte per row
                const std::size_t and_mask = append({0x00, 0x0F});   // row 1: right half transparent
                // Row 0: plane 0 = left half, plane 3 = all -> 9 (red) left, 8 (gray) right; row 1: all planes -> 15
                const std::size_t xor_bitmap = append({0xF0, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
                put16(item + 12, header);
                put16(item + 14, and_mask);
                put16(item + 16, xor_bitmap);
                put16(item + 18, append_text("Caf\xE9")); // Windows-1252 e-acute
                put16(item + 20, append_text("NOTEPAD.EXE README.TXT"));
                put16(item + 22, append_text("C:\\WINDOWS\\NOTEPAD.EXE"));
                put16(6, d.size());                                  // the group data ends here

                // Tags: start, working directory and run-minimized for slot 1, end
                tag(0x8000, 0xFFFF, {'P', 'M', 'C', 'C'});
                tag(0x8101, 1, {'C', ':', '\\', 'W', 'O', 'R', 'K', 0});
                tag(0x8103, 1, {});
                tag(0xFFFF, 0xFFFF, {});
                return d;
            }

        private:
            void put16(std::size_t at, std::size_t v) {
                d[at] = static_cast<std::uint8_t>(v & 0xFF);
                d[at + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
            }

            std::size_t append_zeros(std::size_t n) {
                const std::size_t at = d.size();
                d.resize(at + n, 0);
                return at;
            }

            std::size_t append(std::initializer_list<std::uint8_t> bytes) {
                const std::size_t at = d.size();
                d.insert(d.end(), bytes);
                return at;
            }

            std::size_t append_text(const std::string& s) {
                const std::size_t at = d.size();
                d.insert(d.end(), s.begin(), s.end());
                d.push_back(0);
                return at;
            }

            void tag(std::uint16_t id, std::uint16_t item, std::initializer_list<std::uint8_t> bytes) {
                const std::size_t at = append_zeros(6);
                put16(at, id);
                put16(at + 2, item);
                put16(at + 4, id == 0xFFFF ? 0 : 6 + bytes.size());
                d.insert(d.end(), bytes);
            }

            std::vector<std::uint8_t> d;
    };

    /// The Windows directory to test against, or null (those tests are then skipped)
    const char* installation_dir() { return std::getenv("NKX_WIN311_DIR"); }
}

TEST_SUITE("win311 res") {
    TEST_CASE(".INI files: sections and keys ignore case, comments and junk are skipped") {
        const ini_file ini = ini_file::parse("; comment\r\norphan=1\r\n[Settings]\r\nWindow = 68 48 580 384 1\r\n"
                                             "junk\r\n[groups]\r\nGroup1=C:\\WINDOWS\\MAIN.GRP\r\n[SETTINGS]\r\nOrder= 1\r\n");
        CHECK(ini.sections().size() == 2);
        CHECK(ini.get("settings", "WINDOW") == "68 48 580 384 1");
        CHECK(ini.get("Settings", "order") == "1"); // a repeated section adds to the first
        CHECK(ini.get("Groups", "group1") == "C:\\WINDOWS\\MAIN.GRP");
        CHECK_FALSE(ini.get("Settings", "orphan").has_value());
        CHECK_FALSE(ini.get("Missing", "x").has_value());

        ini_file edited = ini;
        edited.set("Settings", "AutoArrange", "1");
        edited.set("New", "Key", "Value");
        const ini_file again = ini_file::parse(edited.to_text());
        CHECK(again.get("settings", "autoarrange") == "1");
        CHECK(again.get("new", "key") == "Value");
        CHECK(again.get("Settings", "Window") == "68 48 580 384 1");
    }

    TEST_CASE("Windows-1252 becomes UTF-8") {
        CHECK(ansi_to_utf8("Caf\xE9") == "Caf\xC3\xA9");
        CHECK(ansi_to_utf8("\x80 \x99") == "\xE2\x82\xAC \xE2\x84\xA2"); // euro sign, trade mark
        CHECK(ansi_to_utf8("plain") == "plain");
    }

    TEST_CASE("Windows-1251 becomes UTF-8") {
        using wincommon::res::code_page;
        // "Главное меню": the Start Menu folder of a Russian Windows 95
        CHECK(ansi_to_utf8("\xC3\xEB\xE0\xE2\xED\xEE\xE5 \xEC\xE5\xED\xFE", code_page::windows_1251) ==
              "\xD0\x93\xD0\xBB\xD0\xB0\xD0\xB2\xD0\xBD\xD0\xBE\xD0\xB5 \xD0\xBC\xD0\xB5\xD0\xBD\xD1\x8E");
        CHECK(ansi_to_utf8("\xA8\xB8\xB9", code_page::windows_1251) == "\xD0\x81\xD1\x91\xE2\x84\x96"); // Ё ё №
    }

    TEST_CASE("the upper halves of the code pages, as fonts take them") {
        using wincommon::res::code_page;
        using wincommon::res::upper_half;
        CHECK(upper_half(code_page::windows_1251)[0xC0 - 0x80] == U'\u0410'); // А
        CHECK(upper_half(code_page::windows_1251)[0xFF - 0x80] == U'\u044F'); // я
        CHECK(upper_half(code_page::windows_1251)[0xB9 - 0x80] == U'\u2116'); // №
        CHECK(upper_half(code_page::windows_1252)[0x80 - 0x80] == U'\u20AC'); // €
        CHECK(upper_half(code_page::windows_1252)[0xE9 - 0x80] == U'\u00E9'); // é
    }

    TEST_CASE(".GRP files: header, items, tags and the planar icon") {
        const auto data = grp_builder{}.build();
        const auto g = parse_grp(data);
        REQUIRE_MESSAGE(g.has_value(), (g ? "" : g.error()));
        CHECK(g->name == "Test");
        CHECK(g->show == 1);
        CHECK(g->normal.left == 5);
        CHECK(g->normal.bottom == 206);
        CHECK(g->minimized_at.x == -1);
        REQUIRE(g->slots.size() == 2);
        CHECK_FALSE(g->slots[0].has_value());
        REQUIRE(g->slots[1].has_value());

        const group_item& item = *g->slots[1];
        CHECK(item.name == "Caf\xC3\xA9");
        CHECK(item.command == "NOTEPAD.EXE README.TXT");
        CHECK(item.icon_path == "C:\\WINDOWS\\NOTEPAD.EXE");
        CHECK(item.icon_index == 3);
        CHECK(item.position.x == 75);
        CHECK(item.position.y == 10);
        CHECK(item.working_directory == "C:\\WORK");
        CHECK(item.run_minimized);

        REQUIRE(item.icon.width == 8);
        REQUIRE(item.icon.height == 2);
        CHECK(item.icon.at(0, 0) == 0xFF0000FFu); // 9: red
        CHECK(item.icon.at(3, 0) == 0xFF0000FFu);
        CHECK(item.icon.at(4, 0) == 0xC0C0C0FFu); // 8: light gray in the VGA driver's order
        CHECK(item.icon.at(0, 1) == 0xFFFFFFFFu); // 15: white
        CHECK((item.icon.at(4, 1) & 0xFF) == 0);  // AND set: transparent
    }

    TEST_CASE(".GRP files: damage is reported, not read past") {
        auto data = grp_builder{}.build();
        CHECK_FALSE(parse_grp(std::vector<std::uint8_t>(data.begin(), data.begin() + 20)).has_value());
        data[0] = 'X';
        CHECK_FALSE(parse_grp(data).has_value());
        auto truncated = grp_builder{}.build();
        truncated.resize(60); // the item's offset now points past the end
        CHECK_FALSE(parse_grp(truncated).has_value());
    }

    TEST_CASE("system colors: WIN.INI [colors] entries replace the defaults by name") {
        system_settings s;
        const ini_file ini = ini_file::parse("[colors]\nActiveTitle=164 200 240\nbuttonhilight = 1 2 3\n"
                                             "Window=300 0 0\nMenu=1 2\n");
        s.apply_colors(*ini.find("colors"));
        CHECK(s.color(sys_color::active_caption) == rgb{164, 200, 240});
        CHECK(s.color(sys_color::btn_highlight) == rgb{1, 2, 3});
        CHECK(s.color(sys_color::window) == rgb{});  // out of range: ignored
        CHECK(s.color(sys_color::menu) == rgb{});    // two numbers: ignored
        CHECK(std::string(color_key(sys_color::app_workspace)) == "AppWorkspace");
        CHECK(std::string(color_key(sys_color::btn_highlight)) == "ButtonHilight");
    }

    TEST_CASE("the installation: groups, Program Manager's resources, the display driver, fonts") {
        const char* dir = installation_dir();
        if (dir == nullptr) {
            MESSAGE("NKX_WIN311_DIR isn't set: skipped");
            return;
        }
        const auto inst = installation::open(dir);
        REQUIRE_MESSAGE(inst.has_value(), (inst ? "" : inst.error()));

        CHECK(inst->find("progman.exe").has_value());
        CHECK(inst->find("VGA.DRV").has_value());          // in SYSTEM
        CHECK(inst->map_dos_path("C:\\WINDOWS\\MAIN.GRP") == inst->find("MAIN.GRP"));
        CHECK_FALSE(inst->map_dos_path("C:\\MSBOB\\HOME\\HOME.EXE").has_value());

        const auto groups = inst->groups();
        REQUIRE(groups.size() >= 4);
        std::vector<std::string> names;
        for (const auto& ref : groups) {
            const auto g = load_grp(ref.path);
            REQUIRE_MESSAGE(g.has_value(), (g ? "" : g.error()));
            names.push_back(g->name);
            for (const auto& slot : g->slots) {
                if (slot) {
                    CHECK(slot->icon.width == 32);
                    CHECK(slot->icon.height == 32);
                }
            }
        }
        CHECK(std::ranges::find(names, "Main") != names.end());
        CHECK(std::ranges::find(names, "Accessories") != names.end());

        const auto progman = inst->module("PROGMAN.EXE");
        REQUIRE(progman.has_value());
        CHECK(progman->string(1) == "Program Manager");
        const auto menu_ids = progman->ids(resource_kind::menu);
        REQUIRE(menu_ids.size() == 1);
        const auto menu = progman->menu(menu_ids[0]);
        REQUIRE(menu.has_value());
        REQUIRE(menu->size() == 4);
        CHECK((*menu)[0].text == "&File");
        CHECK((*menu)[0].popup);
        CHECK((*menu)[0].children[1].text == "&Open\tEnter");
        CHECK((*menu)[3].text == "&Help");

        const auto dialog_ids = progman->ids(resource_kind::dialog);
        CHECK(dialog_ids.size() == 7);
        bool saw_run = false;
        for (const std::uint16_t id : dialog_ids) {
            const auto d = progman->dialog(id);
            REQUIRE(d.has_value());
            CHECK(!d->controls.empty());
            if (d->caption == "Run") {
                saw_run = true;
                CHECK(d->font_name == "Helv");
                CHECK(d->point_size == 8);
            }
        }
        CHECK(saw_run);

        CHECK(progman->icon_count() == 46);
        const auto icon = progman->icon(0);
        REQUIRE(icon.has_value());
        CHECK(icon->width == 32);
        CHECK(icon->height == 32);

        const auto shell = inst->module("SHELL.DLL");
        REQUIRE(shell.has_value());
        const auto about = shell->dialog(100);
        REQUIRE(about.has_value());
        CHECK(about->caption == "About %s");

        const auto driver = inst->display_driver();
        REQUIRE(driver.has_value());
        const auto check = driver->bitmap(32760); // OBM_CHECK
        REQUIRE(check.has_value());
        CHECK(check->width == 14);
        CHECK(check->height == 14);
        CHECK((check->at(0, 0) & 0xFF) == 0xFF);  // bitmaps are opaque
        const auto arrow = driver->cursor(32512); // IDC_ARROW
        REQUIRE(arrow.has_value());
        CHECK(arrow->image.width == 32);
        CHECK(arrow->hot_x == 0);
        CHECK(arrow->hot_y == 0);
        const auto wait = driver->cursor(32514);  // IDC_WAIT
        REQUIRE(wait.has_value());
        CHECK(wait->hot_x > 0);

        // No [colors] in this WIN.INI: the VGA driver's defaults
        const auto settings = load_system_settings(*inst);
        REQUIRE_MESSAGE(settings.has_value(), (settings ? "" : settings.error()));
        if (!inst->win_ini().find("colors")) {
            CHECK(settings->color(sys_color::background) == rgb{192, 192, 192});
            CHECK(settings->color(sys_color::active_caption) == rgb{0, 0, 128});
            CHECK(settings->color(sys_color::inactive_caption) == rgb{255, 255, 255});
            CHECK(settings->color(sys_color::app_workspace) == rgb{255, 255, 255});
            CHECK(settings->color(sys_color::btn_shadow) == rgb{128, 128, 128});
            CHECK(settings->color(sys_color::btn_text) == rgb{0, 0, 0});
            CHECK(settings->color(sys_color::btn_highlight) == rgb{255, 255, 255});
        }
        CHECK(settings->border_width == 3);
        CHECK(settings->icon_spacing == 75);
        CHECK_FALSE(settings->desktop_pattern.has_value()); // Pattern=(None)

        const auto helv = inst->font("Helv", 8);
        REQUIRE(helv.has_value());
        CHECK(helv->path.filename().string() == "SSERIFE.FON");
        CHECK(helv->point_size == 8);
        const auto system = inst->font("System", 10);
        REQUIRE(system.has_value());
        CHECK(system->path.filename().string() == "VGASYS.FON");
    }
}
