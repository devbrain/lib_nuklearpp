/**
 * @file dump.cc
 * @brief win311_dump: prints what the playground reads from a Windows 3.x installation (groups, Program
 * Manager's menus, dialogs and strings, the display driver's bitmaps and cursors, the dialog and system fonts)
 *
 * Usage: win311_dump [WINDOWS directory] [--strings MODULE]   (default directory: $NKX_WIN311_DIR)
 *        --strings prints only the string table of MODULE (e.g. MAIN.CPL)
 *        --menus MODULE prints only the menus of MODULE (e.g. USER.EXE: the system menus)
 *        --menu MODULE NAME prints only the menu named NAME of MODULE (e.g. CALC.EXE SM)
 *        --dialog MODULE NAME prints only the dialog NAME (a name or a number) of MODULE (e.g. CALC.EXE SC)
 *        --glyphs FACE POINTS TEXT prints each character's spacing in the font Windows picks for FACE
 *        --bitmap ID... prints display driver bitmaps as text (# black, o dark gray, . light gray, space white,
 *        y yellow, Y dark yellow, b blue, B dark blue)
 *        --bitmap-of MODULE ID... prints MODULE's bitmaps so (e.g. COMMDLG.DLL's folders)
 */

#include "res/installation.hh"

#include <onyx_font/font_factory.hh>

#include <fstream>
#include <iterator>

#include <cctype>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
    using namespace win311::res;

    void print_menu(const std::vector<menu_item>& items, int depth) {
        for (const auto& m : items) {
            std::cout << std::string(static_cast<std::size_t>(depth) * 2, ' ');
            if (m.separator) {
                std::cout << "----\n";
                continue;
            }
            std::string text = m.text;
            if (const auto tab = text.find('\t'); tab != std::string::npos) {
                text.replace(tab, 1, "  [") ;
                text += "]";
            }
            std::cout << text << (m.popup ? "" : "  #" + std::to_string(m.id)) << (m.grayed ? "  (grayed)" : "")
                      << (m.checked ? "  (checked)" : "") << "\n";
            print_menu(m.children, depth + 1);
        }
    }

    const char* kind_name(control_kind k) {
        switch (k) {
            case control_kind::button: return "button";
            case control_kind::edit: return "edit";
            case control_kind::static_text: return "static";
            case control_kind::list_box: return "listbox";
            case control_kind::scroll_bar: return "scrollbar";
            case control_kind::combo_box: return "combobox";
            case control_kind::custom: return "custom";
        }
        return "?";
    }

    void print_dialog(const nkx::expected<win311::res::dialog_template, std::string>& d, const char* module_name,
                      const std::string& id) {
        {
            if (!d) {
                std::cout << module_name << " dialog " << id << ": " << d.error() << "\n";
                return;
            }
            std::cout << module_name << " dialog " << id << " \"" << d->caption << "\" at " << d->x << "," << d->y << " " << d->width << "x"
                      << d->height << " du, font " << (d->font_name.empty() ? "System" : d->font_name) << " "
                      << d->point_size << "\n";
            for (const auto& c : d->controls) {
                std::cout << "    " << kind_name(c.kind) << (c.class_name.empty() ? "" : "(" + c.class_name + ")")
                          << " #" << c.id << " at " << c.x << "," << c.y << " " << c.width << "x" << c.height
                          << " \"" << c.text << "\"" << " style " << std::hex << c.style << std::dec
                          << (c.text_id ? " resource #" + std::to_string(*c.text_id) : std::string{}) << "\n";
            }
        }
    }

    void print_dialogs(const ne_module& m, const char* module_name) {
        for (const std::uint16_t id : m.ids(resource_kind::dialog)) {
            print_dialog(m.dialog(id), module_name, std::to_string(id));
        }
    }
}

