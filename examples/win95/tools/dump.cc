/**
 * @file dump.cc
 * @brief win95_dump: prints what the playground reads from a Windows 95 installation (the code page, the
 * registry's desktop settings and shell folders, the Start Menu and the Desktop)
 *
 * Usage: win95_dump [WINDOWS directory] [--key PATH] [--system-key PATH]   (default directory: $NKX_WIN95_DIR)
 *        --key PATH prints a registry key of USER.DAT: its values and subkeys
 *        --system-key PATH prints a key of SYSTEM.DAT
 *        --module NAME prints a module's resources: menus, dialogs, bitmaps (with their sizes), icons, strings
 *        --module NAME --bitmap ID FILE writes the module's bitmap ID to FILE (a PAM picture, RGBA)
 *        --module NAME --icon INDEX FILE [--size N] writes its icon INDEX so (of size N: 32, 16)
 */

#include "res/appearance.hh"
#include "res/installation.hh"
#include "res/shell.hh"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

namespace {
    using namespace win95::res;
    using wincommon::res::resource_kind;

    const installation* g_inst = nullptr; // for the entries' icons

    void print_entry(const menu_entry& e, int depth) {
        std::cout << std::string(static_cast<std::size_t>(depth) * 2, ' ') << (e.folder ? "[" + e.name + "]" : e.name);
        if (e.link) {
            std::cout << " -> " << (e.link->target.empty() ? "(shell object)" : e.link->target);
            if (!e.link->icon_location.empty()) {
                std::cout << " icon " << e.link->icon_location << "," << e.link->icon_index;
            }
        }
        if (g_inst != nullptr) {
            const icon_ref icon = entry_icon(*g_inst, e, shell_icon::program_group);
            std::cout << "  {" << icon.file.filename().string() << "," << icon.index << "}";
        }
        std::cout << "\n";
        for (const menu_entry& c : e.children) {
            print_entry(c, depth + 1);
        }
    }

    void print_menu(const std::vector<wincommon::res::menu_item>& items, int depth) {
        for (const auto& it : items) {
            std::cout << std::string(static_cast<std::size_t>(depth) * 2 + 2, ' ');
            if (it.separator) {
                std::cout << "----\n";
                continue;
            }
            std::cout << it.text << (it.popup ? " >" : "") << "  [" << it.id << "]" << (it.grayed ? " grayed" : "")
                      << "\n";
            print_menu(it.children, depth + 1);
        }
    }

    void save_pam(const wincommon::res::rgba_image& image, const std::string& file) {
        std::ofstream out(file, std::ios::binary);
        out << "P7\nWIDTH " << image.width << "\nHEIGHT " << image.height
            << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
        out.write(reinterpret_cast<const char*>(image.pixels.data()), static_cast<std::streamsize>(image.pixels.size()));
    }

