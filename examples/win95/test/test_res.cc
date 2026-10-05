/**
 * @file test_res.cc
 * @brief The Windows 95 readers on files built here: the registry (CREG), shell links, case folding; and, when
 * NKX_WIN95_DIR names one, an installation
 */

#include <doctest/doctest.h>

#include "res/installation.hh"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace win95::res;
namespace fs = std::filesystem;

namespace {
    void put16(std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t v) {
        if (d.size() < at + 2) d.resize(at + 2);
        d[at] = static_cast<std::uint8_t>(v & 0xFF);
        d[at + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    }
    void put32(std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t v) {
        put16(d, at, v & 0xFFFF);
        put16(d, at + 2, v >> 16);
    }
    void put(std::vector<std::uint8_t>& d, std::size_t at, std::string_view s) {
        if (d.size() < at + s.size()) d.resize(at + s.size());
        for (std::size_t i = 0; i < s.size(); ++i) d[at + i] = static_cast<std::uint8_t>(s[i]);
    }

    fs::path temp_file(const std::string& name, const std::vector<std::uint8_t>& bytes) {
        const fs::path p = fs::temp_directory_path() /
                           (name + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),
                                                  static_cast<std::streamsize>(bytes.size()));
        return p;
    }

    /// A registry: root -> ".Default" -> "Control Panel" (value Wallpaper = "\xC4\xE0" CP1251) -> "desktop" (a DWORD)
    std::vector<std::uint8_t> small_registry() {
        std::vector<std::uint8_t> d(0x20 + 0x100, 0);
        put(d, 0, "CREG");
        const std::size_t rgdb = 0x20 + 0x100;
        put32(d, 8, static_cast<std::uint32_t>(rgdb));
        put16(d, 0x10, 1); // one data block
        put(d, 0x20, "RGKN");
        put32(d, 0x24, 0x100);
        put32(d, 0x28, 0x20); // the root node, from the tree's start
        // Nodes (0x1C bytes: 3 dwords, parent, child, next, record number, block)
        const auto node = [&](std::size_t off, std::uint32_t parent, std::uint32_t child, std::uint32_t next,
                              std::uint16_t number) {
            put32(d, 0x20 + off + 12, parent);
            put32(d, 0x20 + off + 16, child);
            put32(d, 0x20 + off + 20, next);
            put16(d, 0x20 + off + 24, number);
            put16(d, 0x20 + off + 26, number == 0xFFFF ? 0xFFFF : 0);
        };
        node(0x20, 0xFFFFFFFF, 0x3C, 0xFFFFFFFF, 0xFFFF); // the root
        node(0x3C, 0x20, 0x58, 0xFFFFFFFF, 0);           // .Default
        node(0x58, 0x3C, 0x74, 0xFFFFFFFF, 1);           // Control Panel
        node(0x74, 0x58, 0xFFFFFFFF, 0xFFFFFFFF, 2);     // desktop
        // The data block: its header, then each key's record (next, number, block, used, name length, values, 0)
        put(d, rgdb, "RGDB");
        std::size_t at = rgdb + 0x20;
        const auto record = [&](std::uint16_t number, std::string_view name,
                                std::vector<std::pair<std::string, std::pair<std::uint32_t, std::string>>> values) {
            const std::size_t start = at;
            put16(d, at + 4, number);
            put16(d, at + 6, 0);
            put16(d, at + 12, static_cast<std::uint32_t>(name.size()));
            put16(d, at + 14, static_cast<std::uint32_t>(values.size()));
            at += 0x14;
            put(d, at, name);
            at += name.size();
            for (const auto& [vname, typed] : values) {
                put32(d, at, typed.first);
                put16(d, at + 8, static_cast<std::uint32_t>(vname.size()));
                put16(d, at + 10, static_cast<std::uint32_t>(typed.second.size()));
                at += 12;
                put(d, at, vname);
                at += vname.size();
                put(d, at, typed.second);
                at += typed.second.size();
            }
            put32(d, start, static_cast<std::uint32_t>(at - start));
        };
        record(0, ".Default", {});
        record(1, "Control Panel", {{"Wallpaper", {1, std::string("\xC4\xE0", 2)}}});
        record(2, "desktop", {{"Delay", {4, std::string("\x05\x00\x00\x00", 4)}}});
        put32(d, rgdb + 4, static_cast<std::uint32_t>(at - rgdb));
        return d;
    }
}