int main(int argc, char** argv) {
    const char* dir = std::getenv("NKX_WIN311_DIR");
    const char* strings_of = nullptr;
    const char* menus_of = nullptr;
    const char* dialog_of = nullptr;
    const char* menu_of = nullptr;
    std::string menu_name;
    std::string dialog_name;
    const char* glyph_face = nullptr;
    int glyph_points = 0;
    std::string glyph_text;
    std::vector<std::uint16_t> bitmaps;
    const char* bitmaps_of = nullptr; ///< else the display driver's
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--bitmap-of" && i + 1 < argc) {
            bitmaps_of = argv[++i];
            while (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) {
                bitmaps.push_back(static_cast<std::uint16_t>(std::atoi(argv[++i])));
            }
            continue;
        }
        if (std::string(argv[i]) == "--bitmap") {
            while (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) {
                bitmaps.push_back(static_cast<std::uint16_t>(std::atoi(argv[++i])));
            }
            continue;
        }
        if (std::string(argv[i]) == "--glyphs" && i + 3 < argc) {
            glyph_face = argv[++i];
            glyph_points = std::atoi(argv[++i]);
            glyph_text = argv[++i];
        } else if (std::string(argv[i]) == "--menu" && i + 2 < argc) {
            menu_of = argv[++i];
            menu_name = argv[++i];
        } else if (std::string(argv[i]) == "--dialog" && i + 2 < argc) {
            dialog_of = argv[++i];
            dialog_name = argv[++i];
        } else if (std::string(argv[i]) == "--menus" && i + 1 < argc) {
            menus_of = argv[++i];
        } else if (std::string(argv[i]) == "--strings" && i + 1 < argc) {
            strings_of = argv[++i];
        } else {
            dir = argv[i];
        }
    }
    if (dir == nullptr) {
        std::cerr << "usage: win311_dump <WINDOWS directory> [--strings MODULE] (or set NKX_WIN311_DIR)\n";
        return 2;
    }
    auto inst = installation::open(dir);
    if (!inst) {
        std::cerr << inst.error() << "\n";
        return 1;
    }
    if (menu_of != nullptr) {
        const auto m = inst->module(menu_of);
        if (!m) {
            std::cerr << m.error() << "\n";
            return 1;
        }
        if (const auto menu = m->menu(menu_name)) {
            std::cout << "== " << menu_of << " menu " << menu_name << "\n";
            print_menu(*menu, 1);
        } else {
            std::cerr << menu.error() << "\n";
            return 1;
        }
        return 0;
    }
    if (dialog_of != nullptr) {
        const auto m = inst->module(dialog_of);
        if (!m) {
            std::cerr << m.error() << "\n";
            return 1;
        }
        const bool numeric = std::isdigit(static_cast<unsigned char>(dialog_name[0])) != 0;
        print_dialog(numeric ? m->dialog(static_cast<std::uint16_t>(std::atoi(dialog_name.c_str()))) : m->dialog(dialog_name),
                     dialog_of, dialog_name);
        return 0;
    }
    if (menus_of != nullptr) {
        const auto m = inst->module(menus_of);
        if (!m) {
            std::cerr << m.error() << "\n";
            return 1;
        }
        for (const std::uint16_t id : m->ids(resource_kind::menu)) {
            std::cout << "== " << menus_of << " menu " << id << "\n";
            if (const auto menu = m->menu(id)) {
                print_menu(*menu, 1);
            } else {
                std::cout << "  " << menu.error() << "\n";
            }
        }
        return 0;
    }
    if (!bitmaps.empty()) {
        const auto driver = bitmaps_of != nullptr ? inst->module(bitmaps_of) : inst->display_driver();
        if (!driver) {
            std::cerr << driver.error() << "\n";
            return 1;
        }
        for (const std::uint16_t id : bitmaps) {
            const auto b = driver->bitmap(id);
            if (!b) {
                std::cout << id << ": " << b.error() << "\n";
                continue;
            }
            std::cout << id << ": " << b->width << "x" << b->height << "\n";
            for (int y = 0; y < b->height; ++y) {
                for (int x = 0; x < b->width; ++x) {
                    const std::uint32_t rgb = b->at(x, y) >> 8;
                    std::cout << (rgb == 0 ? '#' : rgb == 0x808080 ? 'o' : rgb == 0xC0C0C0 ? '.' : rgb == 0xFFFFFF ? ' '
                                  : rgb == 0xFFFF00 ? 'y' : rgb == 0x808000 ? 'Y' : rgb == 0x0000FF ? 'b'
                                  : rgb == 0x000080 ? 'B' : '?');
                }
                std::cout << "\n";
            }
        }
        return 0;
    }
    if (glyph_face != nullptr) {
        const auto where = inst->font(glyph_face, glyph_points);
        if (!where) {
            std::cerr << where.error() << "\n";
            return 1;
        }
        std::ifstream in(where->path, std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto font = onyx_font::font_factory::load_bitmap(bytes, where->index);
        int total = 0;
        for (const char ch : glyph_text) {
            const auto code = static_cast<std::uint8_t>(ch);
            const auto& sp = font.get_spacing(code);
            const int width = font.get_glyph(code).width();
            const int advance = sp.a_space.value_or(0) + (sp.b_space ? *sp.b_space : width) + sp.c_space.value_or(0);
            std::cout << "'" << ch << "' image " << width << " a=" << (sp.a_space ? std::to_string(*sp.a_space) : "-")
                      << " b=" << (sp.b_space ? std::to_string(*sp.b_space) : "-")
                      << " c=" << (sp.c_space ? std::to_string(*sp.c_space) : "-") << " advance " << advance << "\n";
            total += advance;
        }
        std::cout << "total " << total << ", average width " << font.get_metrics().avg_width << ", max width "
                  << font.get_metrics().max_width << "\n";
        return 0;
    }
    if (strings_of != nullptr) {
        const auto module = inst->module(strings_of);
        if (!module) {
            std::cerr << module.error() << "\n";
            return 1;
        }
        for (unsigned id = 0; id < 65536; ++id) {
            if (const auto s = module->string(static_cast<std::uint16_t>(id))) {
                std::cout << id << ": " << *s << "\n";
            }
        }
        return 0;
    }

    std::cout << "== Groups\n";
    for (const auto& ref : inst->groups()) {
        const auto g = load_grp(ref.path);
        if (!g) {
            std::cout << "Group" << ref.number << ": " << g.error() << "\n";
            continue;
        }
        std::cout << "Group" << ref.number << " \"" << g->name << "\" show=" << g->show << " normal=(" << g->normal.left
                  << "," << g->normal.top << ")-(" << g->normal.right << "," << g->normal.bottom << ")\n";
        for (const auto& slot : g->slots) {
            if (!slot) {
                std::cout << "    (empty slot)\n";
                continue;
            }
            std::cout << "    \"" << slot->name << "\" at " << slot->position.x << "," << slot->position.y << ": "
                      << slot->command << " (icon " << slot->icon_index << " of " << slot->icon_path << ", "
                      << slot->icon.width << "x" << slot->icon.height << ")"
                      << (slot->working_directory.empty() ? "" : " in " + slot->working_directory) << "\n";
        }
    }

    const auto progman = inst->module("PROGMAN.EXE");
    if (!progman) {
        std::cerr << progman.error() << "\n";
        return 1;
    }
    for (const std::uint16_t id : progman->ids(resource_kind::menu)) {
        std::cout << "== PROGMAN.EXE menu " << id << "\n";
        if (const auto menu = progman->menu(id)) {
            print_menu(*menu, 1);
        } else {
            std::cout << "  " << menu.error() << "\n";
        }
    }
    std::cout << "== Dialogs\n";
    print_dialogs(*progman, "PROGMAN.EXE");
    if (const auto shell = inst->module("SHELL.DLL")) {
        print_dialogs(*shell, "SHELL.DLL");
    }
    std::cout << "== PROGMAN.EXE strings\n";
    for (std::uint16_t id = 0; id < 512; ++id) {
        if (const auto s = progman->string(id)) {
            std::cout << "  " << id << ": " << *s << "\n";
        }
    }
    std::cout << "== PROGMAN.EXE icons: " << progman->icon_count() << "\n";

    if (const auto driver = inst->display_driver()) {
        std::cout << "== Display driver bitmaps\n";
        for (const std::uint16_t id : driver->ids(resource_kind::bitmap)) {
            const auto b = driver->bitmap(id);
            std::cout << "  " << id << ": " << (b ? std::to_string(b->width) + "x" + std::to_string(b->height) : b.error()) << "\n";
        }
        std::cout << "== Display driver cursors\n";
        for (const std::uint16_t id : driver->ids(resource_kind::cursor)) {
            const auto c = driver->cursor(id);
            std::cout << "  " << id << ": "
                      << (c ? std::to_string(c->image.width) + "x" + std::to_string(c->image.height) + " hot spot " +
                                  std::to_string(c->hot_x) + "," + std::to_string(c->hot_y)
                            : c.error())
                      << "\n";
        }
    } else {
        std::cout << "display driver: " << driver.error() << "\n";
    }

    std::cout << "== Fonts\n";
    for (const auto& [face, points] : {std::pair<const char*, int>{"System", 10}, {"Helv", 8}, {"MS Sans Serif", 8}}) {
        const auto f = inst->font(face, points);
        std::cout << "  " << face << " " << points << ": "
                  << (f ? f->path.filename().string() + " #" + std::to_string(f->index) + " \"" + f->face + "\" " +
                              std::to_string(f->point_size) + " pt, " + std::to_string(f->pixel_height) + " px"
                        : f.error())
                  << "\n";
    }
    return 0;
}
