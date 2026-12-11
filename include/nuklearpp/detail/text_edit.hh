//
// Created by igor on 10/12/2026.
//

#pragma once

/**
 * @file text_edit.hh
 * @brief UTF-8 in and out of a Nuklear text editor (nk_text_edit), counted as Nuklear counts its glyphs.
 *
 * nk_textedit_paste's length is read two ways: the insertion takes it as a count of glyphs, its undo record as a
 * count of bytes (Nuklear PR #841). paste_utf8 passes the glyph count, so the text goes in whole, and then sets the
 * undo record to the glyphs that went in, so an undo removes all of them. The clipboard's copy callback gets a glyph
 * count too, which glyph_bytes turns into bytes.
 *
 * Nuklear's undo and redo are mended here too (undo_text_edit, prepare_undo, compact_redo, drop_partial_redo): its
 * redo leaves the room it used counted, its discard_redo breaks the redo steps it keeps, its undo of a step whose
 * redo can't be kept leaves a partial redo of it (that puts nothing back, and after a replacement still deletes),
 * and its undo cuts the cursor to a short.
 */

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstring>
#include <limits>
#include <string_view>

#include <nuklearpp/nuklear.hh>

namespace nkx::detail {
    /**
     * @brief The bytes of the first @p glyphs glyphs at @p text, decoded as Nuklear decodes its strings: a byte that
     * starts no UTF-8 character is a glyph of its own, and a lead byte takes the continuation bytes after it, up to
     * its length.
     *
     * The glyphs must be whole glyphs of a Nuklear string, as a selection's are. It reads their bytes, and after a
     * glyph that a byte continuing no character cut short, that byte: the next glyph's, inside the string.
     */
    [[nodiscard]] inline std::size_t glyph_bytes(const char* text, int glyphs) noexcept {
        std::size_t bytes = 0;
        nk_rune rune = 0;
        for (int g = 0; g < glyphs; ++g) {
            const int n = nk_utf_decode(text + bytes, &rune, NK_UTF_SIZE);
            if (n == 0) {
                break;
            }
            bytes += static_cast <std::size_t>(n);
        }
        return bytes;
    }

    /// A count of glyphs and the bytes they take
    struct glyph_run {
        int glyphs = 0;
        int bytes = 0;
    };

    /// The leading glyphs of @p text that take at most @p room bytes, walked as nk_utf_len walks (a character cut
    /// short by the end of the text is left out)
    [[nodiscard]] inline glyph_run leading_glyphs(std::string_view text, int room) noexcept {
        glyph_run run;
        const int size = static_cast <int>(text.size());
        nk_rune rune = 0;
        while (run.bytes < size) {
            const int n = nk_utf_decode(text.data() + run.bytes, &rune, size - run.bytes);
            if (n == 0 || n > room - run.bytes) {
                break;
            }
            ++run.glyphs;
            run.bytes += n;
        }
        return run;
    }

    /// The byte offset of glyph @p glyph of @p str (its end for a glyph past it), walked as Nuklear walks its strings
    [[nodiscard]] inline int glyph_offset(const nk_str& str, int glyph) noexcept {
        const auto* text = static_cast <const char*>(str.buffer.memory.ptr);
        const int size = static_cast <int>(str.buffer.allocated);
        int offset = 0;
        nk_rune rune = 0;
        for (int g = 0; g < glyph && offset < size; ++g) {
            const int n = nk_utf_decode(text + offset, &rune, size - offset);
            if (n == 0) {
                break;
            }
            offset += n;
        }
        return offset;
    }

    /**
     * @brief Moves @p ed's cursor and selection inside its text, as Nuklear's own nk_textedit_clamp does (an internal
     * function) before its edits use them: its copy and its drawing read the selection as it is.
     */
    inline void clamp_text_edit(nk_text_edit& ed) noexcept {
        const int n = ed.string.len;
        if (ed.select_start != ed.select_end) {
            ed.select_start = std::min(ed.select_start, n);
            ed.select_end = std::min(ed.select_end, n);
            if (ed.select_start == ed.select_end) {
                ed.cursor = ed.select_start; // (clamping emptied the selection: the cursor goes where it was)
            }
        }
        ed.cursor = std::min(ed.cursor, n);
    }

