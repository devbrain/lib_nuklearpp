/**
 * @file dump.cc
 * @brief win95_dump: prints what the playground reads from a Windows 95 installation (the code page, the
 * registry's desktop settings and shell folders, the Start Menu and the Desktop)
 *
 * Usage: win95_dump [WINDOWS directory] [--key PATH]   (default directory: $NKX_WIN95_DIR)
 *        --key PATH prints a registry key of USER.DAT: its values and subkeys
 */

#include "res/installation.hh"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {
    using namespace win95::res;

    void print_entry(const menu_entry& e, int depth) {
        std::cout << std::string(static_cast<std::size_t>(depth) * 2, ' ') << (e.folder ? "[" + e.name + "]" : e.name);
        if (e.link) {
            std::cout << " -> " << (e.link->target.empty() ? "(shell object)" : e.link->target);
            if (!e.link->icon_location.empty()) {
                std::cout << " icon " << e.link->icon_location << "," << e.link->icon_index;
            }
        }
        std::cout << "\n";
        for (const menu_entry& c : e.children) {
            print_entry(c, depth + 1);
        }
    }

    void print_key(const registry& r, const std::string& path) {
        for (const auto& v : r.values(path)) {
            std::cout << "  " << (v.name.empty() ? "(default)" : v.name) << " type " << v.type << " = ";
            if (v.type == 1) {
                std::cout << r.string(path, v.name).value_or("");
            } else {
                for (const std::uint8_t b : v.data) {
                    static const char* hex = "0123456789abcdef";
                    std::cout << hex[b >> 4] << hex[b & 15];
                }
            }
            std::cout << "\n";
        }
        for (const std::string& k : r.subkeys(path)) {
            std::cout << "  [" << k << "]\n";
        }
    }
}

int main(int argc, char** argv) {
    const char* dir = std::getenv("NKX_WIN95_DIR");
    std::string key;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--key" && i + 1 < argc) {
            key = argv[++i];
        } else {
            dir = argv[i];
        }
    }
    if (dir == nullptr) {
        std::cerr << "usage: win95_dump <WINDOWS directory> [--key PATH] (or set NKX_WIN95_DIR)\n";
        return 2;
    }
    auto inst = installation::open(dir);
    if (!inst) {
        std::cerr << inst.error() << "\n";
        return 1;
    }
    if (!key.empty()) {
        print_key(inst->user(), key);
        return 0;
    }
    std::cout << "code page " << static_cast<int>(inst->codepage()) << "\n";
    std::cout << "== Control Panel\\desktop\n";
    print_key(inst->user(), "Control Panel\\desktop");
    std::cout << "== Shell Folders\n";
    print_key(inst->user(), "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders");
    std::cout << "== Start Menu\n";
    print_entry(inst->start_menu(), 0);
    std::cout << "== Desktop\n";
    for (const menu_entry& e : inst->desktop_entries()) {
        print_entry(e, 1);
    }
    return 0;
}
