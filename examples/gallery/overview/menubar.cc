/**
 * @file menubar.cc
 * @brief The overview's menubar and its About popup
 */

#include "overview/tabs.hh"

#include <initializer_list>

namespace gallery::overview {
    namespace {
        /// One section of the ADVANCED menu's accordion: open while it is the current section
        template<typename Body>
        void accordion_section(nkx::context_ref ctx, menubar::accordion& current, menubar::accordion section,
                               const char* title, Body&& body) {
            bool open = current == section;
            nkx_bool_tree(ctx, nkx::tree_kind::tab, open, title) {
                current = section;
                body();
            }
            if (!open && current == section) {
                current = menubar::accordion::none;
            }
        }
    }

    void menubar::draw(nkx::context_ref ctx, settings& s) {
        if (!s.show_menu) {
            return;
        }
        nkx_menubar(ctx) {
            nkx_row(ctx, 25, nkx::px(45), nkx::px(80), nkx::px(70), nkx::px(70), nkx::px(70)) {
                nkx_menu(ctx, {120, 200}, "MENU") {
                    nkx_grid(ctx, 25, 1) {
                        if (nkx::menu_item(ctx, "Hide")) {
                            s.show_menu = false;
                        }
                        if (nkx::menu_item(ctx, "About")) {
                            s.show_about = true;
                        }
                        nkx::progress(ctx, {.editable = true}, menu_progress, 100);
                        nkx::slider(ctx, menu_slider, 0, 16, 1);
                        nkx::checkbox(ctx, menu_check, "check");
                    }
                }

                nkx_menu(ctx, {200, 600}, "ADVANCED") {
                    auto items = [&ctx](std::initializer_list<const char*> names) {
                        nkx_grid(ctx, 0, 1) {
                            for (const char* name : names) {
                                (void)nkx::menu_item(ctx, name);
                            }
                        }
                    };
                    accordion_section(ctx, advanced, accordion::file, "FILE", [&] {
                        items({"New", "Open", "Save", "Close", "Exit"});
                    });
                    accordion_section(ctx, advanced, accordion::edit, "EDIT", [&] {
                        items({"Copy", "Delete", "Cut", "Paste"});
                    });
                    accordion_section(ctx, advanced, accordion::view, "VIEW", [&] {
                        items({"About", "Options", "Customize"});
                    });
                    accordion_section(ctx, advanced, accordion::chart, "CHART", [&] {
                        static constexpr std::array values{26.0f, 13.0f, 30.0f, 15.0f, 25.0f, 10.0f,
                                                           20.0f, 40.0f, 12.0f, 8.0f, 22.0f, 28.0f};
                        nkx_row(ctx, 150, 1) {
                            nkx::chart(ctx, nkx::columns(values, {.min = 0, .max = 50}));
                        }
                    });
                }

                nkx::progress(ctx, {.editable = true}, bar_progress, 100);
                nkx::slider(ctx, bar_slider, 0, 16, 1);
                nkx::checkbox(ctx, bar_check, "check");
            }
        }
    }

    void about_popup(nkx::context_ref ctx, settings& s) {
        nkx_popup(ctx, {.flags = nkx::popup_flags::title | nkx::popup_flags::closable}, s.show_about, "About",
                  {20, 100, 300, 190}) {
            nkx_grid(ctx, 20, 1) {
                nkx::label(ctx, "Nuklear");
                nkx::label(ctx, "By Micha Mettke");
                nkx::label(ctx, "nuklear is licensed under the public domain License.");
            }
        }
    }
}
