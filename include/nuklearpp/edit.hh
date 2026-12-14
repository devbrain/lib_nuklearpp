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
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <failsafe/enforce.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/callback_failure.hh>
#include <nuklearpp/detail/edit_focus.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/property_state.hh>
#include <nuklearpp/detail/text_edit.hh>
#include <nuklearpp/detail/text_history.hh>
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

    namespace detail {
        /// Below U+0080 (Nuklear's nk_filter_ascii lets U+0080 through)
        inline nk_bool filter_ascii(const struct nk_text_edit*, nk_rune unicode) noexcept {
            return unicode < 0x80 ? nk_true : nk_false;
        }
    }

    /**
     * @brief Which characters may be typed into a field (edit_options::filter): Nuklear's filters.
     *
     * Any function of this signature works too (lambdas without captures convert):
     * `[](const nk_text_edit*, nk_rune c) noexcept -> nk_bool { return c != ' '; }`. A filter checks each typed
     * character on its own, not the resulting text: what is typed, and in a multi-line field Tab's spaces
     * (edit_flags::allow_tab) and Enter's line break (Nuklear's number filters refuse both); a paste (Ctrl+V,
     * text_editor::paste) goes in unfiltered. It must not throw: Nuklear's C code calls it, and an exception may not
     * cross that.
     */
    namespace filter {
        inline constexpr nk_plugin_filter any = nk_filter_default;     ///< Every character.
        inline constexpr nk_plugin_filter ascii = detail::filter_ascii; ///< ASCII characters only (below U+0080).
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
        /// Which characters may be typed (see nkx::filter: it must not throw); null (the default) is any.
        nk_plugin_filter filter = nullptr;
        /// The most bytes (UTF-8) the text may grow to; unlimited by default (a buffer's room still applies). It
        /// only stops the text growing: a text already longer stays as it is, and an edit can't make it longer.
        /// Not for nkx::text_editor fields.
        std::optional <std::size_t> max_length{};
        /// Give this field the keyboard in this frame. Typing reaches only Nuklear's active window (the top one): for
        /// a field in a window under another, call nkx::focus_window(ctx, name) too, before that window begins (on
        /// the very first frame the window doesn't exist yet: there, the window begun last is on top). A property
        /// of the window being typed into or dragged ends, its typed text committed.
        bool focus = false;
        /// Show one '*' per character, keeping the real text in the storage. Single-line fields only; not for
        /// nkx::text_editor fields.
        bool password = false;
    };

    /// What happened to a text field this frame. Tests as `changed`.
    struct edit_result {
        bool changed = false;      ///< The user changed the text this frame.
        bool focused = false;      ///< The field has the keyboard.
        /// The field got the keyboard this frame from Nuklear (a click); not from a request: edit_options::focus,
        /// the toolkit's Tab, mnemonics and set_focus (which use it), or nk_edit_focus.
        bool focus_gained = false;
        /// The field lost the keyboard: a click elsewhere, a request (edit_options::focus on another field, the
        /// toolkit's Tab, mnemonics and set_focus, nkx::unfocus_edit, nk_edit_focus), scrolled or clipped out of view.
        /// Told in the frame of the loss, or, for a field placed before the loss in that frame (a request after it, a
        /// click on a later field taking the keyboard first), in its next frame. A field not placed in a frame forgets
        /// it had the keyboard: its loss goes untold.
        bool focus_lost = false;
        bool committed = false;    ///< Enter was pressed this frame (only with edit_flags::commit_on_enter).
        /// The mouse is over the field's visible part (false when its widgets are disabled or its window read-only).
        bool hovered = false;
        bool entered = false;      ///< The mouse moved onto the field this frame.
        bool exited = false;         ///< The mouse moved off the field this frame.
        nkx::rect bounds{};   ///< The field's cell, in screen coordinates.
        /// While the field has the keyboard: the insertion point, Nuklear's line caret (inside the text Nuklear
        /// highlights the next glyph; with a selection it draws none), as much of it as the field shows, in the
        /// context's coordinates. It is where an input method's candidate window goes: map it as the host maps the
        /// context to the window (its scale, a logical presentation) before giving it as the text-input area. None
        /// while the field doesn't have the keyboard or the caret is scrolled or clipped out of view. A read-only
        /// field with the keyboard reports one too, as Nuklear draws it. Fields in several windows may each have
        /// the keyboard of their own window: typing reaches the active window's (nk_window_is_active), and a
        /// background window's (window_flags::background) unless Nuklear has made that window read-only. It does
        /// when the mouse rests on the background window while another window overlaps it: that one becomes
        /// active. The field there still reports its caret, as Nuklear still draws it.
        std::optional<nkx::rect> caret{};

        /// True when the text changed this frame (`changed`).
        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return changed;
        }
    };

    // =========================================================================
    // nkx::text_editor
    // =========================================================================

    class text_editor;

    namespace detail {
        struct text_editor_access;

        /**
         * @brief Where a change began at the latest in @p old (see difference): at the selection's start, or at the
         * caret, whichever comes first.
         */
        [[nodiscard]] inline std::size_t change_start(std::string_view old, const text_selection& before) noexcept {
            const std::size_t caret = glyph_offset(old, before.cursor);
            if (before.select_start == before.select_end) {
                return caret;
            }
            return std::min(caret, glyph_offset(old, std::min(before.select_start, before.select_end)));
        }

        /**
         * @brief A typing change cut after each run of spaces, tabs and line breaks it typed but its last: recorded in
         * turn, the pieces make the steps the typing would make a frame each (a typing run ends after one; Tab's
         * spaces stay one). In replace mode a piece takes, of the text typed over, as many glyphs as it types.
         */
        [[nodiscard]] inline std::vector <text_change> typed_pieces(text_change change) {
            std::vector <text_change> pieces;
            const std::string_view typed = change.inserted;
            std::string_view over = change.removed;
            std::size_t at = change.at;
            text_selection before = change.before;
            std::size_t from = 0;
            for (std::size_t i = 0; i + 1 < typed.size(); ++i) {
                if (!ends_typing_run(typed[i]) || ends_typing_run(typed[i + 1])) {
                    continue;
                }
                const std::string_view piece = typed.substr(from, i + 1 - from);
                const int glyphs = nk_utf_len(piece.data(), static_cast <int>(piece.size()));
                const std::size_t replaced = glyph_offset(over, glyphs);
                pieces.push_back(text_change{at, std::string(over.substr(0, replaced)), std::string(piece), before});
                over.remove_prefix(replaced);
                at += piece.size();
                before.cursor += glyphs;
                before.select_start = before.cursor;
                before.select_end = before.cursor;
                from = i + 1;
            }
            if (pieces.empty()) {
                pieces.push_back(std::move(change));
            } else {
                pieces.push_back(text_change{at, std::string(over), std::string(typed.substr(from)), before});
            }
            return pieces;
        }
    }

    /**
     * @brief Text owned for editing: grows freely and keeps an undo history; edit it with nkx::edit.
     *
     * @code
     * nkx::text_editor notes{"first line"};
     * nkx_row(ctx, 300, 1) { nkx::edit(ctx, {.flags = nkx::edit_box}, notes); }
     * if (undo_clicked && notes.can_undo()) notes.undo();
     * @endcode
     *
     * The history is the editor's own (Nuklear's is not used). A step is one change: a run of typing (ended by a
     * space, a tab or a line break, by moving the caret, and by any other change), a run of Backspaces or of
     * Deletes, a cut, a paste, a replaced selection, or a change made through the class. Undoing a step puts its text
     * back with the caret and the selection it had before; redoing it puts the caret after its text. The history
     * keeps what its limits (nkx::history_limits) allow, dropping the oldest steps. A change made through native()
     * is not recorded: call clear_history() after one (a change of the text's length is noticed, and empties the
     * history; one that keeps the length is not).
     *
     * Not copyable or movable (Nuklear's editor state holds its own memory); keep it as a member or behind a pointer.
     * The `max_length` and `password` options don't apply to it.
     */
    class text_editor {
        public:
            /// An empty editor, with the default history limits.
            text_editor()
                : text_editor(history_limits{}) {}

            /**
             * @brief An empty editor whose history keeps @p limits.
             * @throws std::bad_alloc if the text's first block can't be allocated.
             */
            explicit text_editor(history_limits limits)
                : m_history(limits) {
                detail::init_text_edit(m_edit);
            }

            /**
             * @brief An editor holding `initial`, with the cursor at its end.
             * @param initial The initial text (UTF-8), copied, as Nuklear decodes it (see detail::paste_utf8). It
             * isn't in the undo history: undo() can't remove it.
             * @param limits What the history keeps.
             */
            explicit text_editor(std::string_view initial, history_limits limits = {})
                : text_editor(limits) {
                (void) editing([&] { return detail::paste_utf8(m_edit, initial); });
                detail::forget_nuklear_history(m_edit);
                m_known_bytes = text().size();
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
            [[nodiscard]] std::string_view text() const noexcept {
                // (the buffer's bytes, all of them: nk_str_get_const gives none when Nuklear counts no glyph there,
                // as for a lone lead byte cut short by the end)
                const nk_buffer& b = m_edit.string.buffer;
                return b.memory.ptr != nullptr ? std::string_view(static_cast <const char*>(b.memory.ptr), b.allocated)
                                               : std::string_view{};
            }

            /**
             * @brief Replaces the text, as one step of the undo history; the cursor goes to the end.
             * @param text The new text (UTF-8), copied, as Nuklear decodes it (see detail::paste_utf8).
             * @throws std::bad_alloc if the text can't grow (nothing changes then), or if the history can't record
             *         the step (the text is replaced, and the history emptied).
             */
            void set_text(std::string_view text) {
                (void) change_from_code([&] {
                    // Every byte replaced (Nuklear's selection would miss a lone lead byte at the end: no glyph to
                    // it), by the text as Nuklear decodes it; the room made first, so the old text goes only once the
                    // new one is sure to fit
                    if (text.size() > static_cast <std::size_t>(std::numeric_limits <int>::max())) {
                        throw std::bad_alloc(); // (Nuklear's strings count in int)
                    }
                    const detail::glyph_run run = detail::leading_glyphs(text, std::numeric_limits <int>::max());
                    if (!detail::replace_bytes(m_edit, 0, m_edit.string.buffer.allocated,
                                               text.substr(0, static_cast <std::size_t>(run.bytes)))) {
                        throw std::bad_alloc();
                    }
                    m_edit.cursor = m_edit.string.len;
                    m_edit.select_start = m_edit.cursor;
                    m_edit.select_end = m_edit.cursor;
                    return true;
                });
            }

            /**
             * @brief Removes all the text, as one step of the undo history (none for no text).
             * @throws std::bad_alloc if the history can't record the step (the text is removed, and the history
             *         emptied).
             */
            void clear() { set_text({}); }
            /// Selects all the text.
            void select_all() { nk_textedit_select_all(&m_edit); }
            /**
             * @brief Deletes the selection, as one step of the undo history. Copying it to the clipboard is the
             * field's job (edit_flags::clipboard), not this function's.
             * @return True if there was a selection to delete.
             * @throws std::bad_alloc if the history can't record the step (the selection is deleted, and the history
             *         emptied).
             */
            bool cut() { return change_from_code([&] { return nk_textedit_cut(&m_edit) != 0; }); }
            /**
             * @brief Inserts text at the cursor, replacing the selection if there is one, as one step of the undo
             * history.
             * @param text The text to insert (UTF-8), as Nuklear decodes it (see detail::paste_utf8); empty inserts
             * nothing.
             * @return True if text was inserted.
             * @throws std::bad_alloc if the text can't grow (nothing changes then), or if the history can't record
             *         the step (the text is inserted, and the history emptied).
             */
            bool paste(std::string_view text) {
                return change_from_code([&] { return detail::paste_utf8(m_edit, text); });
            }

            /**
             * @brief Undoes the last step, if any: its text goes back, with the caret and the selection it had before.
             * The field scrolls to the caret when next placed. It allocates nothing: the text it puts back is one the
             * editor held, and its memory never shrinks.
             * @throws std::bad_alloc only if native() gave the text a smaller buffer than it had (nothing changes then).
             */
            void undo() { (void) undo_step(); }

            /**
             * @brief Redoes the last undone step, if any: its text goes back, with the caret after it and no
             * selection. The field scrolls to the caret when next placed. It allocates nothing, as undo().
             * @throws std::bad_alloc only if native() gave the text a smaller buffer than it had (nothing changes then).
             */
            void redo() { (void) redo_step(); }

            /// There is a step to undo (as undo() would find it).
            [[nodiscard]] bool can_undo() const noexcept { return in_step() && m_history.can_undo(); }
            /// There is a step to redo (as redo() would find it).
            [[nodiscard]] bool can_redo() const noexcept { return in_step() && m_history.can_redo(); }
            /// Empties the undo history: after loading a document, or after changing the text through native().
            void clear_history() noexcept {
                m_history.clear();
                m_known_bytes = text().size();
            }

            /// Returns Nuklear's editor state, for calls the class doesn't wrap (their changes aren't recorded).
            [[nodiscard]] nk_text_edit& native() noexcept { return m_edit; }
            /// Returns Nuklear's editor state, read-only.
            [[nodiscard]] const nk_text_edit& native() const noexcept { return m_edit; }

        private:
            friend struct detail::text_editor_access;

            /// undo(): returns whether a step was undone.
            bool undo_step() {
                sync();
                if (!m_history.can_undo()) {
                    return false;
                }
                const detail::text_change& step = m_history.next_undo();
                if (!holds(step.at, step.inserted)) {
                    clear_history(); // (changed through native() without its length changing)
                    return false;
                }
                if (!detail::replace_bytes(m_edit, step.at, step.inserted.size(), step.removed)) {
                    throw std::bad_alloc(); // (a text it held fits: only a buffer native() made smaller doesn't)
                }
                m_edit.cursor = step.before.cursor;
                m_edit.select_start = step.before.select_start;
                m_edit.select_end = step.before.select_end;
                m_edit.has_preferred_x = 0;
                detail::clamp_text_edit(m_edit);
                m_history.undone();
                m_known_bytes = text().size();
                m_follow_caret = true;
                return true;
            }

            /// redo(): returns whether a step was redone.
            bool redo_step() {
                sync();
                if (!m_history.can_redo()) {
                    return false;
                }
                const detail::text_change& step = m_history.next_redo();
                if (!holds(step.at, step.removed)) {
                    clear_history(); // (changed through native() without its length changing)
                    return false;
                }
                if (!detail::replace_bytes(m_edit, step.at, step.removed.size(), step.inserted)) {
                    throw std::bad_alloc(); // (as in undo_step)
                }
                m_edit.cursor = detail::glyphs_before(m_edit, step.at + step.inserted.size());
                m_edit.select_start = m_edit.cursor;
                m_edit.select_end = m_edit.cursor;
                m_edit.has_preferred_x = 0;
                m_history.redone();
                m_known_bytes = text().size();
                m_follow_caret = true;
                return true;
            }

            /// Nuklear refuses changes in its "view" mode, which a new editor starts in; changes from code always apply
            template<typename Change>
            bool editing(Change&& change) {
                const unsigned char mode = m_edit.mode;
                m_edit.mode = NK_TEXT_EDIT_MODE_INSERT;
                const bool done = std::forward <Change>(change)();
                m_edit.mode = mode;
                return done;
            }

            /// A change made through the class: one step of its own, found around the selection and the caret.
            template<typename Change>
            bool change_from_code(Change&& change) {
                sync();
                const std::string old(text());
                const detail::text_selection before{m_edit.cursor, m_edit.select_start, m_edit.select_end};
                const bool done = editing(std::forward <Change>(change));
                detail::forget_nuklear_history(m_edit);
                note_change(old, before, detail::change_start(old, before), detail::glyph_offset(text(), m_edit.cursor),
                            [](const detail::text_change&) { return detail::change_kind::other; });
                m_history.end_run();
                return done;
            }

            /**
             * Puts back @p old, the text the history had before the field's frame, with the caret and selection
             * @p before: the frame's edits are dropped. Allocates nothing (the buffer held @p old).
             */
            void restore(std::string_view old, const detail::text_selection& before) noexcept {
                (void) detail::replace_bytes(m_edit, 0, text().size(), old);
                m_edit.cursor = before.cursor;
                m_edit.select_start = before.select_start;
                m_edit.select_end = before.select_end;
                detail::clamp_text_edit(m_edit);
            }

            /**
             * Records the change from @p old (see detail::difference for @p start and @p end), of the kind @p kind_of
             * gives it. If that throws, the history no longer matches the text: it is emptied.
             */
            template<typename KindOf>
            void note_change(std::string_view old, const detail::text_selection& before, std::size_t start,
                             std::size_t end, KindOf&& kind_of) {
                try {
                    if (std::optional <detail::text_change> change = detail::difference(old, text(), start, end)) {
                        change->before = before;
                        const detail::change_kind kind = kind_of(*change);
                        if (kind == detail::change_kind::typing) {
                            for (detail::text_change& piece : detail::typed_pieces(std::move(*change))) {
                                m_history.record(std::move(piece), kind);
                            }
                        } else {
                            m_history.record(std::move(*change), kind);
                        }
                    }
                    m_known_bytes = text().size();
                } catch (...) {
                    clear_history();
                    throw;
                }
            }

            /// The text is as the history left it (as far as its length tells).
            [[nodiscard]] bool in_step() const noexcept { return text().size() == m_known_bytes; }

            /// Empties the history if the text changed outside it (through native()).
            void sync() noexcept {
                if (!in_step()) {
                    clear_history();
                }
            }

            /// The text holds @p bytes at byte @p at.
            [[nodiscard]] bool holds(std::size_t at, std::string_view bytes) const noexcept {
                const std::string_view t = text();
                return at <= t.size() && bytes.size() <= t.size() - at && t.substr(at, bytes.size()) == bytes;
            }

            nk_text_edit m_edit{};
            detail::text_history m_history;
            std::size_t m_known_bytes = 0; ///< the text's length as the history last left it
            bool m_follow_caret = false;   ///< an undo or a redo moved the caret: the field scrolls to it
    };

    // =========================================================================
    // nkx::edit
    // =========================================================================

    namespace detail {
        /// Extra room a std::string field gets each frame: typing adds at most NK_INPUT_MAX bytes per frame, a longer
        /// paste is cut to this.
        inline constexpr std::size_t edit_headroom = 1024;

        /// Number of characters in UTF-8 `text`, as a password field shows them: one per lead byte; stray
        /// continuation bytes go with a neighbour (utf8_offset), and a text of them alone is one character.
        [[nodiscard]] inline std::size_t utf8_length(std::string_view text) noexcept {
            const auto leads = static_cast <std::size_t>(std::count_if(text.begin(), text.end(), [](char c) {
                return (static_cast <unsigned char>(c) & 0xC0u) != 0x80u;
            }));
            return leads == 0 && !text.empty() ? 1 : leads; // (stray bytes alone are one character)
        }

        /// Byte offset of code point `index` (or the end). Stray continuation bytes go with the character before
        /// them, those at the start with the first.
        [[nodiscard]] inline std::size_t utf8_offset(std::string_view text, std::size_t index) noexcept {
            if (index == 0) {
                return 0;
            }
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
         * @brief The width of a row's glyphs before the cursor, measured as Nuklear's nk_text_calculate_text_bounds
         * measures it for nk_do_edit's cursor: glyph by glyph, '\r' adding nothing. Past a '\r' Nuklear doesn't
         * measure the next glyph again, so that glyph counts as wide as the '\r': mirrored, so the caret stays where
         * Nuklear draws it.
         * @param font The field's font.
         * @param row The row's text before the cursor (no '\n').
         * @return The width.
         */
        [[nodiscard]] inline float caret_row_width(const struct nk_user_font& font, std::string_view row) noexcept {
            const char* const begin = row.data();
            const int byte_len = static_cast <int>(row.size());
            if (byte_len <= 0) {
                return 0.0f;
            }
            nk_rune unicode = 0;
            int glyph_len = nk_utf_decode(begin, &unicode, byte_len);
            if (glyph_len == 0) {
                return 0.0f;
            }
            float glyph_width = font.width(font.userdata, font.height, begin, glyph_len);
            float line_width = 0.0f;
            int text_len = 0;
            while (text_len < byte_len && glyph_len != 0) {
                if (unicode == '\n') {
                    break;
                }
                if (unicode == '\r') {
                    ++text_len;
                    glyph_len = nk_utf_decode(begin + text_len, &unicode, byte_len - text_len);
                    continue;
                }
                text_len += glyph_len;
                line_width += glyph_width;
                glyph_len = nk_utf_decode(begin + text_len, &unicode, byte_len - text_len);
                glyph_width = font.width(font.userdata, font.height, begin + text_len, glyph_len);
            }
            return line_width;
        }

        /// One axis of the caret cut to the clip's: false when nothing of it is left. A caret of no extent on the
        /// axis (a style without a cursor width) stays, a point, while it is within the clip.
        [[nodiscard]] inline bool cut_to_clip(float& pos, float& size, float clip_pos, float clip_size) noexcept {
            if (size <= 0.0f) {
                return pos >= clip_pos && pos < clip_pos + clip_size;
            }
            const float low = std::max(pos, clip_pos);
            const float high = std::min(pos + size, clip_pos + clip_size);
            if (high <= low) {
                return false;
            }
            pos = low;
            size = high - low;
            return true;
        }

        /// Where nk_do_edit puts a field's caret, in the field's text (before its scroll), and the text's visible area
        struct caret_place {
            struct nk_rect area{}; ///< the visible text area
            float row_height = 0;  ///< a row: in a single-line field, the whole area
            float x = 0;           ///< the insertion point, from the text's left edge
            float y = 0;           ///< the top of the caret's row, from the text's top
        };

        /**
         * @brief Where nk_do_edit puts a field's caret, mirrored.
         *
         * The text area is the field's bounds less the edit style's padding and border, and less its scroll bar in a
         * multi-line field; rows are the font's height plus the style's row padding in a multi-line field, the whole
         * area in a single-line one. Inside the text, the cursor is after the glyphs of its line before it
         * (caret_row_width); at the text's end, after the last line's glyphs as nk_do_edit sums them ('\r' counted);
         * past the end (an application shortened the text), at the text's start.
         *
         * @param ctx The context, with the style the field is placed with.
         * @param flags The field's Nuklear flags.
         * @param bounds The field's cell.
         * @param text The text the field shows (UTF-8; a password field's stars).
         * @param cursor The cursor, in glyphs from the text's start.
         * @return None without a font that measures.
         */
        [[nodiscard]] inline std::optional <caret_place> place_caret(const nk_context* ctx, nk_flags flags,
                                                                    nkx::rect bounds, std::string_view text,
                                                                    int cursor) noexcept {
            const struct nk_style_edit& style = ctx->style.edit;
            const struct nk_user_font* font = ctx->style.font;
            if (font == nullptr || font->width == nullptr) {
                return std::nullopt;
            }
            caret_place place;
            place.area.x = bounds.x + style.padding.x + style.border;
            place.area.y = bounds.y + style.padding.y + style.border;
            place.area.w = bounds.w - (2.0f * style.padding.x + 2.0f * style.border);
            place.area.h = bounds.h - (2.0f * style.padding.y + 2.0f * style.border);
            if ((flags & NK_EDIT_MULTILINE) != 0) {
                place.area.w = std::max(0.0f, place.area.w - style.scrollbar_size.x);
            }
            place.row_height = (flags & NK_EDIT_MULTILINE) != 0 ? font->height + style.row_padding : place.area.h;

            const char* const data = text.data();
            const int len = static_cast <int>(text.size());
            if (len > 0) {
                bool found = false;
                int total_lines = 1;
                float line_width = 0.0f;
                int text_len = 0;
                int glyphs = 0;
                int row_begin = 0;
                nk_rune unicode = 0;
                int glyph_len = nk_utf_decode(data, &unicode, len);
                float glyph_width = font->width(font->userdata, font->height, data, glyph_len);
                while (text_len < len && glyph_len != 0) {
                    if (glyphs == cursor) {
                        place.y = static_cast <float>(total_lines - 1) * place.row_height;
                        const auto row_length = static_cast <std::size_t>(text_len - row_begin);
                        place.x = caret_row_width(*font, std::string_view(data + row_begin, row_length));
                        found = true;
                        break; // (the rest of the text is measured only for a caret at its end)
                    }
                    if (unicode == '\n') {
                        ++total_lines;
                        line_width = 0.0f;
                        ++text_len;
                        ++glyphs;
                        row_begin = text_len;
                        glyph_len = nk_utf_decode(data + text_len, &unicode, len - text_len);
                        glyph_width = font->width(font->userdata, font->height, data + text_len, glyph_len);
                        continue;
                    }
                    ++glyphs;
                    text_len += glyph_len;
                    line_width += glyph_width;
                    glyph_len = nk_utf_decode(data + text_len, &unicode, len - text_len);
                    glyph_width = font->width(font->userdata, font->height, data + text_len, glyph_len);
                }
                if (!found && cursor == glyphs) { // at the text's end (glyphs: the text's glyph count)
                    place.x = line_width;
                    place.y = static_cast <float>(total_lines) * place.row_height - place.row_height;
                }
            }
            return place;
        }

        /**
         * @brief The caret of a field that has the keyboard: the insertion point, where Nuklear's nk_do_edit puts its
         * line caret (place_caret), cut to the part of the field Nuklear shows.
         *
         * The caret is as wide as the style's cursor and as tall as the font, centred in its row, moved by the field's
         * scroll offset, and cut to the text area within the window's clip, as Nuklear's scissor cuts what it draws.
         *
         * Nuklear draws a line caret there at a line's end; inside the text it highlights the next glyph instead,
         * and with a selection it draws none: the insertion point is reported all the same.
         *
         * @param ctx The context, with the style the field was placed with, in the field's window.
         * @param events What the field reported (Nuklear's NK_EDIT_* events).
         * @param flags The field's Nuklear flags.
         * @param bounds The field's cell.
         * @param text The text the field shows (UTF-8; a password field's stars).
         * @param cursor The cursor, in glyphs from the text's start.
         * @param scroll The field's scroll offset, as Nuklear drew it.
         * @return The caret's visible part, in the context's coordinates; none while the field doesn't have the
         *         keyboard, while the caret is scrolled or clipped out of view, or without a font that measures.
         */
        [[nodiscard]] inline std::optional<nkx::rect> caret_of(const nk_context* ctx, nk_flags events, nk_flags flags,
                                                               nkx::rect bounds, std::string_view text, int cursor,
                                                               struct nk_vec2 scroll) noexcept {
            if ((events & NK_EDIT_ACTIVE) == 0 || ctx->current == nullptr) {
                return std::nullopt;
            }
            const std::optional <caret_place> place = place_caret(ctx, flags, bounds, text, cursor);
            if (!place) {
                return std::nullopt;
            }
            // The clip Nuklear draws the field's text and caret under
            const struct nk_rect& area = place->area;
            const struct nk_rect& outer = ctx->current->buffer.clip; // nk_do_edit's old_clip: it puts it back
            struct nk_rect clip{};
            clip.x = std::max(outer.x, area.x);
            clip.y = std::max(outer.y, area.y);
            clip.w = std::max(0.0f, std::min(outer.x + outer.w, area.x + area.w) - clip.x);
            clip.h = std::max(0.0f, std::min(outer.y + outer.h, area.y + area.h) - clip.y);

            const struct nk_user_font* font = ctx->style.font;
            nkx::rect caret{};
            caret.w = ctx->style.edit.cursor_size;
            caret.h = font->height;
            caret.x = area.x + place->x - scroll.x;
            caret.y = area.y + place->y + place->row_height / 2.0f - caret.h / 2.0f;
            caret.y -= scroll.y;
            if (!cut_to_clip(caret.x, caret.w, clip.x, clip.w) || !cut_to_clip(caret.y, caret.h, clip.y, clip.h)) {
                return std::nullopt;
            }
            return caret;
        }

        /**
         * @brief Scrolls the text of the field Nuklear places next so its caret shows, before Nuklear draws it: after
         * an undo or a redo, which Nuklear's own scrolling doesn't see (it follows the caret only in a frame in which
         * it handled a key). Sideways as nk_do_edit follows the caret; up or down just far enough to show its row.
         * Called while the window is built.
         */
        inline void follow_caret(const nk_context* ctx, nk_text_edit& ed, nk_flags flags,
                                 std::string_view text) noexcept {
            const std::optional <caret_place> place = place_caret(ctx, flags, peek_widget_bounds(ctx), text,
                                                                  ed.cursor);
            if (!place) {
                return;
            }
            const struct nk_rect& area = place->area;
            struct nk_vec2& scroll = ed.scrollbar;
            const auto whole = [](float v) { return static_cast <float>(static_cast <int>(v)); };
            if ((flags & NK_EDIT_NO_HORIZONTAL_SCROLL) == 0) {
                // (nk_do_edit scrolls in the area less the caret's width)
                const float width = std::max(0.0f, area.w - ctx->style.edit.cursor_size);
                const float step = width * 0.25f;
                if (place->x < scroll.x) {
                    scroll.x = whole(std::max(0.0f, place->x - step));
                }
                if (place->x >= scroll.x + width) {
                    scroll.x = whole(std::max(0.0f, place->x - width + step));
                }
            } else {
                scroll.x = 0.0f;
            }
            if ((flags & NK_EDIT_MULTILINE) != 0) {
                if (place->y < scroll.y) {
                    scroll.y = std::max(0.0f, place->y);
                }
                if (place->y > scroll.y + area.h - place->row_height) {
                    scroll.y = place->y - area.h + place->row_height;
                }
            } else {
                scroll.y = 0.0f;
            }
        }

        /// A field with Nuklear flags `flags` uses Enter itself (a new line): multi-line, Enter not committing it.
        /// The toolkit's Enter (a default button, a dialog's answer) leaves it to the field.
        [[nodiscard]] constexpr bool takes_enter(nk_flags flags) noexcept {
            return (flags & NK_EDIT_MULTILINE) != 0 && (flags & NK_EDIT_SIG_ENTER) == 0;
        }

        /**
         * The result of the field `name` (its Nuklear identity), placed with Nuklear flags `flags`. Nuklear checks
         * hover only on the field that has the keyboard (and only then asks for the text cursor), so hover and
         * entered come from the mouse here, and a hovered field asks for the text cursor (nkx::wanted_cursor) as
         * Nuklear does for the focused one.
         */
        [[nodiscard]] inline edit_result make_edit_result(nk_context* ctx, nk_hash name, nk_flags flags, bool changed,
                                                          nk_flags events, bool requested, widget_state s,
                                                          std::optional<nkx::rect> caret) noexcept {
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
            // Lost: as Nuklear saw it in the field's call, or since the field last told it had the keyboard
            const bool focused = (events & NK_EDIT_ACTIVE) != 0;
            const bool lost = note_edit_focus(ctx, name, focused) || (events & NK_EDIT_DEACTIVATED) != 0;
            if (focused) {
                // With the keyboard, a multi-line field tells the toolkit it uses Enter, as the toolkit's own
                // fields do (in a toolkit window it isn't one of the window's controls: its Enter would press the
                // default button too)
                note_edit_enter(ctx, name, takes_enter(flags));
            }
            if (focused && (requested || (events & NK_EDIT_ACTIVATED) != 0)) {
                // The field took the window's keys (asked for them, or clicked): a property being typed into or
                // dragged ends, its text committed (Nuklear's property would go on taking them). Not a field a raw
                // Nuklear property woke (nk_property marks the window's field state active, naming none)
                end_property(ctx, ctx->current);
            }
            return edit_result{
                changed,
                focused,
                (events & NK_EDIT_ACTIVATED) != 0,
                lost,
                (events & NK_EDIT_COMMITTED) != 0,
                s.hovered,
                s.entered,
                s.exited,
                s.bounds,
                caret
            };
        }

        /**
         * @brief After the Nuklear call of the window's field `name` (its identity: the window's field count before it):
         * a field nk_widget didn't place, scrolled or clipped out of view, Nuklear didn't count either, and the
         * window's next field would take its identity, its keyboard and its keys. Counts it, and a field out of view
         * lets the keyboard go.
         */
        inline void count_unplaced_field(nk_context* ctx, nk_hash name) noexcept {
            nk_edit_state& e = ctx->current->edit;
            if (e.seq != name) {
                return; // (placed: counted)
            }
            ++e.seq;
            if (e.active && e.name == name) {
                e.active = nk_false;
                e.name = 0;
            }
        }

        /**
         * @brief Nuklear gives the next field, if it has the keyboard, this frame's keys and typed text only if:
         * - it is not read-only (edit_flags::read_only, or its widgets disabled) and its window is not ROM
         *   (nk_edit_buffer);
         * - it is not scrolled or clipped out of view (nk_widget places no such widget; the wrapper counts it, and
         *   takes the keyboard from it: count_unplaced_field);
         * - no left click outside it takes the keyboard first (nk_do_edit).
         *
         * Tested as Nuklear tests them, on the bounds it will give the field (detail::peek_widget_bounds). Called
         * while the window is built.
         */
        [[nodiscard]] inline bool field_takes_keys(const nk_context* ctx, nk_flags flags) noexcept {
            const nk_window* win = ctx->current;
            if ((flags & NK_EDIT_READ_ONLY) != 0 || win->widgets_disabled != 0 ||
                (win->layout->flags & NK_WINDOW_ROM) != 0) {
                return false;
            }
            const auto whole = [](float v) { return static_cast <float>(static_cast <int>(v)); };
            const struct nk_rect b = peek_widget_bounds(ctx);
            const struct nk_rect c = nk_rect(whole(win->layout->clip.x), whole(win->layout->clip.y),
                                             whole(win->layout->clip.w), whole(win->layout->clip.h));
            const bool visible = b.x < c.x + c.w && c.x < b.x + b.w && b.y < c.y + c.h && c.y < b.y + b.h;
            const struct nk_input* in = &ctx->input;
            const struct nk_mouse_button& left = in->mouse.buttons[NK_BUTTON_LEFT];
            const struct nk_vec2 at = in->mouse.pos;
            const bool inside = b.x <= at.x && at.x < b.x + b.w && b.y <= at.y && at.y < b.y + b.h;
            return visible && !(left.clicked != 0 && left.down != 0 && !inside);
        }

        /// Hides a key's press from Nuklear while it lives (the field took it), then shows it again to the widgets
        /// and the application after.
        class hidden_key {
            public:
                hidden_key(nk_context* ctx, nk_keys key) noexcept
                    : m_key(ctx->input.keyboard.keys[key]), m_pressed(m_key) {
                    m_key.clicked = 0;
                }
                ~hidden_key() { m_key = m_pressed; }
                hidden_key(const hidden_key&) = delete;
                hidden_key& operator=(const hidden_key&) = delete;

            private:
                struct nk_key& m_key;
                struct nk_key m_pressed;
        };

        /// Hides Ctrl+Z and Ctrl+Y from the field Nuklear places while it lives: the wrapper's fields never use
        /// Nuklear's undo (a text_editor's field takes them itself, before).
        class hidden_undo_keys {
            public:
                explicit hidden_undo_keys(nk_context* ctx) noexcept
                    : m_undo(ctx, NK_KEY_TEXT_UNDO), m_redo(ctx, NK_KEY_TEXT_REDO) {}

            private:
                hidden_key m_undo;
                hidden_key m_redo;
        };

        /// What this frame's input asks of a field with the keyboard, read before Nuklear's call (which takes the
        /// typed text)
        struct frame_edits {
            bool typed = false;        ///< text typed, Enter or Tab
            int text_glyphs = 0;       ///< the glyphs of the text typed (not Enter's or Tab's)
            bool enter_or_tab = false; ///< Enter or Tab
            bool backspace = false;    ///< Backspace
            bool del = false;          ///< Delete
            bool paste = false;        ///< Ctrl+V
            bool cut = false;          ///< Ctrl+X
        };

        [[nodiscard]] inline frame_edits read_frame_edits(const struct nk_input& in) noexcept {
            frame_edits keys;
            keys.text_glyphs = in.keyboard.text_len > 0 ? nk_utf_len(in.keyboard.text, in.keyboard.text_len) : 0;
            keys.enter_or_tab = nk_input_is_key_pressed(&in, NK_KEY_ENTER) != 0 ||
                                nk_input_is_key_pressed(&in, NK_KEY_TAB) != 0;
            keys.typed = in.keyboard.text_len > 0 || keys.enter_or_tab;
            keys.backspace = nk_input_is_key_pressed(&in, NK_KEY_BACKSPACE) != 0;
            keys.del = nk_input_is_key_pressed(&in, NK_KEY_DEL) != 0;
            keys.paste = nk_input_is_key_pressed(&in, NK_KEY_PASTE) != 0;
            keys.cut = nk_input_is_key_pressed(&in, NK_KEY_CUT) != 0;
            return keys;
        }

        /**
         * @brief This frame's input may move a field's caret or selection besides what it edits there (nk_do_edit's
         * keys and mouse): a key that moves them, the left button down, a right click (it selects a word). A password
         * field can't tell where its stars went then.
         */
        [[nodiscard]] inline bool frame_moves_caret(const struct nk_input& in) noexcept {
            for (const nk_keys k : {NK_KEY_LEFT, NK_KEY_RIGHT, NK_KEY_UP, NK_KEY_DOWN, NK_KEY_TEXT_LINE_START,
                                    NK_KEY_TEXT_LINE_END, NK_KEY_TEXT_START, NK_KEY_TEXT_END, NK_KEY_TEXT_WORD_LEFT,
                                    NK_KEY_TEXT_WORD_RIGHT, NK_KEY_TEXT_SELECT_ALL}) {
                if (nk_input_is_key_pressed(&in, k) != 0) {
                    return true;
                }
            }
            return in.mouse.buttons[NK_BUTTON_LEFT].down != 0 ||
                   (in.mouse.buttons[NK_BUTTON_RIGHT].clicked != 0 && in.mouse.buttons[NK_BUTTON_RIGHT].down != 0);
        }

        /// The most text one frame of a field's keys inserts besides a paste (which makes its own room): the typed
        /// text, Enter's line break and Tab's four spaces
        inline constexpr std::size_t frame_typing_room = NK_INPUT_MAX + 1 + 4;

        /**
         * @brief The kind of a change a text_editor's field made in a frame, for joining runs into one undo step:
         * typing (over what follows the caret in replace mode), a Backspace or a Delete, each alone in the frame and
         * with no selection; anything else is change_kind::other.
         * @param change The change.
         * @param selection There was a selection before it.
         * @param caret_before The caret's byte before it.
         * @param caret_after The caret's byte after it.
         * @param keys What the frame asked.
         */
        [[nodiscard]] inline change_kind kind_of_change(const text_change& change, bool selection,
                                                        std::size_t caret_before, std::size_t caret_after,
                                                        const frame_edits& keys) noexcept {
            if (selection || keys.paste || keys.cut) {
                return change_kind::other;
            }
            if (keys.typed && !keys.backspace && !keys.del && !change.inserted.empty() &&
                change.at == caret_before && caret_after == change.at + change.inserted.size()) {
                return change_kind::typing;
            }
            if (keys.typed || !change.inserted.empty() || change.removed.empty() || caret_after != change.at) {
                return change_kind::other;
            }
            if (keys.backspace && !keys.del && change.at + change.removed.size() == caret_before) {
                return change_kind::deleting_back;
            }
            if (keys.del && !keys.backspace && change.at == caret_before) {
                return change_kind::deleting_forward;
            }
            return change_kind::other;
        }

        /// What nkx::edit needs of a text_editor that its users don't
        struct text_editor_access {
            /// Empties the history if the text changed through native().
            static void sync(text_editor& e) noexcept { e.sync(); }

            /// An undo or a redo moved the caret since the field was last placed (and now it scrolls to it).
            [[nodiscard]] static bool take_follow(text_editor& e) noexcept {
                return std::exchange(e.m_follow_caret, false);
            }

            /// The next change starts a step of its own.
            static void end_run(text_editor& e) noexcept { e.m_history.end_run(); }

            /// text_editor::undo(), returning whether a step was undone.
            static bool undo(text_editor& e) { return e.undo_step(); }

            /// text_editor::redo(), returning whether a step was redone.
            static bool redo(text_editor& e) { return e.redo_step(); }
            static void restore(text_editor& e, std::string_view old, const text_selection& before) noexcept {
                e.restore(old, before);
            }

            /**
             * @brief Typing that left the text as it was (in replace mode, over the same characters) carries the
             * open typing run on, as typing that changed it would.
             * @param e The editor, after the field's frame.
             * @param before The caret and selection before Nuklear's call.
             * @param keys What the frame asked.
             * @return True if the run goes on (the caret's move doesn't end it).
             */
            static bool carry_typing(text_editor& e, const text_selection& before, const frame_edits& keys) {
                const nk_text_edit& ed = e.m_edit;
                if (keys.text_glyphs == 0 || keys.enter_or_tab || keys.backspace || keys.del || keys.paste ||
                    keys.cut || before.select_start != before.select_end || ed.mode != NK_TEXT_EDIT_MODE_REPLACE ||
                    ed.cursor != before.cursor + keys.text_glyphs) {
                    return false;
                }
                const std::string_view now = e.text();
                const std::size_t at = glyph_offset(now, before.cursor);
                const std::string over(now.substr(at, glyph_offset(now, ed.cursor) - at));
                const std::vector <text_change> pieces = typed_pieces(text_change{at, over, over, before});
                // (what follows a space it typed over changes nothing: it is no step of its own)
                return e.m_history.extend(pieces.front(), change_kind::typing) && pieces.size() == 1;
            }

            /// Records what the field changed in a frame: from @p old, with the caret and selection @p before.
            static void note_field_change(text_editor& e, std::string_view old, const text_selection& before,
                                          const frame_edits& keys) {
                const bool selection = before.select_start != before.select_end;
                const std::size_t caret_before = glyph_offset(old, before.cursor);
                const std::size_t caret_after = glyph_offset(e.text(), e.m_edit.cursor);
                e.note_change(old, before, change_start(old, before), caret_after, [&](const text_change& change) {
                    return kind_of_change(change, selection, caret_before, caret_after, keys);
                });
            }
        };

        /// The field's preconditions: a debug build traps on a broken one; in a release build the field does nothing
        /// (false is returned; inside a window the cell is left empty).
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

        /// A password field's real text rebuilt (unmask), and where its inserted run is
        struct unmasked_text {
            std::string text;
            std::size_t masked_begin = 0; ///< The run's first byte in the masked text.
            std::size_t masked_end = 0;   ///< The byte after the run in the masked text.
            std::size_t real_begin = 0;   ///< The run's first byte in `text`.
        };

        /**
         * @brief Rebuilds the real text of a password field from its masked edit.
         *
         * The field showed `n` stars, one per character of `real`; after Nuklear's edit it holds `masked` (stars for
         * kept characters, typed characters as themselves), whose glyphs, the cursor's and selection's units, are
         * counted as Nuklear counts them (a stray byte typed or pasted is a glyph of its own). One deleted range
         * and/or one inserted run is recovered from the cursor and selection before and after. Returns nothing when
         * this frame's edits can't be explained that way (e.g. a deletion and an insertion at different places in one
         * frame); the change is then dropped.
         */
        [[nodiscard]] inline std::optional <unmasked_text> unmask(std::string_view real, std::string_view masked,
                                                                  const edit_focus_state& before,
                                                                  const edit_focus_state& after) {
            const std::size_t n = utf8_length(real);
            const auto m = static_cast <std::size_t>(leading_glyphs(masked, std::numeric_limits <int>::max()).glyphs);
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
            const std::size_t ins_begin = glyph_offset(masked, static_cast <int>(start));
            const std::size_t ins_end = glyph_offset(masked, static_cast <int>(start + inserted));
            const auto is_star = [](char c) { return c == '*'; };
            if (!std::all_of(masked.begin(), masked.begin() + static_cast <std::ptrdiff_t>(ins_begin), is_star) ||
                !std::all_of(masked.begin() + static_cast <std::ptrdiff_t>(ins_end), masked.end(), is_star)) {
                return std::nullopt;
            }

            unmasked_text u{.text = {}, .masked_begin = ins_begin, .masked_end = ins_end,
                            .real_begin = utf8_offset(real, start)};
            u.text.reserve(real.size() + (ins_end - ins_begin));
            u.text.append(real.substr(0, u.real_begin));
            u.text.append(masked.substr(ins_begin, ins_end - ins_begin));
            u.text.append(real.substr(utf8_offset(real, start + removed)));
            return u;
        }

        /**
         * @brief Where a glyph boundary of the masked text (Nuklear's cursor or selection end) is among the stars the
         * rebuilt text shows: a stray byte typed or pasted, a glyph of Nuklear's, joins a character there.
         */
        [[nodiscard]] inline int star_at(const unmasked_text& u, std::string_view masked, int glyph) noexcept {
            const std::size_t at = glyph_offset(masked, glyph);
            if (at <= u.masked_begin) {
                return static_cast <int>(at); // (stars before the run: a byte each)
            }
            const std::string_view text = u.text;
            const std::size_t run_end = u.real_begin + (u.masked_end - u.masked_begin);
            const std::size_t byte = at <= u.masked_end
                                         ? u.real_begin + (at - u.masked_begin)
                                         : run_end + utf8_offset(text.substr(run_end), at - u.masked_end);
            return static_cast <int>(utf8_length(text.substr(0, byte)));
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
         * Nuklear gives the field with the keyboard the cursor and selection the last frame left, as it adopts them
         * (nk_edit_string): the cursor at the end with NK_EDIT_NO_CURSOR (a raw flag, through
         * nkx::flags<edit_flags>), no selection without edit_flags::selectable. Puts the window's state of the next
         * field nk_edit_string builds, if it has the keyboard, as Nuklear will adopt it, and inside its `glyphs`
         * glyphs: past the end of a text the application shortened, Nuklear's copy would read past the text. Called
         * before the field's state is read (focus_before), so the state read is the one Nuklear edits.
         */
        inline void settle_edit_state(nk_context* ctx, nk_flags flags, int glyphs) noexcept {
            struct nk_window* win = ctx->current;
            if (win == nullptr || win->edit.active == 0 || win->edit.name != win->edit.seq) {
                return;
            }
            nk_edit_state& e = win->edit;
            e.cursor = (flags & NK_EDIT_NO_CURSOR) != 0 ? glyphs : std::clamp(e.cursor, 0, glyphs);
            if ((flags & NK_EDIT_SELECTABLE) != 0) {
                e.sel_start = std::clamp(e.sel_start, 0, glyphs);
                e.sel_end = std::clamp(e.sel_end, 0, glyphs);
            } else {
                e.sel_start = e.cursor;
                e.sel_end = e.cursor;
            }
        }

        /**
         * A text_editor keeps its cursor and selection between frames, and the application may change its text
         * (native()) and its selection (an undo puts one back). Moves them inside the text, and, if the field has the
         * keyboard, as nk_edit_buffer will adopt them (see settle_edit_state), so the state read before the call is
         * the one Nuklear edits.
         */
        inline void settle_text_edit(nk_text_edit& ed, nk_flags flags, bool focused) noexcept {
            clamp_text_edit(ed);
            if (!focused) {
                return;
            }
            if ((flags & NK_EDIT_NO_CURSOR) != 0) {
                ed.cursor = ed.string.len;
            }
            if ((flags & NK_EDIT_SELECTABLE) == 0) {
                ed.select_start = ed.cursor;
                ed.select_end = ed.cursor;
            }
        }

        /// After a string field whose frame is dropped: its caret and selection as they were, if it has the keyboard.
        inline void restore_focus_state(nk_context* ctx, nk_hash name, const edit_focus_state& before) noexcept {
            nk_edit_state& e = ctx->current->edit;
            if (before.focused && e.active && e.name == name) {
                e.cursor = before.cursor;
                e.sel_start = before.sel_start;
                e.sel_end = before.sel_end;
            }
        }

        /// Puts a std::string field's text back to its length, however the field ends (a throw included).
        struct text_to_length {
            std::string& text;
            const std::size_t& length;
            text_to_length(std::string& s, const std::size_t& n) noexcept : text(s), length(n) {}
            text_to_length(const text_to_length&) = delete;
            text_to_length& operator =(const text_to_length&) = delete;
            ~text_to_length() { text.resize(length); } // (shrinking: no allocation)
        };

        /**
         * @brief The field itself: edits the `length` bytes of text at `data`, which has room for `limit` bytes plus
         * one spare byte (Nuklear's), and updates `length`. Shared by every storage form. If the clipboard's
         * callback failed in Nuklear's call, the frame changes nothing (the storage form throws the failure).
         */
        inline edit_result edit_text(context_ref ctx, const edit_options& options, char* data, std::size_t& length,
                                     std::size_t limit) {
            nk_context* native = ctx.native();
            if (options.focus) {
                nk_edit_focus(native, to_nk(options.flags));
            }
            length = std::min(length, limit);
            // The glyphs Nuklear edits: the text's, or a password's stars, one per character
            const std::size_t chars = options.password ? utf8_length(std::string_view(data, length)) : 0;
            const int glyphs = options.password ? static_cast <int>(chars) : nk_utf_len(data, static_cast <int>(length));
            settle_edit_state(native, to_nk(options.flags), glyphs);
            const nk_hash name = native->current->edit.seq;
            const edit_focus_state before = focus_before(native);
            const int room = static_cast <int>(limit + 1);

            if (!options.password) {
                // Only a field with the keyboard, or that takes it with this frame's click, can change (typing in
                // the same frame goes in)
                const bool may_change = before.focused || nk_input_is_mouse_pressed(&native->input, NK_BUTTON_LEFT) != 0;
                std::string& old = edit_scratch_old();
                if (may_change) {
                    old.assign(data, length);
                }
                int len = static_cast <int>(length);
                const auto [events, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                    const hidden_undo_keys hidden(c); // (no history: Nuklear clears it each frame)
                    return nk_edit_string(c, to_nk(options.flags), data, &len, room, options.filter);
                });
                count_unplaced_field(native, name);
                length = static_cast <std::size_t>(std::max(len, 0));
                if (callback_failed() && may_change) {
                    // The clipboard's copy or paste failed: the frame changes nothing (a cut whose copy failed keeps
                    // its text); the storage form throws it once its text is in order
                    std::copy(old.begin(), old.end(), data);
                    length = old.size();
                    restore_focus_state(native, name, before);
                }
                const bool changed = may_change && std::string_view(data, length) != old;
                // (the field's editor is the context's own, for string fields: its state is the field's now)
                return make_edit_result(native, name, to_nk(options.flags), changed, events, options.focus, state,
                                        caret_of(native, events, to_nk(options.flags), state.bounds,
                                                 std::string_view(data, length), native->text_edit.cursor,
                                                 native->text_edit.scrollbar));
            }

            // Password: edit a row of stars, then rebuild the real text from what changed. In a frame that may also
            // move the caret, a deletion (stars alike) or a selection replaced (Left ends it first) can't be placed:
            // its change is dropped
            const bool moves_caret = frame_moves_caret(native->input);
            const std::string_view real(data, length);
            std::string& masked = edit_scratch_mask();
            masked.assign(chars, '*');
            masked.resize(limit + 1);
            int len = static_cast <int>(chars);
            const auto [events, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                const hidden_undo_keys hidden(c);
                return nk_edit_string(c, to_nk(options.flags), masked.data(), &len, room, options.filter);
            });
            count_unplaced_field(native, name);
            masked.resize(static_cast <std::size_t>(std::max(len, 0)));
            const edit_focus_state after = focus_after(native, name);
            const std::optional <nkx::rect> caret = caret_of(native, events, to_nk(options.flags), state.bounds,
                                                             masked, native->text_edit.cursor,
                                                             native->text_edit.scrollbar);

            bool changed = false;
            if (callback_failed()) {
                restore_focus_state(native, name, before); // (as above: the real text is untouched)
            } else if (!moves_caret &&
                       (masked.size() != chars || masked.find_first_not_of('*') != std::string::npos)) {
                if (auto rebuilt = unmask(real, masked, before, after); rebuilt && rebuilt->text.size() <= limit) {
                    changed = rebuilt->text != real;
                    std::copy(rebuilt->text.begin(), rebuilt->text.end(), data);
                    length = rebuilt->text.size();
                    // Nuklear's caret and selection, in the masked text's glyphs, among the stars the next frame shows
                    nk_edit_state& e = native->current->edit;
                    if (after.focused && e.active && e.name == name) {
                        e.cursor = star_at(*rebuilt, masked, e.cursor);
                        e.sel_start = star_at(*rebuilt, masked, e.sel_start);
                        e.sel_end = star_at(*rebuilt, masked, e.sel_end);
                    }
                }
            }
            return make_edit_result(native, name, to_nk(options.flags), changed, events, options.focus, state, caret);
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
     * - Fields are told apart by their order in the window, and one field per window has the keyboard. A field
     *   scrolled or clipped out of view counts too (unlike Nuklear's own fields, whose next one would take its
     *   place), and lets the keyboard go: edit_result::focus_lost. The fields of a group scrolled or clipped out of
     *   view are not placed at all (its body is skipped): the window's later fields take their places for that frame
     *   (placed last in its window, or in a window of its own, a group of fields avoids it).
     * - A password field shows one '*' per character and keeps the real text in `text`; it supports typing,
     *   deleting, pasting and replacing a selection. An edit in a frame that may also move the caret (a key that
     *   moves it, the mouse held), or an unusual mix of edits within one frame, is dropped: the stars can't tell
     *   where it went.
     *   Copying from it copies the stars.
     * - The field keeps no undo history (Nuklear's, cleared every frame, is not used): Ctrl+Z and Ctrl+Y do nothing.
     *   An nkx::text_editor keeps one.
     *
     * @param ctx The context.
     * @param options Flags, filter, length limit, focus request and password mode.
     * @param[in,out] text The text (UTF-8), edited in place.
     * @return What happened to the field this frame.
     * @throws What the context's clipboard callback threw (nkx::sdlpp's: an allocation failing), once Nuklear's call
     *         has returned: the frame changes nothing (a cut whose copy failed keeps its text). (So do the buffer
     *         overloads below.)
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
        edit_result result_of_edit;
        {
            const detail::text_to_length back{text, length};
            result_of_edit = detail::edit_text(ctx, options, text.data(), length, limit);
        }
        detail::rethrow_callback_failure(); // (a copy or a paste inside Nuklear; the text is in order)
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
        detail::rethrow_callback_failure(); // (a copy or a paste inside Nuklear; the text is in order)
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
        detail::rethrow_callback_failure(); // (a copy or a paste inside Nuklear; the text is in order)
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
        const edit_result result_of_edit = detail::edit_text(ctx, options, buffer.data(), length, limit);
        detail::rethrow_callback_failure(); // (a copy or a paste inside Nuklear; the text is in order)
        return result_of_edit;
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
     *
     * - The history is the editor's (see nkx::text_editor for its steps): Ctrl+Z undoes and Ctrl+Y (or Ctrl+R)
     *   redoes, before the frame's other keys. Undoing puts the caret and the selection back as they were before the
     *   step, redoing puts the caret after its text, and either scrolls the field to the caret (so do undo() and
     *   redo() called by code, when the field is next placed). Nuklear's own undo is not used.
     * - The keys reach the field only where Nuklear gives it the frame's keys: it has the keyboard, is not read-only,
     *   is not clipped out of view, and no click outside it takes the keyboard first.
     * - `changed` says the text differs from what the frame found, as for a string field (an undo and a redo in one
     *   frame are no change).
     *
     * @param ctx The context.
     * @param options Flags, filter and focus request; `max_length` and `password` don't apply.
     * @param editor The editor, edited in place.
     * @return What happened to the field this frame.
     * @throws std::bad_alloc where the text can't grow for the frame's typing (Nuklear's call is skipped: the frame's
     *         undo or redo, already made, stays), or the history can't record a change (which empties it).
     * @throws What the context's clipboard callback threw (nkx::sdlpp's: an allocation failing), once Nuklear's call
     *         has returned: the frame's typing changes nothing (a cut whose copy failed keeps its text), and the
     *         history records nothing.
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
        using access = detail::text_editor_access;
        nk_context* native = ctx.native();
        const nk_flags flags = detail::to_nk(options.flags);
        if (options.focus) {
            nk_edit_focus(native, flags);
        }
        const nk_hash name = native->current->edit.seq;
        const detail::edit_focus_state before = detail::focus_before(native);
        nk_text_edit& ed = editor.native();
        access::sync(editor);
        if (!before.focused) {
            access::end_run(editor); // (the field let go of the keyboard since its run, however it did)
        }
        // What may change: the text of a field with the keyboard, or that takes it with this frame's click (typing
        // in the same frame goes in)
        const bool may_change = before.focused || nk_input_is_mouse_pressed(&native->input, NK_BUTTON_LEFT) != 0;
        const std::string start = may_change ? std::string(editor.text()) : std::string{}; // as the frame found it
        bool stepped = false;                  // an undo or a redo by the field's keys changed the text
        if (before.focused) {
            // Ctrl+Z and Ctrl+Y are the field's, before the frame's other keys (and hidden from Nuklear below)
            const bool undo = nk_input_is_key_pressed(&native->input, NK_KEY_TEXT_UNDO) != 0;
            const bool redo = nk_input_is_key_pressed(&native->input, NK_KEY_TEXT_REDO) != 0;
            if ((undo || redo) && detail::field_takes_keys(native, flags)) {
                if (undo) {
                    stepped = access::undo(editor);
                }
                if (redo) {
                    stepped = access::redo(editor) || stepped;
                }
            }
        }
        detail::settle_text_edit(ed, flags, before.focused);
        if (access::take_follow(editor)) {
            detail::follow_caret(native, ed, flags, editor.text());
        }
        // The text Nuklear starts from: after the field's undo or redo
        const std::string after_steps = stepped ? std::string(editor.text()) : std::string{};
        const std::string& old = stepped ? after_steps : start;
        const detail::text_selection selected{ed.cursor, ed.select_start, ed.select_end};
        const detail::frame_edits keys = detail::read_frame_edits(native->input);
        if (may_change && !detail::reserve_text(ed, detail::frame_typing_room)) {
            throw std::bad_alloc(); // (Nuklear's own growth can't fail safely: it gets the room it may type into)
        }
        const auto [events, state] = [&] {
            const detail::hidden_undo_keys hidden(native);
            return detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                const nk_flags result = nk_edit_buffer(c, flags, &ed, options.filter);
                if ((result & NK_EDIT_ACTIVE) != 0) {
                    // nk_edit_buffer takes the mode from the window and doesn't keep it there (nk_edit_string does):
                    // an Insert, Replace or Escape key would last one frame. (A field it didn't place, clipped, has
                    // no say: its state is last frame's.)
                    c->current->edit.mode = ed.mode;
                }
                return result;
            });
        }();
        detail::count_unplaced_field(native, name);
        detail::forget_nuklear_history(ed);
        if (detail::callback_failed()) {
            // The clipboard's copy or paste failed: the frame changes nothing (a cut whose copy failed keeps its
            // text), and the failure is thrown before anything records
            if (may_change) {
                access::restore(editor, old, selected);
            }
            detail::rethrow_callback_failure();
        }
        const bool edited = may_change && editor.text() != old;
        if (edited) {
            access::note_field_change(editor, old, selected, keys);
        }
        const bool caret_moved = selected != detail::text_selection{ed.cursor, ed.select_start, ed.select_end};
        if ((events & NK_EDIT_DEACTIVATED) != 0 ||
            (!edited && caret_moved && !access::carry_typing(editor, selected, keys))) {
            access::end_run(editor); // (the caret moved, or the field let go: typing after that is another step)
        }
        return detail::make_edit_result(native, name, flags, may_change && editor.text() != start, events,
                                        options.focus, state,
                                        detail::caret_of(native, events, flags, state.bounds, editor.text(),
                                                         ed.cursor, ed.scrollbar));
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
