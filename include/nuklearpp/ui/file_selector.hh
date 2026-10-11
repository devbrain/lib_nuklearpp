#pragma once

/**
 * @file file_selector.hh
 * @brief A file selector: a modal dialog over std::filesystem, built from the toolkit's parts.
 *
 * It has a path bar with Up, a sortable list of the directory (directories first, in brackets), a name field, a file
 * type drop-down when filters are given, and OK and Cancel. Double-clicking (or Enter on) a directory enters it, on a
 * file chooses it. The name field follows the file selected in the list; typing a pattern with `*` or `?` in it and
 * pressing OK filters the list by it.
 *
 * It opens in the directory it was last in (its state is pinned in the context under its name), else
 * file_selector_options::start, else the root, else the current directory. With a root it can't go above it. It
 * only reads directories: it never writes.
 *
 * @code
 * if (auto path = nkx::ui::file_selector(ui, "open", open_shown,
 *                                        {.title = "Open", .filters = {{"Images", "*.png;*.jpg"}, {"All", "*.*"}}})) {
 *     load(*path);
 * }
 * @endcode
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/widgets.hh>

#include <nuklearpp_ui_export.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nkx::ui {
    /// A file type of the selector's drop-down.
    struct file_filter {
        std::string label;    ///< The text shown in the drop-down ("Images").
        /// Its patterns, separated by `;` ("*.png;*.jpg"): `*` and `?` wildcards, matched ignoring case (see
        /// matches_patterns()).
        std::string patterns;
    };

    /// file_selector()'s options.
    struct file_selector_options {
        std::string_view title{"Open"};              ///< The dialog's caption.
        std::vector<file_filter> filters{};          ///< The file types, the first selected at first; empty: all files.
        bool directories_only{false};                ///< Choose a directory: the list shows directories only, and OK
                                                     ///< chooses the one shown (or the one named in the field).
        bool must_exist{true};                       ///< False: a name that doesn't exist can be chosen too (Save).
        /// Where it opens the first time; default: `root` if given, else the current directory.
        std::optional<std::filesystem::path> start{};
        std::optional<std::filesystem::path> root{};  ///< It can't go above this directory; default: no limit.
        nkx::size size{560, 420};                    ///< The dialog's outer size when it opens (pixels).
    };

    /// A file selector's state: pinned in the context under the selector's name, so it reopens where it was.
    struct file_selector_state {
        std::filesystem::path directory; ///< The directory shown.
        std::string name;              ///< The name field's text.
        int filter{0};                 ///< The selected file type: an index into file_selector_options::filters.
        /// A pattern typed in the name field ("*.txt"); it replaces the file type's patterns until another type is
        /// chosen. Empty: the type's.
        std::string pattern;
        list_state list;               ///< The directory list's state (selection, focused row, sort, scroll).

      private:
        friend struct internal_access;
        // The directory as last read (the selector's own; the toolkit's sources reach it through internal_access)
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
        int named_row{-1};             ///< The focused row the name field last followed.
    };

    /**
     * @brief A file selector: a modal dialog shown while `open` is true.
     *
     * Call it every frame, at the frame's top level as other modals. OK with a file name (or a file activated in the
     * list) chooses it: the path is returned and `open` set to false. Cancel, Escape and the close button set `open`
     * to false and return nothing.
     *
     * @param ui The toolkit context.
     * @param name The selector's name: its dialog's and its state's identity.
     * @param[in,out] open Whether it is shown.
     * @param options Its options.
     * @return The path chosen in this frame (lexically normal, inside the root), else nullopt.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<std::filesystem::path>
    file_selector(context& ui, std::string_view name, bool& open, const file_selector_options& options = {});

    /**
     * @brief The state of a file selector (where it is, what it shows), pinned in the context.
     * @param ui The toolkit context.
     * @param name The selector's name.
     * @return The state; the reference stays valid while the context lives (until context::forget()).
     */
    [[nodiscard]] NKX_UI_EXPORT file_selector_state& file_selector_state_of(context& ui, std::string_view name);

    /**
     * @brief Whether a file name matches one of a filter's patterns, ignoring case.
     * @param patterns Patterns separated by `;` ("*.png;*.jpg"), with `*` and `?` wildcards; "*.*" and "*" match
     * every file, as in Windows.
     * @param file The file name.
     * @return True if `file` matches one of `patterns`.
     */
    [[nodiscard]] NKX_UI_EXPORT bool matches_patterns(std::string_view patterns, std::string_view file);
}
