/**
 * @file file_selector.cc
 * @brief The file selector
 */

#include <nuklearpp/ui/file_selector.hh>

#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/dialog.hh>
#include <nuklearpp/ui/keyboard.hh>

#include "internals.hh"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <stdexcept>
#include <system_error>

namespace nkx::ui {
    namespace {
        // Nuklear's text is UTF-8. A path's string() and its constructor from a char string use the native narrow
        // encoding instead, on Windows the ANSI code page: names and typed text cross through these two.
        [[nodiscard]] std::string utf8_text(const std::filesystem::path& path) {
            const std::u8string text = path.u8string();
            return {text.begin(), text.end()};
        }

        [[nodiscard]] std::filesystem::path path_of(std::string_view utf8) {
            return std::filesystem::path(
                std::u8string_view(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
        }

        [[nodiscard]] char lower(char c) {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        /// '*' any run, '?' one character, ignoring case
        [[nodiscard]] bool wildcard(std::string_view p, std::string_view s) {
            if (p.empty()) {
                return s.empty();
            }
            if (p[0] == '*') {
                for (std::size_t i = 0; i <= s.size(); ++i) {
                    if (wildcard(p.substr(1), s.substr(i))) {
                        return true;
                    }
                }
                return false;
            }
            return !s.empty() && (p[0] == '?' || lower(p[0]) == lower(s[0])) && wildcard(p.substr(1), s.substr(1));
        }

        [[nodiscard]] std::string size_text(std::uintmax_t bytes) {
            if (bytes < 1024) {
                return std::to_string(bytes) + " B";
            }
            if (bytes < 1024 * 1024) {
                return std::to_string((bytes + 512) / 1024) + " KB";
            }
            return std::to_string((bytes + 512 * 1024) / (1024 * 1024)) + " MB";
        }

        [[nodiscard]] std::pair<std::string, long long> time_of(const std::filesystem::directory_entry& e) {
            std::error_code ec;
            const auto ft = e.last_write_time(ec);
            if (ec) {
                return {"", 0};
            }
            // In the local time zone (by std::chrono); without a time zone database, in UTC
            const auto sys = std::chrono::floor<std::chrono::minutes>(std::chrono::file_clock::to_sys(ft));
            const long long t = std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
            try {
                return {std::format("{:%Y-%m-%d %H:%M}", std::chrono::current_zone()->to_local(sys)), t};
            } catch (const std::runtime_error&) {
                return {std::format("{:%Y-%m-%d %H:%M}", sys), t};
            }
        }

        /// `dir` is `root` or under it
        [[nodiscard]] bool within(const std::filesystem::path& dir, const std::optional<std::filesystem::path>& root) {
            if (!root) {
                return true;
            }
            const std::filesystem::path r = root->lexically_normal();
            const std::filesystem::path rel = dir.lexically_normal().lexically_relative(r);
            return !rel.empty() && *rel.begin() != "..";
        }

        void read(file_selector_state& s, const file_selector_options& o) {
            internal_access::entries(s).clear();
            const std::string patterns = !s.pattern.empty() ? s.pattern
                                         : o.filters.empty() ? std::string("*")
                                                          : o.filters[static_cast<std::size_t>(
                                                                std::clamp(s.filter, 0, static_cast<int>(o.filters.size()) - 1))]
                                                                .patterns;
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(
                     s.directory, std::filesystem::directory_options::skip_permission_denied, ec)) {
                std::error_code ignored;
                const bool dir = e.is_directory(ignored);
                const std::string name = utf8_text(e.path().filename());
                if (!dir && (o.directories_only || !matches_patterns(patterns, name))) {
                    continue;
                }
                const auto [modified, time] = time_of(e);
                internal_access::entries(s).push_back({.name = name, .directory = dir,
                                     .size = dir ? 0 : e.file_size(ignored), .modified = modified, .time = time});
            }
            internal_access::stale(s) = false;
            s.list.selection.clear();
            s.list.focus_row = -1;
        }

        void sort(file_selector_state& s) {
            const int column = std::max(0, s.list.sort_column);
            const bool up = s.list.sort_ascending;
            internal_access::sorted_column(s) = s.list.sort_column;
            internal_access::sorted_ascending(s) = up;
            // The selection and the focused row stay on their entries, by name
            auto& entries = internal_access::entries(s);
            const auto name_at = [&](int i) {
                return i >= 0 && static_cast<std::size_t>(i) < entries.size() ? entries[static_cast<std::size_t>(i)].name
                                                                             : std::string();
            };
            std::vector<std::string> selected;
            for (const int i : s.list.selection) {
                selected.push_back(name_at(i));
            }
            const std::string focused = name_at(s.list.focus_row);
            std::ranges::stable_sort(entries, [&](const internal_access::file_entry& a, const internal_access::file_entry& b) {
                if (a.directory != b.directory) {
                    return a.directory; // directories first, whatever the order
                }
                const auto by = [&](const auto& x, const auto& y) { return up ? x < y : y < x; };
                switch (column) {
                    case 1: return a.size != b.size ? by(a.size, b.size) : a.name < b.name;
                    case 2: return a.time != b.time ? by(a.time, b.time) : a.name < b.name;
                    default: {
                        std::string x = a.name, y = b.name;
                        std::ranges::transform(x, x.begin(), lower);
                        std::ranges::transform(y, y.begin(), lower);
                        return by(x, y);
                    }
                }
            });
            const auto index_of = [&](const std::string& n) {
                const auto it = std::ranges::find(entries, n, &internal_access::file_entry::name);
                return n.empty() || it == entries.end() ? -1 : static_cast<int>(it - entries.begin());
            };
            s.list.selection.clear();
            for (const std::string& n : selected) {
                if (const int i = index_of(n); i >= 0) {
                    s.list.selection.push_back(i);
                }
            }
            std::ranges::sort(s.list.selection);
            s.list.focus_row = index_of(focused);
            s.list.anchor = s.list.focus_row; // (a single selection's)
            internal_access::named_row(s) = s.list.focus_row; // (a sort moves no focus: the name field stays)
        }

        void enter(file_selector_state& s, const std::filesystem::path& dir) {
            s.directory = dir.lexically_normal();
            internal_access::stale(s) = true;
        }
    }

    bool matches_patterns(std::string_view patterns, std::string_view file) {
        std::size_t from = 0;
        while (from <= patterns.size()) {
            const std::size_t semi = patterns.find(';', from);
            std::string_view p = patterns.substr(from, semi == std::string_view::npos ? std::string_view::npos
                                                                                       : semi - from);
            while (!p.empty() && p.front() == ' ') {
                p.remove_prefix(1);
            }
            if (p == "*.*" || p == "*") {
                return true;
            }
            if (!p.empty() && wildcard(p, file)) {
                return true;
            }
            if (semi == std::string_view::npos) {
                break;
            }
            from = semi + 1;
        }
        return false;
    }

    file_selector_state& file_selector_state_of(context& ui, std::string_view name) {
        return ui.keep<file_selector_state>("##nkx.files." + std::string(name));
    }

    std::optional<std::filesystem::path> file_selector(context& ui, std::string_view name, bool& open,
                                                       const file_selector_options& o) {
        if (!open) {
            return std::nullopt;
        }
        file_selector_state& s = file_selector_state_of(ui, name);
        if (s.directory.empty()) {
            std::error_code ec;
            enter(s, o.start ? *o.start : o.root ? *o.root : std::filesystem::current_path(ec));
        }
        if (!within(s.directory, o.root)) {
            enter(s, *o.root);
        }
        // Read again (then sorted), or sorted again when the sort changed: a header click, or the application set
        // `list.sort_column` / `sort_ascending`
        if (internal_access::stale(s)) {
            read(s, o);
            sort(s);
        } else if (s.list.sort_changed || s.list.sort_column != internal_access::sorted_column(s) ||
                   s.list.sort_ascending != internal_access::sorted_ascending(s)) {
            sort(s);
        }

        std::optional<std::filesystem::path> chosen;
        const std::string window = "##nkx.files." + std::string(name);
        nk_context* ctx = ui.native();
        // (it starts in the name field, as Windows' do)
        nkx_ui_dialog(ui, window, open, {.size = o.size, .title = o.title, .initial_focus = window + ".name"}) {
            // The path bar: Up, and where it is
            const bool at_root = o.root && s.directory.lexically_normal() == o.root->lexically_normal();
            const float ratios[2] = {0.18f, 0.82f};
            nk_layout_row(ctx, NK_DYNAMIC, 28, 2, ratios);
            if (button(ui, "&Up", {.is_default = false, .disabled = at_root || !s.directory.has_parent_path() ||
                                                                 s.directory == s.directory.root_path(),
                                   .tab_stop = false, .identity = {}, .focus_on_click = false})) {
                // (a toolbar's: Tab passes it, a click leaves the focus where it is)
                enter(s, s.directory.parent_path());
            }
            nkx::label(ui, utf8_text(s.directory));

            // The directory: a sortable list, directories first
            const float below = 3 * (28 + ctx->style.window.spacing.y) + ctx->style.window.padding.y;
            // (the size and time columns as wide as their widest texts in the font, with room around them)
            const float size_w = std::max(80.0f, nkx::text_width(ui.ref(), "1023 MB") + 16);
            const float time_w = nkx::text_width(ui.ref(), "0000-00-00 00:00") + 16;
            nkx_ui_list(ui, window + ".list", s.list, static_cast<int>(internal_access::entries(s).size()),
                        {.height = std::max(60.0f, remaining_height(ui) - below), .row_height = 0,
                         .columns = {{"Name", 0}, {"Size", size_w}, {"Modified", time_w}}, .multi = false}) {
                for (const int i : visible_rows(ui)) {
                    const auto& e = internal_access::entries(s)[static_cast<std::size_t>(i)];
                    const std::string label = e.directory ? "[" + e.name + "]" : e.name;
                    const std::string size = e.directory ? std::string() : size_text(e.size);
                    const list_row_result r = list_row(ui, i, {label, size, e.modified});
                    if (r.clicked && !e.directory) {
                        s.name = e.name; // a file clicked: its name in the field
                    }
                }
            }
            // The name field follows the row the keyboard (or the mouse) moves to and selects: a file's name
            if (const int row = s.list.focus_row; row != internal_access::named_row(s)) {
                internal_access::named_row(s) = row;
                if (row >= 0 && static_cast<std::size_t>(row) < internal_access::entries(s).size() &&
                    !internal_access::entries(s)[static_cast<std::size_t>(row)].directory &&
                    std::ranges::find(s.list.selection, row) != s.list.selection.end()) {
                    s.name = internal_access::entries(s)[static_cast<std::size_t>(row)].name;
                }
            }
            if (s.list.activated && *s.list.activated < static_cast<int>(internal_access::entries(s).size())) {
                const auto& e = internal_access::entries(s)[static_cast<std::size_t>(*s.list.activated)];
                if (e.directory) {
                    enter(s, s.directory / path_of(e.name));
                } else {
                    chosen = s.directory / path_of(e.name);
                }
            }

            // The name, the file type
            const float name_ratios[2] = {0.18f, 0.82f};
            nk_layout_row(ctx, NK_DYNAMIC, 28, 2, name_ratios);
            label(ui, o.directories_only ? "&Folder:" : "&Name:");
            (void)edit(ui, window + ".name", s.name);
            if (!o.filters.empty()) {
                std::vector<std::string> labels;
                for (const file_filter& f : o.filters) {
                    labels.push_back(f.label);
                }
                nk_layout_row(ctx, NK_DYNAMIC, 28, 2, name_ratios);
                label(ui, "&Type:");
                if (combo_box(ui, window + ".type", s.filter, labels)) {
                    s.pattern.clear();
                    internal_access::stale(s) = true;
                }
            }

            switch (dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1}).value_or(-1)) {
                case 0: {
                    const std::string typed = s.name;
                    if (typed.find_first_of("*?") != std::string::npos) {
                        // A pattern: the files it matches, until another type is chosen
                        s.pattern = typed;
                        s.name.clear();
                        internal_access::stale(s) = true;
                        break;
                    }
                    const std::filesystem::path target = typed.empty() ? s.directory : s.directory / path_of(typed);
                    std::error_code ec;
                    if (!typed.empty() && std::filesystem::is_directory(target, ec) && !o.directories_only) {
                        if (within(target, o.root)) {
                            enter(s, target); // a directory named: into it
                        }
                        s.name.clear();
                    } else if (o.directories_only) {
                        if (std::filesystem::is_directory(target, ec) && within(target, o.root)) {
                            chosen = target.lexically_normal();
                        }
                    } else if (!typed.empty() && within(target.lexically_normal().parent_path(), o.root) &&
                               (!o.must_exist || std::filesystem::exists(target, ec))) {
                        chosen = target.lexically_normal(); // a file in the root, as typed ("../x" can't leave it)
                    }
                    break;
                }
                case 1: open = false; break;
                default: break;
            }
        }
        if (chosen) {
            open = false;
        }
        return chosen;
    }
}
