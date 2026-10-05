#pragma once

/**
 * @file windows.hh
 * @brief The layout demo's windows: each one owns its state and builds itself
 *
 * They share one setting, the heading color, which the Style window changes to suit the skin.
 */

#include <nuklearpp/nuklearpp.hh>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace layout_demo {
    constexpr auto window_style = nkx::window_flags::border | nkx::window_flags::movable |
                                  nkx::window_flags::scalable | nkx::window_flags::minimizable |
                                  nkx::window_flags::title;

    /// A section heading: one line in the accent color
    inline void heading(nkx::context_ref ctx, struct nk_color accent, const char* text) {
        nkx_row(ctx, 22, 1) {
            nkx::label(ctx, {.color = accent}, text);
        }
    }

    /// "Rows & widths": rows, widths, column lists, spacing, the minimum row height
    struct rows_window {
        float volume{40.0f};

        void draw(nkx::context_ref ctx, struct nk_color accent);
    };

    /// "Groups": a sidebar and a titled group side by side, and a scrolled group whose scroll offset you own
    struct groups_window {
        std::size_t selected{0};
        nk_scroll log_scroll{}; ///< a scrolled group's position lives here, so it must outlive the frame
        std::vector<std::string> log_lines{"Started", "Loaded settings", "Ready"};

        void draw(nkx::context_ref ctx, struct nk_color accent);
    };

    /// "Cards": groups made in a loop
    struct cards_window {
        std::array<std::size_t, 6> progress{10, 25, 40, 55, 70, 85};

        void draw(nkx::context_ref ctx, struct nk_color accent);
    };

    /// "Layout space": a tiny node editor, nodes placed and dragged in an nkx::space
    struct space_window {
        struct node {
            const char* name;
            struct nk_rect bounds; ///< in layout space coordinates
        };

        struct link {
            std::size_t from;
            std::size_t to;
        };

        std::array<node, 3> nodes{{
            {"Input", {15, 20, 130, 90}},
            {"Process", {130, 125, 130, 90}},
            {"Output", {245, 235, 130, 90}},
        }};
        std::array<link, 2> links{{{0, 1}, {1, 2}}};
        struct nk_vec2 mouse_in_space{0, 0};

        void draw(nkx::context_ref ctx, struct nk_color accent);
    };

    /// "Style": a skin, temporary overrides, disabled widgets
    struct style_window {
        enum class skin { none, retro, standard };

        bool can_save{true};
        skin skin_request{skin::none}; ///< a skin button was clicked: applied at the start of the next frame

        /// Applies a requested skin, then builds the window; `accent` follows the skin
        void draw(nkx::context_ref ctx, struct nk_color& accent);
    };
}
