#pragma once

/**
 * @file toolkit.hh
 * @brief "Toolkit": the toolkit's menus (docs/design/toolkit.md) with the default painter: a menu bar with
 * shortcuts, check and radio marks, grayed items and a submenu; a context menu; an application popup; a message box
 * and a dialog; a toolbar, tabs, a list view, a splitter and a status bar; framed windows, a bar and an MDI area
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <string>
#include <vector>

namespace gallery {
    class toolkit_window {
        public:
            /// The window; its popup's content comes after every window (popup())
            void draw(nkx::ui::context& ui, bool& open);
            /// What belongs at the frame's top level, after every window: the popup, the dialog, the message box
            void top_level(nkx::ui::context& ui);

        private:
            void menus_page(nkx::ui::context& ui);
            void list_page(nkx::ui::context& ui);
            void splitter_page(nkx::ui::context& ui);
            void tree_page(nkx::ui::context& ui);
            void properties_page(nkx::ui::context& ui);
            void windows_page(nkx::ui::context& ui);
            /// The Windows page's framed windows and bar (at the frame's top level)
            void windows(nkx::ui::context& ui);

            struct row {
                std::string name;
                int size;
                std::string type;
            };
            std::vector<row> m_rows;
            std::string m_last{"(nothing chosen yet)"};
            bool m_wrap{true};
            bool m_status_bar{false};
            int m_zoom{100};
            struct nk_colorf m_color{0.25f, 0.5f, 0.8f, 1.0f};
            bool m_asking{false};
            bool m_dialog{false};
            std::string m_name{"notes.txt"};
            std::string m_edited;
            std::vector<std::string> m_kinds{"Document", "Picture", "Sound", "Spreadsheet", "Program", "Folder"};
            int m_kind{0};
            nkx::ui::tree_state m_tree;
            std::vector<std::string> m_sources{"main.cc", "app.cc", "app.hh", "theme.cc"}; ///< the tree's src files
            float m_spacing{1.0f};
            bool m_opening{false};
            // The Windows page's
            bool m_notes_open{false};
            bool m_documents_open{false};
            bool m_bar_open{false};
            nkx::ui::window_state m_notes{.bounds = {120, 120, 300, 200}};
            nkx::ui::window_state m_documents{.bounds = {200, 80, 480, 360}};
            nkx::ui::mdi_state m_mdi;
            /// The area's children, by name (their identities)
            std::vector<std::string> m_documents_names{"Document 1", "Document 2"};
            int m_next_document{3};
    };
}
