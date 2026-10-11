/**
 * @file 15_mdi.cc
 * @brief Tutorial, chapter 15: an MDI area of document windows inside a framed window, with a Window menu
 *
 * See docs/tutorial/15-mdi.md.
 */

#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

#include <algorithm>
#include <string>
#include <vector>

namespace {
    constexpr nkx::ui::keys new_keys = "Ctrl+N";
    constexpr nkx::ui::keys cascade_keys = "Shift+F5";
    constexpr nkx::ui::keys tile_keys = "Shift+F4";

    // The application's documents: the MDI area shows one child window for each
    struct document {
        int key;            // the child's identity in the area
        std::string title;
        std::string text;
    };
}

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 15: MDI", .width = 800, .height = 560}) {
            for (int i = 0; i < 3; ++i) {
                new_document();
            }
            m_area.cascade(); // a layout command: applied when the area next ends (it needs the area's size)
        }

    protected:
        void build(nkx::context_ref ctx) override {
            nkx::ui::context& ui = toolkit();
            // The window's shortcuts, taken at the frame's top level: the keyboard may be in one of its children,
            // and has_keyboard(ui, name) counts those as the window's
            if (nkx::ui::has_keyboard(ui, "documents")) {
                shortcuts(ui);
            }
            // The frame's title shows the maximized child's: "Documents - [Untitled 2]"
            const std::string title = nkx::ui::mdi_title(m_area, "Documents");
            using nkx::ui::caption_buttons;
            constexpr auto buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
            nkx_ui_window(ui, "documents", m_frame,
                          {.title = title, .buttons = buttons, .menu_bar = true, .sizable = true}) {
                menu_bar(ui);
                area(ui, ctx);
            }
        }

    private:
        void shortcuts(nkx::ui::context& ui) {
            if (nkx::ui::take_key(ui, new_keys)) {
                new_document();
            }
            if (nkx::ui::take_key(ui, cascade_keys)) {
                m_area.cascade();
            }
            if (nkx::ui::take_key(ui, tile_keys)) {
                m_area.tile();
            }
        }

        void menu_bar(nkx::ui::context& ui) {
            // mdi_menubar leaves room at the bar's left for a maximized child's system box
            nkx_ui_menubar(ui, nkx::ui::mdi_menubar(m_area, {})) {
                nkx_ui_menu(ui, "&File") {
                    if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
                        new_document();
                    }
                    // Ctrl+F4 is the area's own key: the item only shows it
                    if (nkx::ui::menu_item(ui, "&Close\tCtrl+F4", {.disabled = m_area.active().empty()})) {
                        close_document(m_area.active());
                    }
                    nkx::ui::menu_separator(ui);
                    if (nkx::ui::menu_item(ui, "E&xit")) {
                        quit();
                    }
                }
                nkx_ui_menu(ui, "&Window") {
                    if (nkx::ui::menu_item(ui, "&Cascade", {.shortcut = cascade_keys})) {
                        m_area.cascade();
                    }
                    if (nkx::ui::menu_item(ui, "&Tile", {.shortcut = tile_keys})) {
                        m_area.tile();
                    }
                    if (nkx::ui::menu_item(ui, "Tile &Side by Side")) {
                        m_area.tile(nkx::ui::tile_mode::columns);
                    }
                    if (nkx::ui::menu_item(ui, "&Arrange Icons")) {
                        m_area.arrange_icons();
                    }
                    // A separator and the children, numbered, the active one checked
                    nkx::ui::mdi_window_list(ui, m_area);
                }
            }
        }

        void area(nkx::ui::context& ui, nkx::context_ref ctx) {
            // The area follows the application's list: new documents are opened, removed ones forgotten
            std::vector<nkx::id> ids;
            for (const document& d : m_documents) {
                ids.emplace_back(d.key);
            }
            m_area.sync(ids);

            using nkx::ui::caption_buttons;
            constexpr auto buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
            nkx_ui_mdi(ui, "area", m_area, {.background = nkx::color(96, 96, 104)}) {
                // Built back to front, in the area's order
                for (const nkx::id child : m_area.order()) {
                    document* d = find(child);
                    if (d == nullptr) {
                        continue;
                    }
                    nkx_ui_child(ui, child, {.title = d->title, .buttons = buttons, .system_box = true,
                                             .sizable = true, .minimize = nkx::ui::on_minimize::icon}) {
                        nkx_row(ui, nkx::remaining_height(ui), 1) {
                            nkx::edit(ctx, {.flags = nkx::edit_box}, d->text);
                        }
                    }
                    // A child's close (its button, its system menu, Ctrl+F4) is only reported: the application
                    // decides what it means
                    if (m_area.window(child).closed) {
                        close_document(child);
                    }
                }
            }
        }

        void new_document() {
            const int key = m_next++;
            m_documents.push_back({key, "Untitled " + std::to_string(key), "Document " + std::to_string(key) + "\n"});
        }

        /// Removes the document: the area stops building its child, and the next sync() forgets it
        void close_document(nkx::id child) {
            std::erase_if(m_documents, [&](const document& d) { return nkx::id(d.key) == child; });
        }

        [[nodiscard]] document* find(nkx::id child) {
            const auto it =
                std::ranges::find_if(m_documents, [&](const document& d) { return nkx::id(d.key) == child; });
            return it != m_documents.end() ? &*it : nullptr;
        }

        std::vector<document> m_documents;
        int m_next = 1;
        nkx::ui::mdi_state m_area;   // the children's places, their order, the active one: the application's
        nkx::ui::window_state m_frame{.bounds = {10, 10, 780, 540}};
};

SDLPP_MAIN(chapter_app)
