#pragma once

/**
 * @file toolkit.hh
 * @brief "Toolkit": the toolkit's menus (docs/design/toolkit.md) with the default painter: a menu bar with
 * shortcuts, check and radio marks, grayed items and a submenu; a context menu; an application popup; a message box
 * and a dialog; a toolbar, tabs, a list view, a splitter and a status bar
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

            struct row {
                std::string name;
                int size;
                std::string type;
            };
            std::vector<row> m_rows;
            int m_sorted_by{-1};
            bool m_sorted_ascending{true};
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
    };
}
