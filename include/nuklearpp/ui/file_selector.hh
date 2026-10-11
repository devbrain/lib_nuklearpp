#pragma once

/**
 * @file file_selector.hh
 * @brief A file selector (docs/design/toolkit.md §7.5): a modal dialog over std::filesystem, built from the
 * toolkit's parts: a path bar with Up, a sortable list view of the directory (directories first), a name field, a
 * file type drop-down, OK and Cancel
 *
 * It opens in the directory it was last in (kept for the context: pinned state), else the given one, else the
 * current directory. With a root it can't go above it. It reads directories only: it never writes.
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/widgets.hh>

#include <nuklearpp_ui_export.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nkx::ui {
    /// A file type: its label and its patterns ("*.png;*.jpg"; '*' and '?' wildcards, ignoring case)
    struct file_filter {
        std::string label;
        std::string patterns;
    };

    struct file_selector_options {
        std::string_view title{"Open"};
        std::vector<file_filter> filters{};          ///< empty: all files
        bool directories_only{false};                ///< choose a directory (OK chooses the one shown)
        bool must_exist{true};                       ///< false: a name not there is chosen too (Save)
        std::optional<std::filesystem::path> start{}; ///< where it opens the first time; default: the current directory
        std::optional<std::filesystem::path> root{};  ///< it can't go above this directory
        nkx::size size{560, 420};
    };

    /// A file selector's state: kept for the context (pinned) under its name, so it reopens where it was
    struct file_selector_state {
        std::filesystem::path directory;
        std::string name;              ///< the name field
        int filter{0};
        std::string pattern;           ///< typed in the name field ("*.txt"); it replaces the type's until it changes
        list_state list;

      private:
        friend struct internal_access;
        // The directory as last read (§29.7: the selector's)
        struct entry {
            std::string name;
            bool directory{false};
            std::uintmax_t size{0};
            std::string modified;      ///< "2026-10-05 14:30"
            long long time{0};         ///< for sorting
        };
        std::vector<entry> entries;
        bool stale{true};              ///< to be read again
        // The order the entries are in: sorted again when `list`'s differs (a header click, or the application's)
        int sorted_column{-1};
        bool sorted_ascending{true};
        int named_row{-1};             ///< the focused row the name field last followed (§31.9)
    };

    /**
     * A file selector, a modal dialog shown while `open`: the path chosen on OK, else nullopt (Cancel and Escape
     * set `open` to false). At the frame's top level, as other modals.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<std::filesystem::path>
    file_selector(context& ui, std::string_view name, bool& open, const file_selector_options& options = {});

    /// The state of file selector `name` (where it is, what it shows)
    [[nodiscard]] NKX_UI_EXPORT file_selector_state& file_selector_state_of(context& ui, std::string_view name);

    /// True if `file` matches one of `patterns` ("*.png;*.jpg"; "*.*" and "*" match every file), ignoring case
    [[nodiscard]] NKX_UI_EXPORT bool matches_patterns(std::string_view patterns, std::string_view file);
}
