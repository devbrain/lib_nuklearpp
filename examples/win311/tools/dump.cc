/**
 * @file dump.cc
 * @brief win311_dump: prints what the playground reads from a Windows 3.x installation (groups, Program
 * Manager's menus, dialogs and strings, the display driver's bitmaps and cursors, the dialog and system fonts)
 *
 * Usage: win311_dump [WINDOWS directory]   (default: $NKX_WIN311_DIR)
 */

#include "res/installation.hh"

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

    void print_dialogs(const ne_module& m, const char* module_name) {
        for (const std::uint16_t id : m.ids(resource_kind::dialog)) {
            const auto d = m.dialog(id);
            if (!d) {
                std::cout << module_name << " dialog " << id << ": " << d.error() << "\n";
                continue;
            }
            std::cout << module_name << " dialog " << id << " \"" << d->caption << "\" " << d->width << "x"
                      << d->height << " du, font " << (d->font_name.empty() ? "System" : d->font_name) << " "
                      << d->point_size << "\n";
            for (const auto& c : d->controls) {
                std::cout << "    " << kind_name(c.kind) << (c.class_name.empty() ? "" : "(" + c.class_name + ")")
                          << " #" << c.id << " at " << c.x << "," << c.y << " " << c.width << "x" << c.height
                          << " \"" << c.text << "\"\n";
            }
        }
    }
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : std::getenv("NKX_WIN311_DIR");
    if (dir == nullptr) {
        std::cerr << "usage: win311_dump <WINDOWS directory> (or set NKX_WIN311_DIR)\n";
        return 2;
    }
    auto inst = installation::open(dir);
    if (!inst) {
        std::cerr << inst.error() << "\n";
        return 1;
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