    /**
     * @brief Drops the oldest redo step of @p s with the characters it kept: stb_textedit's discard_redo, as fixed
     * there. Nuklear's own moves the other redo steps the wrong way and copies their characters as bytes, which
     * breaks the redo steps left; prepare_undo runs this one first, so Nuklear's never runs.
     */
    inline void discard_redo(nk_text_undo_state& s) noexcept {
        constexpr int last = NK_TEXTEDIT_UNDOSTATECOUNT - 1; // (the oldest redo step)
        if (s.redo_point > last) {
            return;
        }
        if (s.undo_rec[last].char_storage >= 0) {
            // Its characters are the topmost: the other redo steps' characters move up over them
            const int n = s.undo_rec[last].insert_length;
            s.redo_char_point = static_cast <short>(s.redo_char_point + n);
            std::memmove(s.undo_char + s.redo_char_point, s.undo_char + s.redo_char_point - n,
                         static_cast <std::size_t>(NK_TEXTEDIT_UNDOCHARCOUNT - s.redo_char_point) * sizeof(nk_rune));
            for (int i = s.redo_point; i < last; ++i) {
                if (s.undo_rec[i].char_storage >= 0) {
                    s.undo_rec[i].char_storage = static_cast <short>(s.undo_rec[i].char_storage + n);
                }
            }
        }
        std::memmove(s.undo_rec + s.redo_point + 1, s.undo_rec + s.redo_point,
                     static_cast <std::size_t>(last - s.redo_point) * sizeof(s.undo_rec[0]));
        ++s.redo_point;
    }

    /**
     * @brief Moves @p s's redo characters together at the top of its character room, freeing the rest. Nuklear's
     * redo leaves the characters of the step it redid counted (stb's frees them), so the room shrinks with each redo
     * until undos find none: run before each undo and redo, this gives it back.
     */
    inline void compact_redo(nk_text_undo_state& s) noexcept {
        int top = NK_TEXTEDIT_UNDOCHARCOUNT;
        for (int i = NK_TEXTEDIT_UNDOSTATECOUNT - 1; i >= s.redo_point; --i) { // (the oldest step's characters highest)
            nk_text_undo_record& r = s.undo_rec[i];
            if (r.char_storage < 0) {
                continue;
            }
            const int n = r.insert_length;
            if (r.char_storage != top - n) {
                std::memmove(s.undo_char + top - n, s.undo_char + r.char_storage,
                             static_cast <std::size_t>(n) * sizeof(nk_rune));
                r.char_storage = static_cast <short>(top - n);
            }
            top -= n;
        }
        s.redo_char_point = static_cast <short>(top);
    }

    /**
     * @brief Before an undo of @p s's last step, leaves the history as Nuklear's undo needs it: the redo characters
     * compacted (compact_redo); then, if the characters the step's redo would put back can't be kept, the redo steps
     * made after it dropped, as they would act on a text without them; or else the oldest redo steps dropped
     * (discard_redo) until those characters fit, so Nuklear's own, broken, discard_redo never runs.
     * @return True if the step's redo can't be kept: Nuklear's undo leaves a partial redo of it (it puts back
     * nothing, and in a replacement still deletes), which drop_partial_redo drops.
     */
    inline bool prepare_undo(nk_text_undo_state& s) noexcept {
        compact_redo(s);
        if (s.undo_point == 0) {
            return false;
        }
        const int kept = s.undo_rec[s.undo_point - 1].delete_length; // (what its redo puts back)
        if (kept == 0) {
            return false;
        }
        if (s.undo_char_point + kept >= NK_TEXTEDIT_UNDOCHARCOUNT) {
            s.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT;
            s.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
            return true;
        }
        while (s.undo_char_point + kept > s.redo_char_point && s.redo_point < NK_TEXTEDIT_UNDOSTATECOUNT) {
            discard_redo(s);
        }
        return false;
    }

    /**
     * @brief After Nuklear's undo of a step whose redo can't be kept (in a history prepare_undo left with no other
     * redo step): drops the partial redo it leaves of the step, unless a later step already dropped it (each one
     * drops the redo steps).
     */
    inline void drop_partial_redo(nk_text_undo_state& s) noexcept {
        if (s.redo_point == NK_TEXTEDIT_UNDOSTATECOUNT - 1) {
            s.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT;
            s.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
        }
    }

    /// @p s's next undo is one whose redo can't be kept (see prepare_undo).
    [[nodiscard]] inline bool undo_loses_redo(const nk_text_undo_state& s) noexcept {
        if (s.undo_point == 0) {
            return false;
        }
        const int kept = s.undo_rec[s.undo_point - 1].delete_length;
        return kept > 0 && s.undo_char_point + kept >= NK_TEXTEDIT_UNDOCHARCOUNT;
    }