TEST_SUITE("win95 res") {
    TEST_CASE("the registry: keys by path under .Default, ignoring case; string and DWORD values") {
        const fs::path p = temp_file("nkx_user_dat_", small_registry());
        const auto r = registry::load(p, code_page::windows_1251);
        fs::remove(p);
        REQUIRE(r.has_value());
        CHECK(r->has_key("control panel\\Desktop"));
        CHECK(r->string("Control Panel", "wallpaper") == "\xD0\x94\xD0\xB0"); // "Да"
        CHECK(r->dword("Control Panel\\desktop", "Delay") == 5u);
        CHECK(r->subkeys("Control Panel") == std::vector<std::string>{"desktop"});
        CHECK_FALSE(r->has_key("Software"));
    }

    TEST_CASE("shell links: the local path, the strings, the icon") {
        std::vector<std::uint8_t> d(0x4C, 0);
        put32(d, 0, 0x4C);
        put32(d, 0x14, 0x02 | 0x04 | 0x40); // link info, a name, an icon location (ANSI)
        put32(d, 0x38, 3);                  // icon index
        put32(d, 0x3C, 1);
        // The link info: size, header size, flags (a local path), volume, local path, net, suffix offsets
        const std::size_t info = 0x4C;
        const std::string path = "C:\\WINDOWS\\\xC1\xEB\xEE\xEA\xED\xEE\xF2.EXE"; // Блокнот
        put32(d, info + 4, 0x1C);
        put32(d, info + 8, 1);
        put32(d, info + 16, 0x1C);
        put(d, info + 0x1C, path);
        put32(d, info + 24, static_cast<std::uint32_t>(0x1C + path.size())); // the empty suffix: the NUL after it
        put(d, info + 0x1C + path.size(), std::string("\0\0", 2));
        const std::size_t info_size = 0x1C + path.size() + 2;
        put32(d, info, static_cast<std::uint32_t>(info_size));
        std::size_t at = info + info_size;
        const auto string = [&](std::string_view s) {
            put16(d, at, static_cast<std::uint32_t>(s.size()));
            put(d, at + 2, s);
            at += 2 + s.size();
        };
        string("Notepad");
        string("SHELL32.DLL");
        const fs::path p = temp_file("nkx_link_", d);
        const auto link = wincommon::res::load_shell_link(p, code_page::windows_1251);
        fs::remove(p);
        REQUIRE(link.has_value());
        CHECK(link->target == "C:\\WINDOWS\\\xD0\x91\xD0\xBB\xD0\xBE\xD0\xBA\xD0\xBD\xD0\xBE\xD1\x82.EXE");
        CHECK(link->description == "Notepad");
        CHECK(link->icon_location == "SHELL32.DLL");
        CHECK(link->icon_index == 3);
    }

    TEST_CASE("case folding: ASCII and Cyrillic") {
        CHECK(fold_case("\xD0\x93\xD0\x9B\xD0\x90\xD0\x92\xD0\x9D\xD0\x9E\xD0\x95 Menu") ==
              "\xD0\xB3\xD0\xBB\xD0\xB0\xD0\xB2\xD0\xBD\xD0\xBE\xD0\xB5 menu"); // ГЛАВНОЕ -> главное
        CHECK(fold_case("\xD0\x81\xD0\xAF") == "\xD1\x91\xD1\x8F");             // ЁЯ -> ёя
    }

    TEST_CASE("an installation (NKX_WIN95_DIR): code page, shell folders, the Start Menu") {
        const char* dir = std::getenv("NKX_WIN95_DIR");
        if (dir == nullptr) {
            return;
        }
        const auto inst = installation::open(dir);
        REQUIRE(inst.has_value());
        CHECK(inst->shell_folder("Start Menu").has_value());
        CHECK_FALSE(inst->start_menu().children.empty());
        const auto explorer = inst->module("EXPLORER.EXE");
        REQUIRE(explorer.has_value());
        CHECK(explorer->is_pe());
        CHECK(explorer->menu(204).has_value());
    }
}
