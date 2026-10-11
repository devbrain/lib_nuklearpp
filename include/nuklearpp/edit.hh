//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file edit.hh
 * @brief Text fields: nkx::edit over a std::string, a fixed char buffer or an nkx::text_editor, with flags, filters
 * and password fields.
 *
 * nkx::edit places a text field in the next cell and edits the given storage in place:
 *
 * - a `std::string`, which grows as the user types (up to `max_length` if given);
 * - a fixed buffer (`char[N]`, `std::array<char, N>`, or a `std::span<char>` with a separate length), which never
 *   allocates;
 * - an nkx::text_editor, which owns its text and keeps an undo history.
 *
 * Text is UTF-8 and lengths are in bytes. The field's behavior comes from nkx::edit_flags, usually a preset
 * (nkx::edit_field for a single line, nkx::edit_box for several), and which characters can be
 * typed from a filter (nkx::filter). One field per window has the keyboard; the result reports changes, focus
 * changes, Enter (with edit_flags::commit_on_enter) and the mouse.
 *
 * @code
 * nkx_row(ctx, 25, 2) {
 *     nkx::label(ctx, "Name:");
 *     if (nkx::edit(ctx, app.name)) app.dirty = true;
 * }
 * @endcode
 */

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstddef>
#include <cstring>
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

    /// Text field behavior (Nuklear's nk_edit_flags); usually start from a preset: `nkx::edit_field | ...`.
    enum class edit_flags : nk_flags {
        read_only            = NK_EDIT_READ_ONLY,            ///< Shows the text, which can't be changed.
        auto_select          = NK_EDIT_AUTO_SELECT,          ///< Selects all the text when the field gets the keyboard.
        /// Enter sets edit_result::committed instead of inserting a newline; the field keeps the keyboard.
        commit_on_enter      = NK_EDIT_SIG_ENTER,
        allow_tab            = NK_EDIT_ALLOW_TAB,            ///< Tab inserts a tab character.
        selectable           = NK_EDIT_SELECTABLE,           ///< Text can be selected with the mouse and keys.
        clipboard            = NK_EDIT_CLIPBOARD,            ///< Copy, cut and paste through the context's clipboard.
        /// With commit_on_enter, Shift+Enter inserts a newline (Nuklear's NK_EDIT_CTRL_ENTER_NEWLINE, which tests
        /// Shift despite its name).
        shift_enter_newline  = NK_EDIT_CTRL_ENTER_NEWLINE,
        no_horizontal_scroll = NK_EDIT_NO_HORIZONTAL_SCROLL, ///< The text doesn't scroll sideways to follow the cursor.
        always_insert_mode   = NK_EDIT_ALWAYS_INSERT_MODE,   ///< Always insert typed text: no vi-like view mode.
        multiline            = NK_EDIT_MULTILINE,            ///< Several lines, with a vertical scroll bar.
        goto_end_on_activate = NK_EDIT_GOTO_END_ON_ACTIVATE  ///< The cursor goes to the end on getting the keyboard.
    };

    /// Makes edit_flags a flag set: `|`, `&`, `^` and `~` on its values give an nkx::flags<edit_flags>.
    NKX_DECLARE_FLAGS(edit_flags);

    /// Nuklear's simple preset: insert mode only (no selection, no clipboard).
    inline constexpr flags <edit_flags> edit_simple = edit_flags::always_insert_mode;
    /// Nuklear's field preset, the default: a single line with selection and the clipboard.
    inline constexpr flags <edit_flags> edit_field = edit_simple | edit_flags::selectable | edit_flags::clipboard;
    /// Nuklear's box preset: several lines, tabs, selection and the clipboard, always inserting.
    inline constexpr flags <edit_flags> edit_box = edit_flags::always_insert_mode | edit_flags::selectable |
                                                   edit_flags::multiline | edit_flags::allow_tab |
                                                   edit_flags::clipboard;

    /**
     * @brief Which characters may be typed into a field (edit_options::filter): Nuklear's filters.
     *
     * Any function of this signature works too (lambdas without captures convert):
     * `[](const nk_text_edit*, nk_rune c) -> nk_bool { return c != ' '; }`. A filter checks each typed character on its
     * own, not the resulting text.
     */
    namespace filter {
        inline constexpr nk_plugin_filter any = nk_filter_default;     ///< Every character.
        inline constexpr nk_plugin_filter ascii = nk_filter_ascii;     ///< ASCII characters only.
        inline constexpr nk_plugin_filter floating = nk_filter_float;  ///< Digits, '.' and '-'.
        inline constexpr nk_plugin_filter decimal = nk_filter_decimal; ///< Digits and '-'.
        inline constexpr nk_plugin_filter hex = nk_filter_hex;         ///< Hexadecimal digits (either case).
        inline constexpr nk_plugin_filter oct = nk_filter_oct;         ///< Octal digits.
        inline constexpr nk_plugin_filter binary = nk_filter_binary;   ///< '0' and '1'.
    }

    /**
     * @brief Options of nkx::edit: `nkx::edit(ctx, {.flags = nkx::edit_box, .max_length = 512}, notes)`.
     *
     * nkx::ui::edit_options mirrors these fields (after its own `disabled` and `tab_stop`), except `focus`, which
     * nkx::ui::set_focus replaces there; a field added here belongs there too.
     */
    struct edit_options {
        nkx::flags <edit_flags> flags = edit_field; ///< The field's behavior; a single-line field by default.
        nk_plugin_filter filter = nullptr;       ///< Which characters may be typed; null (the default) is any.
        /// The most bytes (UTF-8) the text may grow to; unlimited by default (a buffer's room still applies). It
        /// only stops the text growing: a text already longer stays as it is, and an edit can't make it longer.
        /// Not for nkx::text_editor fields.
        std::optional <std::size_t> max_length{};
        /// Give this field the keyboard in this frame. Typing reaches only Nuklear's active window (the top one): for
        /// a field in a window under another, call nkx::focus_window(ctx, name) too, before that window begins (on
        /// the very first frame the window doesn't exist yet: there, the window begun last is on top).
        bool focus = false;
        /// Show one '*' per character, keeping the real text in the storage. Single-line fields only; not for
        /// nkx::text_editor fields.
        bool password = false;
    };

    /// What happened to a text field this frame. Tests as `changed`.
    struct edit_result {
        bool changed = false;      ///< The user changed the text this frame.
        bool focused = false;      ///< The field has the keyboard.
        bool focus_gained = false; ///< The field got the keyboard this frame.
        bool focus_lost = false;   ///< The field lost the keyboard this frame.
        bool committed = false;    ///< Enter was pressed this frame (only with edit_flags::commit_on_enter).
        /// The mouse is over the field's visible part (false when its widgets are disabled or its window read-only).
        bool hovered = false;
        bool entered = false;      ///< The mouse moved onto the field this frame.
        bool exited = false;         ///< The mouse moved off the field this frame.
        nkx::rect bounds{};   ///< The field's cell, in screen coordinates.

        /// True when the text changed this frame (`changed`).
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
     * nkx_row(ctx, 300, 1) { nkx::edit(ctx, {.flags = nkx::edit_box}, notes); }
     * if (undo_clicked) notes.undo();
     * @endcode
     *
     * Not copyable or movable (Nuklear's editor state holds its own memory); keep it as a member or behind a pointer.
     * The `max_length` and `password` options don't apply to it.
     */
    class text_editor {
        public:
            /// An empty editor.
            text_editor() {
                nk_textedit_init_default(&m_edit);
            }

            /**
             * @brief An editor holding `initial`, with the cursor at its end.
             * @param initial The initial text (UTF-8), copied. It isn't in the undo history: undo() can't remove it.
             */
            explicit text_editor(std::string_view initial)
                : text_editor() {
                set_text(initial);
                // (the history starts after it: Nuklear's empty undo state)
                m_edit.undo.undo_point = 0;
                m_edit.undo.undo_char_point = 0;
                m_edit.undo.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT;
                m_edit.undo.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
            }

            /// Frees the editor's text and history.
            ~text_editor() {
                nk_textedit_free(&m_edit);
            }

            text_editor(const text_editor&) = delete;            ///< Not copyable (nor movable).
            text_editor& operator =(const text_editor&) = delete; ///< Not copyable (nor movable).

            /**
             * @brief Returns the text (UTF-8).
             * @return A view of the editor's own memory, valid until the next change (by code or by the field).
             */
            [[nodiscard]] std::string_view text() const {
                const char* data = nk_str_get_const(&m_edit.string);
                return data != nullptr ? std::string_view(data, m_edit.string.buffer.allocated) : std::string_view{};
            }

            /**
             * @brief Replaces the text; the cursor goes to the end. The replacement is recorded in the undo history.
             * @param text The new text (UTF-8), copied.
             */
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

            /// Removes all the text (recorded in the undo history, as set_text).
            void clear() { set_text({}); }
            /// Selects all the text.
            void select_all() { nk_textedit_select_all(&m_edit); }
            /**
             * @brief Deletes the selection. Copying it to the clipboard is the field's job (edit_flags::clipboard),
             * not this function's.
             * @return True if there was a selection to delete.
             */
            bool cut() { return editing([&] { return nk_textedit_cut(&m_edit) != 0; }); }
            /**
             * @brief Inserts text at the cursor, replacing the selection if there is one.
             * @param text The text to insert (UTF-8); empty inserts nothing.
             * @return True if text was inserted.
             */
            bool paste(std::string_view text) {
                if (text.empty()) {
                    return false; // (nothing to insert; Nuklear asserts on no text)
                }
                return editing([&] { return nk_textedit_paste(&m_edit, text.data(), static_cast <int>(text.size())) != 0; });
            }
            /// Undoes the last change, if any.
            void undo() { nk_textedit_undo(&m_edit); }
            /// Redoes the last undone change, if any.
            void redo() { nk_textedit_redo(&m_edit); }

            /// Returns Nuklear's editor state, for calls the class doesn't wrap.
            [[nodiscard]] nk_text_edit& native() noexcept { return m_edit; }
            /// Returns Nuklear's editor state, read-only.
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
        /// paste is cut to this.
        inline constexpr std::size_t edit_headroom = 1024;

        /// Number of code points in UTF-8 `text`.
        [[nodiscard]] inline std::size_t utf8_length(std::string_view text) noexcept {
            return static_cast <std::size_t>(std::count_if(text.begin(), text.end(), [](char c) {
                return (static_cast <unsigned char>(c) & 0xC0u) != 0x80u;
            }));
        }

        /// Byte offset of code point `index` (or the end).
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

        /// The edit state of the field about to be placed, if it is the window's focused one.
        struct edit_focus_state {
            bool focused = false;
            int cursor = 0;
            int sel_start = 0;
            int sel_end = 0;
        };

        /// Before a field is placed: its focus, cursor and selection if it is the window's focused field.
        [[nodiscard]] inline edit_focus_state focus_before(const nk_context* ctx) noexcept {
            const nk_edit_state& e = ctx->current->edit;
            if (e.active && e.name == e.seq) {
                return {true, e.cursor, e.sel_start, e.sel_end};
            }
            return {};
        }

        /// After a field was placed with identity `name`: is it focused, and where is its cursor.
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

        /// The field's preconditions: a debug build traps on a broken one; in a release build the field does nothing
        /// (false is returned; inside a window the cell is left empty).
        /// What a text_editor's field looked like before Nuklear handled this frame's typing
        struct typed_insert {
            bool watching{false}; ///< the field has the keyboard, text was typed, no selection, inserting
            int cursor{0};
            int length{0};        ///< in characters
            short undo_point{0};
        };

        [[nodiscard]] inline typed_insert before_typing(const nk_context* ctx, const nk_text_edit& ed, bool focused) {
            if (!focused || ctx->input.keyboard.text_len == 0 || ed.select_start != ed.select_end ||
                ed.mode != NK_TEXT_EDIT_MODE_INSERT) {
                return {};
            }
            return {.watching = true, .cursor = ed.cursor, .length = nk_str_len(&ed.string),
                    .undo_point = ed.undo.undo_point};
        }

        /**
         * Nuklear records an undo step for typed characters only when they go at the end of the text: one typed
         * before the end is recorded here, as Nuklear records an insertion (a record that deletes the characters
         * again; the oldest record goes when the history is full).
         */
        inline void after_typing(nk_text_edit& ed, const typed_insert& before) {
            const int added = nk_str_len(&ed.string) - before.length;
            if (!before.watching || added <= 0 || ed.undo.undo_point != before.undo_point ||
                ed.cursor != before.cursor + added) {
                return; // (nothing typed, or Nuklear recorded it)
            }
            nk_text_undo_state& u = ed.undo;
            u.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT; // (a new step: no redo)
            u.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
            if (u.undo_point == NK_TEXTEDIT_UNDOSTATECOUNT) {
                // The oldest record goes, with the characters it kept
                if (u.undo_rec[0].char_storage >= 0) {
                    const int n = u.undo_rec[0].insert_length;
                    u.undo_char_point = static_cast <short>(u.undo_char_point - n);
                    std::memmove(u.undo_char, u.undo_char + n, static_cast <std::size_t>(u.undo_char_point) * sizeof(nk_rune));
                    for (int i = 0; i < u.undo_point; ++i) {
                        if (u.undo_rec[i].char_storage >= 0) {
                            u.undo_rec[i].char_storage = static_cast <short>(u.undo_rec[i].char_storage - n);
                        }
                    }
                }
                --u.undo_point;
                std::memmove(u.undo_rec, u.undo_rec + 1, static_cast <std::size_t>(u.undo_point) * sizeof(u.undo_rec[0]));
            }
            nk_text_undo_record& r = u.undo_rec[u.undo_point++];
            r.where = before.cursor;
            r.insert_length = 0;
            r.delete_length = static_cast <short>(added);
            r.char_storage = -1;
        }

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

        /// Per-thread scratch string for a field's text before the edit, reused so fields don't allocate every frame.
        [[nodiscard]] inline std::string& edit_scratch_old() {
            thread_local std::string scratch;
            return scratch;
        }

        /// Per-thread scratch string for a password field's stars.
        [[nodiscard]] inline std::string& edit_scratch_mask() {
            thread_local std::string scratch;
            return scratch;
        }

        /// A buffer field's limit: its room, and `max_length`, which only stops the text growing: a longer text stays
        /// as it is.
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
     *
     * @param ctx The context.
     * @param options Flags, filter, length limit, focus request and password mode.
     * @param[in,out] text The text (UTF-8), edited in place.
     * @return What happened to the field this frame.
     * @pre Called inside a window or group; `password` only without edit_flags::multiline. A debug build traps
     *      otherwise; a release build does nothing (inside a window the cell is left empty) and returns an empty
     *      result.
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
        // (`max_length` only stops it growing: a longer text stays as it is)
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

    /**
     * @brief nkx::edit of a std::string with the default options (a single-line field).
     * @param ctx The context.
     * @param[in,out] text The text (UTF-8), edited in place.
     * @return What happened to the field this frame.
     */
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
     *
     * @tparam N The array's size, at least 2.
     * @param ctx The context.
     * @param options Flags, filter, length limit, focus request and password mode.
     * @param[in,out] buffer The text, read up to its first null (or the whole array) and written back terminated.
     * @return What happened to the field this frame.
     * @pre As for the std::string form.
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

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param[in,out] buffer The null-terminated text.
     * @return What happened to the field this frame.
     */
    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, char (&buffer)[N]) {
        return edit(ctx, edit_options{}, buffer);
    }

    /**
     * @brief A text field over a fixed, null-terminated std::array<char, N>, as the char array form.
     * @tparam N The array's size, at least 2.
     * @param ctx The context.
     * @param options Flags, filter, length limit, focus request and password mode.
     * @param[in,out] buffer The text, read up to its first null (or the whole array) and written back terminated.
     * @return What happened to the field this frame.
     */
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

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param[in,out] buffer The null-terminated text.
     * @return What happened to the field this frame.
     */
    template<std::size_t N>
        requires (N > 1)
    edit_result edit(context_ref ctx, std::array <char, N>& buffer) {
        return edit(ctx, edit_options{}, buffer);
    }

    /**
     * @brief A text field over any char buffer with a separate length (no terminator is read or written):
     * holds up to `buffer.size() - 1` bytes (Nuklear keeps one spare), or `max_length`; `length` is updated.
     *
     * @param ctx The context.
     * @param options Flags, filter, length limit, focus request and password mode.
     * @param buffer The storage; its first `length` bytes are the text.
     * @param[in,out] length The text's length in bytes; set to the new length.
     * @return What happened to the field this frame.
     * @pre As for the std::string form, and `buffer.size() > 1` and `length <= buffer.size()`. A debug build traps
     *      otherwise; a release build does nothing (inside a window the cell is left empty) and returns an empty
     *      result.
     */
    inline edit_result edit(context_ref ctx, const edit_options& options, std::span <char> buffer, std::size_t& length) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        DEBUG_ENFORCE(buffer.size() > 1 && "nkx::edit: the buffer needs room for at least one byte plus a spare one");
        DEBUG_ENFORCE(length <= buffer.size() && "nkx::edit: length is larger than the buffer");
        if (buffer.size() <= 1 || length > buffer.size()) {
            nk_spacer(ctx.native()); // (a release build: the field does nothing, its cell left empty)
            return {};
        }
        length = std::min(length, buffer.size() - 1);
        const std::size_t limit = detail::edit_limit(buffer.size() - 1, options.max_length, length);
        return detail::edit_text(ctx, options, buffer.data(), length, limit);
    }

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param buffer The storage; its first `length` bytes are the text.
     * @param[in,out] length The text's length in bytes; set to the new length.
     * @return What happened to the field this frame.
     */
    inline edit_result edit(context_ref ctx, std::span <char> buffer, std::size_t& length) {
        return edit(ctx, edit_options{}, buffer, length);
    }

    /**
     * @brief A text field for an nkx::text_editor: grows freely, with undo history.
     * @param ctx The context.
     * @param options Flags, filter and focus request; `max_length` and `password` don't apply.
     * @param editor The editor, edited in place.
     * @return What happened to the field this frame.
     * @pre Called inside a window or group; `options.max_length` and `options.password` not set. A debug build
     *      traps otherwise; a release build does nothing (inside a window the cell is left empty) and returns an
     *      empty result.
     */
    inline edit_result edit(context_ref ctx, const edit_options& options, text_editor& editor) {
        if (!detail::check_edit(ctx, options)) {
            return {};
        }
        const bool applies = !options.password && !options.max_length;
        DEBUG_ENFORCE(applies && "nkx::edit: password and max_length don't apply to text_editor fields");
        if (!applies) {
            nk_spacer(ctx.native()); // (a release build: the field does nothing, its cell left empty)
            return {};
        }
        nk_context* native = ctx.native();
        if (options.focus) {
            nk_edit_focus(native, detail::to_nk(options.flags));
        }
        const detail::edit_focus_state before = detail::focus_before(native);
        const std::string old = before.focused ? std::string(editor.text()) : std::string{};
        nk_text_edit& ed = editor.native();
        // Nuklear clears an editor's state, its undo history too, when the field gets the keyboard: kept here
        std::optional <nk_text_undo_state> history;
        if (!before.focused) {
            history = ed.undo;
        }
        const detail::typed_insert typing = detail::before_typing(native, ed, before.focused);
        const auto [events, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return nk_edit_buffer(c, detail::to_nk(options.flags), &ed, options.filter);
        });
        detail::after_typing(ed, typing);
        const bool changed = before.focused && editor.text() != old;
        const edit_result result = detail::make_edit_result(native, changed, events, state);
        if (history && result.focus_gained) {
            ed.undo = *history;
        }
        return result;
    }

    /**
     * @brief nkx::edit of an nkx::text_editor with the default options (a single-line field; pass
     * nkx::edit_box for several lines).
     * @param ctx The context.
     * @param editor The editor, edited in place.
     * @return What happened to the field this frame.
     */
    inline edit_result edit(context_ref ctx, text_editor& editor) {
        return edit(ctx, edit_options{}, editor);
    }

    /**
     * @brief Takes the keyboard away from the current window's focused text field.
     * @param ctx The context.
     * @pre Called inside a window (a debug build traps otherwise).
     */
    inline void unfocus_edit(context_ref ctx) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::unfocus_edit must be used inside a window");
        nk_edit_unfocus(ctx.native());
    }
}