    /// Nuklear's undo of @p s's last step would put the cursor past 32767, which it cuts to a short.
    [[nodiscard]] inline bool undo_cuts_cursor(const nk_text_undo_state& s) noexcept {
        if (s.undo_point == 0) {
            return false;
        }
        const nk_text_undo_record& u = s.undo_rec[s.undo_point - 1];
        return u.where + u.insert_length > SHRT_MAX;
    }

    /**
     * @brief Undoes @p ed's last step as nk_textedit_undo does, with its defects mended: the history is prepared
     * (prepare_undo), a step whose redo can't be kept leaves no redo, and the cursor goes after the step's text
     * however far that is (Nuklear cuts it to a short: past 32767 it goes before the text, where the field's drawing
     * asserts, or in a release build reads through a null pointer; past 65535 to a wrong place).
     */
    inline void undo_text_edit(nk_text_edit& ed) noexcept {
        nk_text_undo_state& s = ed.undo;
        const bool loses_redo = prepare_undo(s);
        if (s.undo_point == 0) {
            return;
        }
        const nk_text_undo_record u = s.undo_rec[s.undo_point - 1];
        const short steps = s.undo_point;
        nk_textedit_undo(&ed);
        if (s.undo_point != steps) {
            ed.cursor = u.where + u.insert_length;
            if (loses_redo) {
                drop_partial_redo(s);
            }
        }
    }

    /**
     * @brief Inserts @p text (UTF-8) at @p ed's cursor, replacing the selection.
     *
     * - The text goes in as Nuklear decodes it (see glyph_bytes); a character cut short at the end is left out.
     * - In a fixed-size buffer (a field over the application's memory) the text is cut, at a glyph, to the room left
     *   once the selection is gone; when no glyph fits, nothing changes.
     * - Nuklear records deleting the selection and inserting the text as two undo steps. The history keeps code
     *   points: undone and redone, a byte that is no character comes back as U+FFFD. A paste of more glyphs than
     *   an undo record holds (32767) can't be undone: the history is dropped, as Nuklear drops it for a deletion
     *   longer than its history holds.
     * - The editor's mode is the caller's: Nuklear refuses a paste in view mode.
     *
     * @return True if text was inserted.
     */
    [[nodiscard]] inline bool paste_utf8(nk_text_edit& ed, std::string_view text) {
        if (text.empty() || text.size() > static_cast <std::size_t>(std::numeric_limits <int>::max())) {
            return false; // (Nuklear asserts on no text, and takes an int length)
        }
        // nk_textedit_paste clamps the selection to the text, then deletes it
        const int length = ed.string.len;
        const int from = std::min(std::min(ed.select_start, ed.select_end), length);
        const int to = std::min(std::max(ed.select_start, ed.select_end), length);
        const int bytes = static_cast <int>(ed.string.buffer.allocated);
        const int selected = glyph_offset(ed.string, to) - glyph_offset(ed.string, from);
        int room = std::numeric_limits <int>::max();
        if (ed.string.buffer.type == NK_BUFFER_FIXED) {
            // (Nuklear inserts into a fixed buffer what leaves a byte spare, and otherwise nothing)
            room = static_cast <int>(ed.string.buffer.memory.size) - 1 - (bytes - selected);
        }
        const glyph_run run = leading_glyphs(text, room);
        if (run.glyphs == 0 || nk_textedit_paste(&ed, text.data(), run.glyphs) == 0) {
            return false;
        }
        nk_text_undo_state& undo = ed.undo;
        if (static_cast <int>(ed.string.buffer.allocated) != bytes - selected + run.bytes) {
            // Nothing went in (Nuklear's insertion fails quietly: an allocation, a cursor outside the text), yet
            // nk_textedit_paste recorded the insertion and moved the cursor: take both back. (By bytes: Nuklear
            // recounts the glyphs, and a byte that is no character may join its neighbours into one.)
            --undo.undo_point;
            ed.cursor -= run.glyphs;
            return false;
        }
        if (run.glyphs > std::numeric_limits <short>::max()) {
            // An undo record holds its length in a short: none can take this insertion out
            undo.undo_point = 0;
            undo.undo_char_point = 0;
            undo.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT;
            undo.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
            return true;
        }
        // The insertion's record is the newest (one that deleted a selection comes before it): undoing it deletes
        // the glyphs inserted
        undo.undo_rec[undo.undo_point - 1].delete_length = static_cast <short>(run.glyphs);
        return true;
    }
}
