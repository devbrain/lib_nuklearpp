#pragma once

/**
 * @file layout.hh
 * @brief The overview's "Layout" tab: one section per layout tool, as in overview.c (plus a list view)
 */

#include <nuklearpp/nuklearpp.hh>

#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace gallery::overview::layout {
    /// "Widget": every way to lay out a row, and free placement in a space
    void widget_section(nkx::context_ref ctx);

    /// "Group": a group whose flags and size are edited above it
    struct group_section {
        bool titlebar{false};
        bool border{true};
        bool no_scrollbar{false};
        int width{320};
        int height{200};
        std::array<bool, 16> selected{};

        void draw(nkx::context_ref ctx);
    };

    /// "Tree": selectable tree elements; selecting a parent selects its children
    struct tree_section {
        bool root_selected{false};
        std::array<bool, 8> children_selected{};   ///< the first one is "Node"
        std::array<bool, 4> grandchildren_selected{}; ///< under "Node"

        void draw(nkx::context_ref ctx);
    };

    /// "Notebook": tabs made of buttons over a page
    struct notebook_section {
        std::size_t current{0};

        void draw(nkx::context_ref ctx);
    };

    /// "Simple": two scrolling groups side by side
    void simple_section(nkx::context_ref ctx);

    /// "Complex": six groups placed in a space
    struct complex_section {
        std::array<bool, 32> left{};
        std::array<bool, 4> top{};
        std::array<bool, 4> center{};
        std::array<bool, 4> bottom{};

        void draw(nkx::context_ref ctx);
    };

    /// "Splitter": three tiles, resized with sliders or by dragging the space between them
    struct splitter_section {
        float vertical_a{100}, vertical_b{100}, vertical_c{100};
        float horizontal_a{100}, horizontal_b{100}, horizontal_c{100};

        void draw(nkx::context_ref ctx);
    };

    /// "List View" (not in overview.c): nkx::list_view over 100,000 rows, with clicks read through nkx::clicked
    struct list_view_section {
        std::size_t selected{0};
        std::pair<std::size_t, std::size_t> shown{0, 0}; ///< first row and count built last frame
        std::string status{"Double-click or right-click a row"};

        void draw(nkx::context_ref ctx);
    };

    /// The whole tab
    struct tab {
        group_section group;
        tree_section tree;
        notebook_section notebook;
        complex_section complex;
        splitter_section splitter;
        list_view_section list_view;

        void draw(nkx::context_ref ctx);
    };
}