    void print_module(const installation& inst, const std::string& name) {
        auto m = inst.module(name);
        if (!m) {
            std::cerr << m.error() << "\n";
            return;
        }
        const auto list = [&](const char* what, resource_kind kind) {
            std::cout << what << ":";
            for (const std::uint16_t id : m->ids(kind)) {
                std::cout << " " << id;
                if (kind == resource_kind::bitmap) {
                    if (const auto b = m->bitmap(id)) {
                        std::cout << " (" << b->width << "x" << b->height << ")";
                    }
                }
            }
            std::cout << "\n";
        };
        list("menus", resource_kind::menu);
        for (const std::uint16_t id : m->ids(resource_kind::menu)) {
            if (const auto items = m->menu(id)) {
                std::cout << " menu " << id << "\n";
                print_menu(*items, 0);
            }
        }
        list("dialogs", resource_kind::dialog);
        list("bitmaps", resource_kind::bitmap);
        for (const std::uint16_t id : m->ids(resource_kind::dialog)) {
            if (const auto d = m->dialog(id)) {
                std::cout << " dialog " << id << " \"" << d->caption << "\" at " << d->x << "," << d->y << " " << d->width << "x" << d->height << " "
                          << d->font_name << " " << d->point_size << " style " << std::hex << d->style << std::dec
                          << "\n";
                for (const auto& c : d->controls) {
                    std::cout << "    " << static_cast<int>(c.kind) << (c.class_name.empty() ? "" : " " + c.class_name)
                              << " #" << c.id << " " << c.x << "," << c.y << " " << c.width << "x" << c.height
                              << " style " << std::hex << c.style << std::dec << " \"" << c.text << "\""
                              << (c.text_id ? " res " + std::to_string(*c.text_id) : "") << "\n";
                }
            }
        }
        std::cout << "icons: " << m->icon_count() << "\n";
        for (const std::uint16_t id : m->string_ids()) {
            std::cout << "  string " << id << " = " << m->string(id).value_or("") << "\n";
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
    std::string system_key;
    std::string module;
    int bitmap = -1;
    bool icon = false;
    int icon_size = 0;
    std::string bitmap_file;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--key" && i + 1 < argc) {
            key = argv[++i];
        } else if (std::string(argv[i]) == "--system-key" && i + 1 < argc) {
            system_key = argv[++i];
        } else if (std::string(argv[i]) == "--size" && i + 1 < argc) {
            icon_size = std::stoi(argv[++i]);
        } else if (std::string(argv[i]) == "--module" && i + 1 < argc) {
            module = argv[++i];
        } else if ((std::string(argv[i]) == "--bitmap" || std::string(argv[i]) == "--icon") && i + 2 < argc) {
            icon = std::string(argv[i]) == "--icon";
            bitmap = std::stoi(argv[++i]);
            bitmap_file = argv[++i];
        } else {
            dir = argv[i];
        }
    }
    if (dir == nullptr) {
        std::cerr << "usage: win95_dump <WINDOWS directory> [--key PATH] [--system-key PATH] [--module NAME] (or set NKX_WIN95_DIR)\n";
        return 2;
    }
    auto inst = installation::open(dir);
    if (!inst) {
        std::cerr << inst.error() << "\n";
        return 1;
    }
    g_inst = &*inst;
    if (!key.empty()) {
        print_key(inst->user(), key);
        return 0;
    }
    if (!module.empty() && bitmap >= 0) {
        auto m = inst->module(module);
        if (!m) {
            std::cerr << m.error() << "\n";
            return 1;
        }
        auto b = icon ? m->icon(static_cast<std::size_t>(bitmap), icon_size) : m->bitmap(static_cast<std::uint16_t>(bitmap));
        if (!b) {
            std::cerr << b.error() << "\n";
            return 1;
        }
        save_pam(*b, bitmap_file);
        return 0;
    }
    if (!module.empty()) {
        print_module(*inst, module);
        return 0;
    }
    if (!system_key.empty()) {
        print_key(inst->system(), system_key);
        return 0;
    }
    std::cout << "code page " << static_cast<int>(inst->codepage()) << "\n";
    std::cout << "== Control Panel\\desktop\n";
    print_key(inst->user(), "Control Panel\\desktop");
    std::cout << "== Shell Folders\n";
    print_key(inst->user(), "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders");
    const appearance a = read_appearance(*inst);
    std::cout << "== Appearance\n  screen " << a.screen_width << "x" << a.screen_height << " at " << a.dpi
              << " dpi, scheme " << a.scheme << "\n  colors:";
    for (const rgb& c : a.colors) {
        std::cout << " " << int(c.r) << "," << int(c.g) << "," << int(c.b);
    }
    std::cout << "\n  caption " << a.caption_height << ", border " << a.border_width << ", menu " << a.menu_height
              << ", icon spacing " << a.icon_spacing << "x" << a.icon_vertical_spacing << "\n";
    for (const auto& [what, f] : {std::pair{"caption", a.caption_font}, {"menu", a.menu_font}, {"icon", a.icon_font}}) {
        std::cout << "  " << what << " font " << f.face << " " << f.height << " weight " << f.weight << " charset "
                  << f.charset;
        if (const auto where = inst->font(f.face, f.height, a.dpi)) {
            std::cout << " -> " << where->path.filename().string() << " #" << where->index << " (" << where->pixel_height
                      << " px)";
        }
        std::cout << "\n";
    }
    std::cout << "  taskbar edge " << static_cast<int>(a.taskbar_edge) << " at " << a.taskbar_x << "," << a.taskbar_y
              << " " << a.taskbar_w << "x" << a.taskbar_h << "\n";
    std::cout << "== Desktop objects\n";
    for (const desktop_object& o : desktop_objects(*inst)) {
        std::cout << "  " << o.name << (o.shortcut ? " (shortcut)" : "") << " icon " << o.icon.file.filename().string()
                  << "," << o.icon.index << "\n";
    }
    std::cout << "== Start Menu\n";
    print_entry(inst->start_menu(), 0);
    std::cout << "== Desktop\n";
    for (const menu_entry& e : inst->desktop_entries()) {
        print_entry(e, 1);
    }
    return 0;
}
