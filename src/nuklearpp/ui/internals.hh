#pragma once

/**
 * @file internals.hh
 * @brief The toolkit context's parts, for the toolkit's own sources (and white-box tests): the containers being
 * built, the keyboard, the framed windows' tracker, the popup layer
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/file_selector.hh>
#include <nuklearpp/ui/property_grid.hh>
#include <nuklearpp/ui/tree.hh>
#include <nuklearpp/ui/widgets.hh>

#include <span>
#include <string>
#include <vector>

namespace nkx::ui {
    struct internal_access {
        static building_scopes& building(context& ui) noexcept { return ui.building(); }
        static const building_scopes& building(const context& ui) noexcept { return ui.building(); }
        static keyboard& keys(context& ui) noexcept { return ui.keys(); }
        static const keyboard& keys(const context& ui) noexcept { return ui.keys(); }
        static window_tracker& windows(context& ui) noexcept { return ui.windows(); }
        static const window_tracker& windows(const context& ui) noexcept { return ui.windows(); }
        static popup_layer& layer(context& ui) noexcept { return ui.layer(); }
        static const popup_layer& layer(const context& ui) noexcept { return ui.layer(); }

        // A list's, for its rows
        static list_state& state(list& l) noexcept { return l.state(); }
        static std::span<const float> widths(const list& l) noexcept { return l.widths(); }
        static float row_height(const list& l) noexcept { return l.row_height(); }
        static bool focused(const list& l) noexcept { return l.focused(); }
        static bool multi(const list& l) noexcept { return l.multi(); }

        // A property grid's, for its rows
        static property_grid_state& state(property_grid& g) noexcept { return g.state(); }
        static float row_height(const property_grid& g) noexcept { return g.row_height(); }
        static const float* ratios(const property_grid& g) noexcept { return g.ratios(); }
        static id identity(const property_grid& g) noexcept { return g.identity(); }
        static std::uint64_t section_key(const property_grid& g) noexcept { return g.section_key(); }
        static int section_depth(const property_grid& g) noexcept { return g.section_depth(); }

        // A file selector's directory as last read
        using file_entry = file_selector_state::entry;
        static std::vector<file_entry>& entries(file_selector_state& s) noexcept { return s.entries; }
        static bool& stale(file_selector_state& s) noexcept { return s.stale; }
        static int& sorted_column(file_selector_state& s) noexcept { return s.sorted_column; }
        static bool& sorted_ascending(file_selector_state& s) noexcept { return s.sorted_ascending; }
        static int& named_row(file_selector_state& s) noexcept { return s.named_row; }

        // A tree's rows as built last frame (white-box tests)
        static const std::vector<tree_state::row>& rows(const tree_state& s) noexcept { return s.rows; }
    };

    namespace internal {
        [[nodiscard]] inline building_scopes& building(context& ui) noexcept { return internal_access::building(ui); }
        [[nodiscard]] inline const building_scopes& building(const context& ui) noexcept {
            return internal_access::building(ui);
        }
        [[nodiscard]] inline keyboard& keyboard_of(context& ui) noexcept { return internal_access::keys(ui); }
        [[nodiscard]] inline const keyboard& keyboard_of(const context& ui) noexcept {
            return internal_access::keys(ui);
        }
        [[nodiscard]] inline window_tracker& windows(context& ui) noexcept { return internal_access::windows(ui); }
        [[nodiscard]] inline const window_tracker& windows(const context& ui) noexcept {
            return internal_access::windows(ui);
        }
        [[nodiscard]] inline popup_layer& layer(context& ui) noexcept { return internal_access::layer(ui); }
        [[nodiscard]] inline const popup_layer& layer(const context& ui) noexcept {
            return internal_access::layer(ui);
        }
    }
}
