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
#include <nuklearpp/detail/text_edit.hh>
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
     * `[](const nk_text_edit*, nk_rune c) noexcept -> nk_bool { return c != ' '; }`. A filter checks each typed
     * character on its own, not the resulting text: what is typed, and in a multi-line field Tab's spaces
     * (edit_flags::allow_tab) and Enter's line break (Nuklear's number filters refuse both); a paste (Ctrl+V,
     * text_editor::paste) goes in unfiltered. It must not throw: Nuklear's C code calls it, and an exception may not
     * cross that.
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
        /// Which characters may be typed (see nkx::filter: it must not throw); null (the default) is any.
        nk_plugin_filter filter = nullptr;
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
        /// The field got the keyboard this frame from Nuklear (a click); not from a request: edit_options::focus,
        /// the toolkit's Tab, mnemonics and set_focus (which use it), or nk_edit_focus.
        bool focus_gained = false;
        bool focus_lost = false;   ///< The field lost the keyboard this frame.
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
             * @brief Replaces the text; the cursor goes to the end. Deleting the old text and inserting the new are
             * a step each of the undo history, when there is something to delete or insert. An old text of more
             * than NK_TEXTEDIT_UNDOCHARCOUNT (999) characters can't be kept: Nuklear empties the history, and only
             * the insertion is a step; a new text of more than 32767 characters empties it too (see
             * detail::paste_utf8).
             * @param text The new text (UTF-8), copied, as Nuklear decodes it (see detail::paste_utf8).
             */
            void set_text(std::string_view text) {
                editing([&] {
                    nk_textedit_select_all(&m_edit);
                    nk_textedit_delete_selection(&m_edit);
                    (void) detail::paste_utf8(m_edit, text); // (empty: nothing to paste)
                    return true;
                });
            }

            /// Removes all the text: a step of the undo history, as set_text deletes (none for no text; more than
            /// NK_TEXTEDIT_UNDOCHARCOUNT (999) characters empty the history).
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
             * @brief Inserts text at the cursor, replacing the selection if there is one. Inserting the text is a step
             * of the undo history, after one deleting the selection if there was one; a text of more than 32767
             * characters empties the history instead (see detail::paste_utf8).
             * @param text The text to insert (UTF-8), as Nuklear decodes it (see detail::paste_utf8); empty inserts
             * nothing.
             * @return True if text was inserted.
             */
            bool paste(std::string_view text) {
                return editing([&] { return detail::paste_utf8(m_edit, text); });
            }
            /// Undoes the last change, if any.
            void undo() { detail::undo_text_edit(m_edit); }
            /// Redoes the last undone change, if any (an undone insertion of about NK_TEXTEDIT_UNDOCHARCOUNT (999)
            /// characters or more, fewer while the history holds deleted ones, can't be: Nuklear kept no room for
            /// them, and the changes undone before it went with it).
            void redo() {
                detail::compact_redo(m_edit.undo);
                nk_textedit_redo(&m_edit);
            }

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

        /**
         * @brief The caret of a field that has the keyboard: the insertion point, where Nuklear's nk_do_edit puts its
         * line caret, cut to the part of the field Nuklear shows.
         *
         * Mirrors nk_do_edit. The text area is the field's bounds less the edit style's padding and border, and less
         * its scroll bar in a multi-line field; rows are the font's height plus the style's row padding in a
         * multi-line field, the whole area in a single-line one. Inside the text, the cursor is after the glyphs of
         * its line before it (caret_row_width); at the text's end, after the last line's glyphs as nk_do_edit sums
         * them ('\r' counted); past the end (an application shortened the text), at the text's start. The caret is
         * as wide as the style's cursor and as tall as the font, centred in its row, moved by the field's scroll
         * offset, and cut to the text area within the window's clip, as Nuklear's scissor cuts what it draws.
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
            const struct nk_style_edit& style = ctx->style.edit;
            const struct nk_user_font* font = ctx->style.font;
            if ((events & NK_EDIT_ACTIVE) == 0 || font == nullptr || font->width == nullptr ||
                ctx->current == nullptr) {
                return std::nullopt;
            }

            // The visible text area, and the clip Nuklear draws the field's text and caret under
            struct nk_rect area{};
            area.x = bounds.x + style.padding.x + style.border;
            area.y = bounds.y + style.padding.y + style.border;
            area.w = bounds.w - (2.0f * style.padding.x + 2.0f * style.border);
            area.h = bounds.h - (2.0f * style.padding.y + 2.0f * style.border);
            if ((flags & NK_EDIT_MULTILINE) != 0) {
                area.w = std::max(0.0f, area.w - style.scrollbar_size.x);
            }
            const float row_height = (flags & NK_EDIT_MULTILINE) != 0 ? font->height + style.row_padding : area.h;
            const struct nk_rect& outer = ctx->current->buffer.clip; // nk_do_edit's old_clip: it puts it back
            struct nk_rect clip{};
            clip.x = std::max(outer.x, area.x);
            clip.y = std::max(outer.y, area.y);
            clip.w = std::max(0.0f, std::min(outer.x + outer.w, area.x + area.w) - clip.x);
            clip.h = std::max(0.0f, std::min(outer.y + outer.h, area.y + area.h) - clip.y);

            // The cursor's place in the text, as nk_do_edit finds it
            float cursor_x = 0.0f;
            float cursor_y = 0.0f;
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
                        cursor_y = static_cast <float>(total_lines - 1) * row_height;
                        const auto row_length = static_cast <std::size_t>(text_len - row_begin);
                        cursor_x = caret_row_width(*font, std::string_view(data + row_begin, row_length));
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
                    cursor_x = line_width;
                    cursor_y = static_cast <float>(total_lines) * row_height - row_height;
                }
            }

            nkx::rect caret{};
            caret.w = style.cursor_size;
            caret.h = font->height;
            caret.x = area.x + cursor_x - scroll.x;
            caret.y = area.y + cursor_y + row_height / 2.0f - caret.h / 2.0f;
            caret.y -= scroll.y;
            if (!cut_to_clip(caret.x, caret.w, clip.x, clip.w) || !cut_to_clip(caret.y, caret.h, clip.y, clip.h)) {
                return std::nullopt;
            }
            return caret;
        }

        /**
         * The result of a field. Nuklear checks hover only on the field that has the keyboard (and only then asks
         * for the text cursor), so hover and entered come from the mouse here, and a hovered field asks for the
         * text cursor (nkx::wanted_cursor) as Nuklear does for the focused one.
         */
        [[nodiscard]] inline edit_result make_edit_result(nk_context* ctx, bool changed, nk_flags events,
                                                          widget_state s, std::optional<nkx::rect> caret) noexcept {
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
                s.bounds,
                caret
            };
        }

        /**
         * @brief Nuklear gives the next field, if it has the keyboard, this frame's keys and typed text only if:
         * - it is not read-only (edit_flags::read_only, or its widgets disabled) and its window is not ROM
         *   (nk_edit_buffer);
         * - it is not clipped out of view (nk_widget places no such widget, nor counts it: the window's next field
         *   takes its place in the frame, and its keys);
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

        /// The next field, with the keyboard and @p ed's history, undoes or redoes a step in this frame (Ctrl+Z,
        /// Ctrl+Y with a step to take).
        [[nodiscard]] inline bool undoes_this_frame(const nk_context* ctx, const nk_text_edit& ed,
                                                    nk_flags flags) noexcept {
            const bool undo = nk_input_is_key_pressed(&ctx->input, NK_KEY_TEXT_UNDO) != 0 && ed.undo.undo_point > 0;
            const bool redo = nk_input_is_key_pressed(&ctx->input, NK_KEY_TEXT_REDO) != 0 &&
                              ed.undo.redo_point < NK_TEXTEDIT_UNDOSTATECOUNT;
            return (undo || redo) && field_takes_keys(ctx, flags);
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

        /// What mend_undo_keys did before a text_editor field is placed
        enum class undo_mend {
            none,        ///< nothing, or the history prepared for Nuklear's undo or redo
            taken,       ///< the field took Ctrl+Z itself, hidden from Nuklear
            partial_redo ///< as none, and Nuklear's undo is to leave a partial redo of its step: drop_partial_redo
        };

        /**
         * @brief Before a text_editor field with the keyboard is placed: mends Nuklear's undo and redo of this frame
         * (Ctrl+Z, Ctrl+Y) as detail::undo_text_edit does, where Nuklear gives the field its keys (field_takes_keys).
         * The history is prepared for Nuklear's (prepare_undo, compact_redo). The field takes Ctrl+Z itself, before
         * the frame's other keys, hiding it from Nuklear:
         * - where Nuklear's undo could cut the cursor (a text of more than 32767 characters, or a step that ends past
         *   that): the field would be drawn with it;
         * - for an undo whose redo can't be kept (undo_loses_redo) with Delete, Backspace or Ctrl+Y: Nuklear's undo
         *   would leave a partial redo that its Ctrl+Y redoes in the same frame, and after a step of Delete's or
         *   Backspace's (the only keys before its undo that make one) it could not be told from that step's.
         * @param[out] hidden Holds Ctrl+Z hidden when the field takes it; reset it once the field is placed.
         * @return What was done; after the field is placed, drop_partial_redo where it is undo_mend::partial_redo.
         */
        inline undo_mend mend_undo_keys(nk_context* ctx, nk_text_edit& ed, nk_flags flags,
                                        std::optional <hidden_key>& hidden) noexcept {
            const struct nk_input* in = &ctx->input;
            const bool undo = nk_input_is_key_pressed(in, NK_KEY_TEXT_UNDO) != 0;
            const bool redo = nk_input_is_key_pressed(in, NK_KEY_TEXT_REDO) != 0;
            if ((!undo && !redo) || !field_takes_keys(ctx, flags)) {
                return undo_mend::none;
            }
            const bool loses_redo = undo && undo_loses_redo(ed.undo);
            const bool other_keys = redo || nk_input_is_key_pressed(in, NK_KEY_DEL) != 0 ||
                                    nk_input_is_key_pressed(in, NK_KEY_BACKSPACE) != 0;
            if (undo && (ed.string.len > SHRT_MAX || undo_cuts_cursor(ed.undo) || (loses_redo && other_keys))) {
                undo_text_edit(ed);
                ed.has_preferred_x = 0;
                hidden.emplace(ctx, NK_KEY_TEXT_UNDO);
                return undo_mend::taken;
            }
            if (undo) {
                (void) prepare_undo(ed.undo);
                return loses_redo ? undo_mend::partial_redo : undo_mend::none;
            }
            compact_redo(ed.undo);
            return undo_mend::none;
        }



        /// What a text_editor's field looked like before Nuklear handled this frame's typing
        /**
         * Nuklear sets its history's redo_char_point to NK_TEXTEDIT_UNDOCHARCOUNT whenever it records (each record
         * first drops the redo steps), and reads it only to undo or redo. Put there while no redo step is pending, a
         * value it never holds tells whether Nuklear recorded, even where the history's bytes come out the same (a
         * full history drops its oldest record to add one, which may be its equal). Where nothing recorded, the value
         * it held goes back: not always NK_TEXTEDIT_UNDOCHARCOUNT, since a redo leaves the characters its undo kept
         * counted there.
         */
        inline constexpr short unrecorded_mark = -1;

        struct typed_insert {
            int cursor{0};
            int length{0};      ///< in characters
            bool marked{false}; ///< the history's redo_char_point holds unrecorded_mark
            std::optional <nk_text_undo_state> undo; ///< the history before the frame, if the frame is watched
        };

        /**
         * Watches a frame in which the field with the keyboard types, or inserts a line break or a tab (Enter, Tab),
         * before the end of its text, without a selection. (An undo or redo in the same frame moves the history and
         * the cursor: the frame is left to Nuklear.)
         */
        [[nodiscard]] inline typed_insert before_typing(const nk_context* ctx, nk_text_edit& ed, bool focused,
                                                        nk_flags flags) {
            const struct nk_input* in = &ctx->input;
            const bool inserts = in->keyboard.text_len > 0 || nk_input_is_key_pressed(in, NK_KEY_ENTER) != 0 ||
                                 nk_input_is_key_pressed(in, NK_KEY_TAB) != 0;
            if (!focused || !inserts || ed.select_start != ed.select_end || ed.cursor >= nk_str_len(&ed.string) ||
                undoes_this_frame(ctx, ed, flags)) {
                return {};
            }
            typed_insert before{.cursor = ed.cursor, .length = nk_str_len(&ed.string), .marked = false,
                                .undo = nk_text_undo_state{}};
            std::memcpy(&*before.undo, &ed.undo, sizeof(nk_text_undo_state)); // (bytes, padding too: compared as bytes)
            if (ed.undo.redo_point == NK_TEXTEDIT_UNDOSTATECOUNT) {
                ed.undo.redo_char_point = unrecorded_mark;
                before.marked = true;
            }
            return before;
        }

        /**
         * Nuklear records an undo step for typed characters (and Enter's line break, Tab's spaces) only when they go
         * at the end of the text: those inserted before the end in a frame that only inserts are recorded here, as
         * Nuklear records an insertion (a record that deletes the characters again; the oldest record goes when the
         * history is full).
         */
        inline void after_typing(nk_text_edit& ed, const typed_insert& before) {
            if (!before.undo) {
                return;
            }
            nk_text_undo_state& u = ed.undo;
            // Nuklear recorded something if it took the mark away, or if its history changed at all (when full, it
            // drops its oldest record to add one, and the number of records stays)
            bool recorded = false;
            if (before.marked) {
                recorded = u.redo_char_point != unrecorded_mark;
                if (!recorded) {
                    u.redo_char_point = before.undo->redo_char_point;
                }
            }
            recorded = recorded || std::memcmp(&u, &*before.undo, sizeof(nk_text_undo_state)) != 0;
            const int added = nk_str_len(&ed.string) - before.length;
            if (recorded || added <= 0 || ed.cursor != before.cursor + added) {
                return; // (nothing inserted, or not only inserted, or Nuklear recorded it)
            }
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
         * (native()). Moves them inside the text, and, if the field has the keyboard, as nk_edit_buffer will adopt
         * them (see settle_edit_state), so the state read before the call (before_typing) is the one Nuklear edits.
         *
         * Nuklear's undo and redo move the cursor and leave the selection as it was: past the end of a text they
         * shortened, the field's drawing would not find where the selection begins (an assertion; a read past the
         * text in a release build) and its copy would take bytes no longer the text's. A field the user undoes or
         * redoes in this frame starts it without a selection.
         */
        inline void settle_text_edit(const nk_context* ctx, nk_text_edit& ed, nk_flags flags, bool focused) noexcept {
            clamp_text_edit(ed);
            if (!focused) {
                return;
            }
            if ((flags & NK_EDIT_NO_CURSOR) != 0) {
                ed.cursor = ed.string.len;
            }
            if ((flags & NK_EDIT_SELECTABLE) == 0 || undoes_this_frame(ctx, ed, flags)) {
                ed.select_start = ed.cursor;
                ed.select_end = ed.cursor;
            }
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
            // The glyphs Nuklear edits: the text's, or a password's stars, one per character
            const std::size_t chars = options.password ? utf8_length(std::string_view(data, length)) : 0;
            const int glyphs = options.password ? static_cast <int>(chars) : nk_utf_len(data, static_cast <int>(length));
            settle_edit_state(native, to_nk(options.flags), glyphs);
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
                // (the field's editor is the context's own, for string fields: its state is the field's now)
                return make_edit_result(native, changed, events, state,
                                        caret_of(native, events, to_nk(options.flags), state.bounds,
                                                 std::string_view(data, length), native->text_edit.cursor,
                                                 native->text_edit.scrollbar));
            }

            // Password: edit a row of stars, then rebuild the real text from what changed
            const std::string_view real(data, length);
            std::string& masked = edit_scratch_mask();
            masked.assign(chars, '*');
            masked.resize(limit + 1);
            int len = static_cast <int>(chars);
            const auto [events, state] = observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
                return nk_edit_string(c, to_nk(options.flags), masked.data(), &len, room, options.filter);
            });
            masked.resize(static_cast <std::size_t>(std::max(len, 0)));
            const edit_focus_state after = focus_after(native, name);
            const std::optional <nkx::rect> caret = caret_of(native, events, to_nk(options.flags), state.bounds,
                                                             masked, native->text_edit.cursor,
                                                             native->text_edit.scrollbar);

            bool changed = false;
            if (masked.size() != chars || masked.find_first_not_of('*') != std::string::npos) {
                if (auto rebuilt = unmask(real, masked, before, after); rebuilt && rebuilt->size() <= limit) {
                    changed = *rebuilt != real;
                    std::copy(rebuilt->begin(), rebuilt->end(), data);
                    length = rebuilt->size();
                }
            }
            return make_edit_result(native, changed, events, state, caret);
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
     *
     * - An undo or redo from the field's keys (Ctrl+Z, Ctrl+Y, with a step to take) ends the selection: Nuklear's
     *   leave it where it was, which past the end of a text they shortened breaks the field's drawing.
     * - A Nuklear limitation: a selection made in the very frame of an undo or redo (a drag, a right-click word
     *   select, or Shift with an arrow, Home or End, pressed together with Ctrl+Z or Ctrl+Y) is not ended. Past the
     *   end of the shortened text the field's drawing asserts (a debug build) or reads past the text (a release
     *   build), and a copy or cut in that frame takes the undone text.
     * - The undo history: a Backspace or Delete, a cut and a paste are a step each; a paste, or typing, over a
     *   selection is two, the selection's deletion first. In insert mode Nuklear records each character typed (or
     *   Enter's line break, each of Tab's spaces) at the end of the text, but none before the end: the field records
     *   those, one step per frame, when the frame only inserts. These go unrecorded, and later undo steps act on
     *   characters that have moved:
     *   - characters inserted before the end in the same frame as another edit (an undo or redo, a deletion, a
     *     paste) or a caret move (an arrow, Home, End, a click);
     *   - typed over a selection that ends before the end of the text (however it was made), the characters after
     *     the first one Nuklear accepts in that frame;
     *   - anything done in the frame of the click that gives the field the keyboard.
     *
     *   Nuklear's limits: the history keeps the last NK_TEXTEDIT_UNDOSTATECOUNT (99) steps and, in all, up to
     *   NK_TEXTEDIT_UNDOCHARCOUNT (999) characters of its deletions, dropping its oldest steps to make room. A
     *   deletion of more than 999 characters, or a paste of more than 32767, can't be kept: the history is emptied.
     *   An undone insertion of about 999 characters or more (fewer while the history holds deleted ones) can't be
     *   redone, nor the changes undone before it.
     * - Nuklear's undo defects are mended (detail::undo_text_edit, detail::mend_undo_keys): redo no longer breaks
     *   or sticks the history when its character room runs short; an undone change that can't be redone leaves
     *   nothing to redo (Ctrl+Y does nothing after it; Nuklear's redo of it deleted a character after a replacement,
     *   or added an empty step that took the next Ctrl+Z), and the changes undone before it go with it; an undo past
     *   character 32767 no longer cuts the cursor. In a text of more than 32767 characters (or an undo ending past
     *   that), and for an undo that can't be redone with Delete, Backspace or Ctrl+Y in the same frame, Ctrl+Z is
     *   the field's own: it comes before the frame's other keys (a Delete or Backspace with it acts after it), and
     *   the view follows the cursor at the next other key.
     *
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
        detail::settle_text_edit(native, ed, detail::to_nk(options.flags), before.focused);
        std::optional <detail::hidden_key> hidden_undo; // (shown again once the field is placed)
        const detail::undo_mend mend = before.focused
                                           ? detail::mend_undo_keys(native, ed, detail::to_nk(options.flags),
                                                                    hidden_undo)
                                           : detail::undo_mend::none;
        const detail::typed_insert typing = detail::before_typing(native, ed, before.focused,
                                                                  detail::to_nk(options.flags));
        // Nuklear clears an editor's state, its undo history too, when the field gets the keyboard: kept here
        std::optional <nk_text_undo_state> history;
        if (!before.focused) {
            history = ed.undo;
        }
        const auto [events, state] = detail::observe_widget(ctx, nk_vec2(0, 0), [&](nk_context* c) {
            return nk_edit_buffer(c, detail::to_nk(options.flags), &ed, options.filter);
        });
        hidden_undo.reset();
        detail::after_typing(ed, typing);
        if (mend == detail::undo_mend::partial_redo) {
            detail::drop_partial_redo(ed.undo);
        }
        const bool changed = before.focused && editor.text() != old;
        const edit_result result = detail::make_edit_result(native, changed, events, state,
                                                            detail::caret_of(native, events,
                                                                             detail::to_nk(options.flags),
                                                                             state.bounds, editor.text(), ed.cursor,
                                                                             ed.scrollbar));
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
