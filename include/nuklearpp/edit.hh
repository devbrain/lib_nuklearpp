//
// Created by igor on 04/10/2026.
//

#pragma once

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    // =========================================================================
    // Flags, filters, options, result
    // =========================================================================

    /// Text field behavior (Nuklear's nk_edit_flags); usually start from a preset: nkx::edit_field | ...
    enum class edit_flags : nk_flags {
        read_only            = NK_EDIT_READ_ONLY,            ///< shows the text, can't be changed
        auto_select          = NK_EDIT_AUTO_SELECT,          ///< selects all the text when the field gets focus
        commit_on_enter      = NK_EDIT_SIG_ENTER,            ///< Enter commits (edit_result::committed) instead of a newline; the field keeps the keyboard
        allow_tab            = NK_EDIT_ALLOW_TAB,            ///< Tab inserts a tab
        no_cursor            = NK_EDIT_NO_CURSOR,            ///< no visible cursor; typing appends
        selectable           = NK_EDIT_SELECTABLE,           ///< text can be selected with mouse and keys
        clipboard            = NK_EDIT_CLIPBOARD,            ///< copy, cut and paste
        ctrl_enter_newline   = NK_EDIT_CTRL_ENTER_NEWLINE,   ///< multi-line: Ctrl+Enter inserts a newline
        no_horizontal_scroll = NK_EDIT_NO_HORIZONTAL_SCROLL, ///< text doesn't scroll sideways
        always_insert_mode   = NK_EDIT_ALWAYS_INSERT_MODE,   ///< no vi-like view/replace modes
        multiline            = NK_EDIT_MULTILINE,            ///< several lines
        goto_end_on_activate = NK_EDIT_GOTO_END_ON_ACTIVATE  ///< the cursor goes to the end when focused
    };

    NKX_DECLARE_FLAGS(edit_flags);

    /// Nuklear's presets
    inline constexpr flags <edit_flags> edit_simple = edit_flags::always_insert_mode;
    inline constexpr flags <edit_flags> edit_field = edit_simple | edit_flags::selectable | edit_flags::clipboard;
    inline constexpr flags <edit_flags> edit_box = edit_flags::always_insert_mode | edit_flags::selectable |
                                                   edit_flags::multiline | edit_flags::allow_tab |
                                                   edit_flags::clipboard;
    inline constexpr flags <edit_flags> edit_editor = edit_flags::selectable | edit_flags::multiline |
                                                      edit_flags::allow_tab | edit_flags::clipboard;

    /// Which characters may be typed: Nuklear's filters, or any function of this signature (lambdas without captures
    /// convert): `[](const nk_text_edit*, nk_rune c) -> nk_bool { return c != ' '; }`
    namespace filter {
        inline constexpr nk_plugin_filter any = nk_filter_default;
        inline constexpr nk_plugin_filter ascii = nk_filter_ascii;
        inline constexpr nk_plugin_filter floating = nk_filter_float;
        inline constexpr nk_plugin_filter decimal = nk_filter_decimal;
        inline constexpr nk_plugin_filter hex = nk_filter_hex;
        inline constexpr nk_plugin_filter oct = nk_filter_oct;
        inline constexpr nk_plugin_filter binary = nk_filter_binary;
    }

    /// Options of nkx::edit: `nkx::edit(ctx, {.flags = nkx::edit_box, .max_length = 512}, notes)`
    /// (nkx::ui::edit_options has its own first, `disabled` and `tab_stop`, then these but `focus`, which
    /// nkx::ui::set_focus does there: a field added here goes there too)
    struct edit_options {
        nkx::flags <edit_flags> flags = edit_field;
        nk_plugin_filter filter = nullptr;       ///< default: any character
        /// In bytes (UTF-8); default: unlimited. It stops the text growing: a text already longer stays as it is
        /// (an edit can't make it longer)
        std::optional <std::size_t> max_length{};
        bool focus = false;                      ///< give this field the keyboard now
        bool password = false;                   ///< show one '*' per character (std::string fields, single line)
    };

    /// What happened to a text field this frame. Tests as `changed`.
    struct edit_result {
        bool changed = false;      ///< the text changed this frame
        bool focused = false;      ///< the field has the keyboard
        bool focus_gained = false; ///< it got the keyboard this frame
        bool focus_lost = false;   ///< it lost the keyboard this frame
        bool committed = false;    ///< Enter was pressed (with edit_flags::commit_on_enter)
        bool hovered = false;      ///< the mouse is over it
        bool entered = false;      ///< the mouse moved onto it this frame
        bool exited = false;         ///< the mouse moved off it this frame
        nkx::rect bounds{};   ///< the field's cell

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return changed;
        }
    };

    // =========================================================================
    // nkx::text_editor
    // =========================================================================

    /**
     * @brief Text owned for editing: grows freely and keeps its undo history; edit it with nkx::edit.
     *
     * @code
     * nkx::text_editor notes{"first line"};
     * nkx_row(ctx, 300, 1) { nkx::edit(ctx, {.flags = nkx::edit_editor}, notes); }
     * if (undo_clicked) notes.undo();
     * @endcode
     *
     * Not copyable or movable (Nuklear's editor state holds its own memory); keep it as a member or behind a pointer.
     */
    class text_editor {
        public:
            text_editor() {
                nk_textedit_init_default(&m_edit);
            }

            explicit text_editor(std::string_view initial)
                : text_editor() {
                set_text(initial);
            }

            ~text_editor() {
                nk_textedit_free(&m_edit);
            }

            text_editor(const text_editor&) = delete;
            text_editor& operator =(const text_editor&) = delete;

            /// The text (UTF-8); valid until the next change
            [[nodiscard]] std::string_view text() const {
                const char* data = nk_str_get_const(&m_edit.string);
                return data != nullptr ? std::string_view(data, m_edit.string.buffer.allocated) : std::string_view{};
            }

            /// Replaces the text; the cursor goes to the end and the undo history is kept
            void set_text(std::string_view text) {
                editing([&] {
                    nk_textedit_select_all(&m_edit);
                    nk_textedit_delete_selection(&m_edit);
                    if (!text.empty()) { // (Nuklear asserts on no text: an empty one is nothing to paste)
                        nk_textedit_paste(&m_edit, text.data(), static_cast <int>(text.size()));
                    }
                    return true;
                });
            }

            void clear() { set_text({}); }
            void select_all() { nk_textedit_select_all(&m_edit); }
            /// Deletes the selection; true if there was one (copying to the clipboard is the field's job)
            bool cut() { return editing([&] { return nk_textedit_cut(&m_edit) != 0; }); }
            /// Inserts at the cursor, replacing the selection
            bool paste(std::string_view text) {
                if (text.empty()) {
                    return false; // (nothing to insert; Nuklear asserts on no text)
                }
                return editing([&] { return nk_textedit_paste(&m_edit, text.data(), static_cast <int>(text.size())) != 0; });
            }
            void undo() { nk_textedit_undo(&m_edit); }
            void redo() { nk_textedit_redo(&m_edit); }

            [[nodiscard]] nk_text_edit& native() noexcept { return m_edit; }
            [[nodiscard]] const nk_text_edit& native() const noexcept { return m_edit; }

        private:
            /// Nuklear refuses changes in its "view" mode, which a new editor starts in; changes from code always apply
            template<typename Change>
            bool editing(Change&& change) {
                const unsigned char mode = m_edit.mode;
                m_edit.mode = NK_TEXT_EDIT_MODE_INSERT;
                const bool done = std::forward <Change>(change)();
                m_edit.mode = mode;
                return done;
            }

            nk_text_edit m_edit{};
    };

    // =========================================================================
    // nkx::edit
    // =========================================================================

    namespace detail {
        /// Extra room a std::string field gets each frame: typing adds at most NK_INPUT_MAX bytes per frame, a longer
        /// paste is cut to this
        inline constexpr std::size_t edit_headroom = 1024;

        [[nodiscard]] inline std::size_t utf8_length(std::string_view text) noexcept {
            return static_cast <std::size_t>(std::count_if(text.begin(), text.end(), [](char c) {
                return (static_cast <unsigned char>(c) & 0xC0u) != 0x80u;
            }));
        }

        /// Byte offset of code point `index` (or the end)
        [[nodiscard]] inline std::size_t utf8_offset(std::string_view text, std::size_t index) noexcept {
            std::size_t seen = 0;
            for (std::size_t i = 0; i < text.size(); ++i) {
                if ((static_cast <unsigned char>(text[i]) & 0xC0u) != 0x80u) {
                    if (seen == index) {
                        return i;
                    }
                    ++seen;
                }
            }
            return text.size();
        }

        /// The edit state of the field about to be placed, if it is the window's focused one
        struct edit_focus_state {
            bool focused = false;
            int cursor = 0;
            int sel_start = 0;
            int sel_end = 0;
        };

        [[nodiscard]] inline edit_focus_state focus_before(const nk_context* ctx) noexcept {
            const nk_edit_state& e = ctx->current->edit;
            if (e.active && e.name == e.seq) {
                return {true, e.cursor, e.sel_start, e.sel_end};
            }
            return {};
        }

        /// After a field was placed with identity `name`: is it focused, and where is its cursor
        [[nodiscard]] inline edit_focus_state focus_after(const nk_context* ctx, nk_hash name) noexcept {
            const nk_edit_state& e = ctx->current->edit;
            if (e.active && e.name == name) {
                return {true, e.cursor, e.sel_start, e.sel_end};
            }
            return {};
        }

        /**
         * The result of a field. Nuklear checks hover only on the field that has the keyboard (and only then asks
         * for the text cursor), so hover and entered come from the mouse here, and a hovered field asks for the
         * text cursor (nkx::wanted_cursor) as Nuklear does for the focused one.
         */
        [[nodiscard]] inline edit_result make_edit_result(nk_context* ctx, bool changed, nk_flags events,
                                                          widget_state s) noexcept {
            const struct nk_input* in = &ctx->input;
            const struct nk_rect clip = ctx->current->layout->clip;
            const bool takes_input = !ctx->current->widgets_disabled &&
                                     (ctx->current->layout->flags & NK_WINDOW_ROM) == 0;
            const bool over = takes_input && nk_input_is_mouse_hovering_rect(in, s.bounds) &&
                              nk_input_is_mouse_hovering_rect(in, clip);
            const bool was_over = takes_input && nk_input_is_mouse_prev_hovering_rect(in, s.bounds) &&
                                  nk_input_is_mouse_prev_hovering_rect(in, clip);
            s.hovered = over;
            s.entered = over && !was_over;
            if (over) {
                ctx->style.cursor_active = ctx->style.cursors[NK_CURSOR_TEXT];
            }
            return edit_result{
                changed,
                (events & NK_EDIT_ACTIVE) != 0,
                (events & NK_EDIT_ACTIVATED) != 0,
                (events & NK_EDIT_DEACTIVATED) != 0,
                (events & NK_EDIT_COMMITTED) != 0,
                s.hovered,
                s.entered,
                s.exited,
                s.bounds
            };
        }

        /// The field's preconditions: a debug build traps on a broken one; a release build's field does nothing and
        /// returns the empty result (false: §31.15)
        [[nodiscard]] inline bool check_edit(context_ref ctx, const edit_options& options) {
            const bool in_panel = current_panel(ctx) != nullptr;
            const bool lines_ok = !(options.password && options.flags.has(edit_flags::multiline));
            DEBUG_ENFORCE(in_panel && "nkx::edit must be used inside a window or group");
            DEBUG_ENFORCE(lines_ok && "nkx::edit: password fields are single line");
            if (in_panel && !lines_ok) {
                nk_spacer(ctx.native()); // (its cell left empty)
            }
            return in_panel && lines_ok;
        }

        /**
         * @brief Rebuilds the real text of a password field from its masked edit.
         *
         * The field showed `n` stars; after Nuklear's edit it holds `masked` (stars for kept characters, typed
         * characters as themselves). One deleted range and/or one inserted run is recovered from the cursor and
         * selection before and after. Returns nothing when this frame's edits can't be explained that way (e.g. a
         * deletion and an insertion at different places in one frame); the change is then dropped.
         */
        [[nodiscard]] inline std::optional <std::string> unmask(std::string_view real, std::string_view masked,
                                                                const edit_focus_state& before,
                                                                const edit_focus_state& after) {
            const std::size_t n = utf8_length(real);
            const std::size_t m = utf8_length(masked);
            const bool selection = before.focused && before.sel_start != before.sel_end;

            std::size_t start = 0;
            std::size_t removed = 0;
            if (selection) {
                start = static_cast <std::size_t>(std::min(before.sel_start, before.sel_end));
                removed = static_cast <std::size_t>(std::abs(before.sel_end - before.sel_start));
            } else if (m < n) {
                removed = n - m;
                start = static_cast <std::size_t>(std::max(after.cursor, 0));
            } else {
                start = static_cast <std::size_t>(std::max(before.focused ? before.cursor : after.cursor, 0));
            }
            if (start + removed > n || m + removed < n) {
                return std::nullopt;
            }
            const std::size_t inserted = m + removed - n;
            if (start + inserted > m) {
                return std::nullopt;
            }

            // everything outside the inserted run must still be stars
            const std::size_t ins_begin = utf8_offset(masked, start);
            const std::size_t ins_end = utf8_offset(masked, start + inserted);
            const auto is_star = [](char c) { return c == '*'; };
            if (!std::all_of(masked.begin(), masked.begin() + static_cast <std::ptrdiff_t>(ins_begin), is_star) ||
                !std::all_of(masked.begin() + static_cast <std::ptrdiff_t>(ins_end), masked.end(), is_star)) {
                return std::nullopt;
            }

            std::string text;
            text.reserve(real.size() + (ins_end - ins_begin));
            text.append(real.substr(0, utf8_offset(real, start)));
            text.append(masked.substr(ins_begin, ins_end - ins_begin));
            text.append(real.substr(utf8_offset(real, start + removed)));
            return text;
        }

        /// Per-thread scratch strings, reused so that fields over fixed buffers don't allocate every frame
        [[nodiscard]] inline std::string& edit_scratch_old() {
            thread_local std::string scratch;
            return scratch;
        }

        [[nodiscard]] inline std::string& edit_scratch_mask() {
            thread_local std::string scratch;
            return scratch;
        }

        /// A buffer field's limit: its room, and `max_length`, which only stops the text growing: a longer text stays
        /// as it is (§31.12)
        [[nodiscard]] constexpr std::size_t edit_limit(std::size_t room, const std::optional <std::size_t>& max_length,
                                                       std::size_t length) noexcept {
            return std::min(room, std::max(max_length.value_or(room), length));
        }

        /**
         * @brief The field itself: edits the `length` bytes of text at `data`, which has room for `limit` bytes plus
         * one spare byte (Nuklear's), and updates `length`. Shared by every storage form.
         */
        inline edit_result edit_text(context_ref ctx, const edit_options& options, char* data, std::size_t& length,
                                     std::size_t limit) {
            nk_context* native = ctx.native();
            if (options.focus) {
                nk_edit_focus(native, to_nk(options.flags));
            }
            length = std::min(length, limit);
            const nk_hash name = native->current->edit.seq;
            const edit_focus_state before = focus_before(native);
            const int room = static_cast <int>(limit + 1);

            if (!options.password) {
                std::string& old = edit_scratch_old();
                if (before.focused) {
                    old.assign(data, length); // only the focused field can change
                }
                int len = static_cast <int>(length);
                const auto [events, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                    return nk_edit_string(c, to_nk(options.flags), data, &len, room, options.filter);
                });
                length = static_cast <std::size_t>(std::max(len, 0));
                const bool changed = before.focused && std::string_view(data, length) != old;
                return make_edit_result(native, changed, events, state);
            }

            // Password: edit a row of stars, then rebuild the real text from what changed
            const std::string_view real(data, length);
            const std::size_t chars = utf8_length(real);
            std::string& masked = edit_scratch_mask();
            masked.assign(chars, '*');
            masked.resize(limit + 1);
            int len = static_cast <int>(chars);
            const auto [events, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                return nk_edit_string(c, to_nk(options.flags), masked.data(), &len, room, options.filter);
            });
            masked.resize(static_cast <std::size_t>(std::max(len, 0)));
            const edit_focus_state after = focus_after(native, name);

            bool changed = false;
            if (masked.size() != chars || masked.find_first_not_of('*') != std::string::npos) {
                if (auto rebuilt = unmask(real, masked, before, after); rebuilt && rebuilt->size() <= limit) {
                    changed = *rebuilt != real;
                    std::copy(rebuilt->begin(), rebuilt->end(), data);
                    length = rebuilt->size();
                }
            }
            return make_edit_result(native, changed, events, state);
        }
    }

    /**
     * @brief A text field for `text` in the next cell.
     *
     * @code
     * nkx::edit(ctx, app.name);
     * nkx::edit(ctx, {.filter = nkx::filter::decimal, .max_length = 5}, app.port);
     * nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter}, app.command);
     * nkx::edit(ctx, {.password = true}, app.secret);
     * @endcode
     *
     * - Text is UTF-8; lengths are in bytes. Each frame the field may grow by about 1 KB (typing adds far less;
     *   a longer paste is cut) up to `max_length`. The string keeps its capacity, so typing doesn't allocate
     *   every frame.
     * - Fields are told apart by their order in the window, and one field per window has the keyboard.
     * - A password field shows one '*' per character and keeps the real text in `text`; it supports typing,
     *   deleting, pasting and replacing a selection (an unusual mix of edits within one frame is dropped).
     *   Copying from it copies the stars.
     */
    inline edit_result edit(context_ref ctx, const edit_options& options, std::string& text) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        // Room to type only for a field that can change this frame: it has the keyboard, is asked to take it, or
        // may take it with this frame's press (text typed in the same frame goes in). Other fields grow by
        // Nuklear's terminator only, instead of filling the headroom every frame.
        const nk_context* native = ctx.native();
        const bool may_change = options.focus || detail::focus_before(native).focused ||
                                nk_input_is_mouse_pressed(&native->input, NK_BUTTON_LEFT);
        // (`max_length` only stops it growing: a longer text stays as it is, §31.12)
        const std::size_t limit = !may_change ? text.size()
                                  : options.max_length ? std::max(*options.max_length, text.size())
                                                       : text.size() + detail::edit_headroom;
        std::size_t length = std::min(text.size(), limit);
        if (text.capacity() < limit + 1) {
            text.reserve(limit + 1 + detail::edit_headroom); // grow in steps, not by every character typed
        }
        text.resize(limit + 1);
        const edit_result result_of_edit = detail::edit_text(ctx, options, text.data(), length, limit);
        text.resize(length);
        return result_of_edit;
    }

    /// nkx::edit of a std::string with the default options (a single-line field)
    inline edit_result edit(context_ref ctx, std::string& text) {
        return edit(ctx, edit_options{}, text);
    }

    /**
     * @brief A text field over a fixed, null-terminated char array: holds up to N - 1 bytes (or `max_length`),
     * never allocates, and stays null-terminated.
     *
     * @code
     * char name[64] = "";
     * nkx::edit(ctx, name);
     * @endcode
     */
    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, const edit_options& options, char (&buffer)[N]) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        std::size_t length = static_cast <std::size_t>(std::find(buffer, buffer + N, '\0') - buffer);
        const std::size_t limit = detail::edit_limit(N - 1, options.max_length, length);
        const edit_result result_of_edit = detail::edit_text(ctx, options, buffer, length, limit);
        buffer[length] = '\0';
        return result_of_edit;
    }

    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, char (&buffer)[N]) {
        return edit(ctx, edit_options{}, buffer);
    }

    /// A text field over a fixed, null-terminated std::array<char, N>: as the char array form
    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, const edit_options& options, std::array <char, N>& buffer) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        std::size_t length = static_cast <std::size_t>(std::find(buffer.begin(), buffer.end(), '\0') - buffer.begin());
        const std::size_t limit = detail::edit_limit(N - 1, options.max_length, length);
        const edit_result result_of_edit = detail::edit_text(ctx, options, buffer.data(), length, limit);
        buffer[length] = '\0';
        return result_of_edit;
    }

    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, std::array <char, N>& buffer) {
        return edit(ctx, edit_options{}, buffer);
    }

    /**
     * @brief A text field over any char buffer with a separate length (no terminator is read or written):
     * holds up to `buffer.size() - 1` bytes (Nuklear keeps one spare), or `max_length`; `length` is updated.
     */
    inline edit_result edit(context_ref ctx, const edit_options& options, std::span <char> buffer, std::size_t& length) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        DEBUG_ENFORCE(buffer.size() > 1 && "nkx::edit: the buffer needs room for at least one byte plus a spare one");
        DEBUG_ENFORCE(length <= buffer.size() && "nkx::edit: length is larger than the buffer");
        if (buffer.size() <= 1 || length > buffer.size()) {
            nk_spacer(ctx.native()); // (a release build: the field does nothing, its cell left empty: §31.15)
            return {};
        }
        length = std::min(length, buffer.size() - 1);
        const std::size_t limit = detail::edit_limit(buffer.size() - 1, options.max_length, length);
        return detail::edit_text(ctx, options, buffer.data(), length, limit);
    }

    inline edit_result edit(context_ref ctx, std::span <char> buffer, std::size_t& length) {
        return edit(ctx, edit_options{}, buffer, length);
    }

    /// A text field for an nkx::text_editor: grows freely, with undo history (`max_length` and `password` don't apply)
    inline edit_result edit(context_ref ctx, const edit_options& options, text_editor& editor) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        DEBUG_ENFORCE(!options.password && !options.max_length &&
                      "nkx::edit: password and max_length apply to std::string fields");
        nk_context* native = ctx.native();
        if (options.focus) {
            nk_edit_focus(native, detail::to_nk(options.flags));
        }
        const detail::edit_focus_state before = detail::focus_before(native);
        const std::string old = before.focused ? std::string(editor.text()) : std::string{};
        const auto [events, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return nk_edit_buffer(c, detail::to_nk(options.flags), &editor.native(), options.filter);
        });
        const bool changed = before.focused && editor.text() != old;
        return detail::make_edit_result(native, changed, events, state);
    }

    /// nkx::edit of an nkx::text_editor with the default options
    inline edit_result edit(context_ref ctx, text_editor& editor) {
        return edit(ctx, edit_options{}, editor);
    }

    /// Takes the keyboard away from the window's focused text field
    inline void unfocus_edit(context_ref ctx) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::unfocus_edit must be used inside a window");
        nk_edit_unfocus(ctx.native());
    }
}
