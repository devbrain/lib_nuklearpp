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
 * The wrapper's fields never use Nuklear's own undo history (an nkx::text_editor keeps its own, text_history.hh):
 * forget_nuklear_history keeps it empty, and replace_bytes makes an undo's or a redo's change.
 */

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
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

    /// The byte offset of glyph @p glyph of @p text (its end for a glyph past it), walked as Nuklear walks its strings
    [[nodiscard]] inline std::size_t glyph_offset(std::string_view text, int glyph) noexcept {
        std::size_t offset = 0;
        nk_rune rune = 0;
        for (int g = 0; g < glyph && offset < text.size(); ++g) {
            const int n = nk_utf_decode(text.data() + offset, &rune, static_cast <int>(text.size() - offset));
            if (n == 0) {
                break;
            }
            offset += static_cast <std::size_t>(n);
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

    /// Empties @p ed's Nuklear undo history (as nk_textedit_clear_state leaves it): the wrapper's fields keep none
    /// there, so Nuklear's undo and redo, which the fields hide from it, would have nothing to act on.
    inline void forget_nuklear_history(nk_text_edit& ed) noexcept {
        ed.undo.undo_point = 0;
        ed.undo.undo_char_point = 0;
        ed.undo.redo_point = NK_TEXTEDIT_UNDOSTATECOUNT;
        ed.undo.redo_char_point = NK_TEXTEDIT_UNDOCHARCOUNT;
    }

    /// The glyphs of @p ed's text that start before byte @p bytes, walked through the whole text as Nuklear walks it
    /// (a lead byte cut short by what follows it is a glyph of its own, wherever @p bytes falls)
    [[nodiscard]] inline int glyphs_before(const nk_text_edit& ed, std::size_t bytes) noexcept {
        const auto* text = static_cast <const char*>(ed.string.buffer.memory.ptr);
        const auto size = static_cast <std::size_t>(ed.string.buffer.allocated);
        if (text == nullptr) {
            return 0;
        }
        int glyphs = 0;
        std::size_t offset = 0;
        nk_rune rune = 0;
        while (offset < size && offset < bytes) {
            const int n = nk_utf_decode(text + offset, &rune, static_cast <int>(size - offset));
            if (n == 0) {
                break; // (a character cut short by the text's end: Nuklear counts no glyph there)
            }
            offset += static_cast <std::size_t>(n);
            ++glyphs;
        }
        return glyphs;
    }

    /**
     * @brief The blocks of an nkx::text_editor's text: zeroed, with NK_UTF_SIZE bytes more than asked past their end.
     *
     * Nuklear's nk_str_delete_runes reads past the text: it finds the end of what it deletes from the start of it,
     * with the string's length unchanged, so the glyph it decodes there may run up to NK_UTF_SIZE bytes past a full
     * buffer. Those bytes are the block's, and read as no character.
     */
    inline void* text_block_alloc(nk_handle, void*, nk_size size) noexcept {
        if (size > std::numeric_limits <nk_size>::max() - NK_UTF_SIZE) {
            return nullptr;
        }
        return std::calloc(size + NK_UTF_SIZE, 1);
    }

    /// Frees a block of text_block_alloc
    inline void text_block_free(nk_handle, void* block) noexcept { std::free(block); }

    /**
     * @brief Initializes @p ed (as nk_textedit_init_default does) with its text in text_block_alloc's blocks.
     * @throws std::bad_alloc if the first block can't be allocated (@p ed holds nothing to free then).
     */
    inline void init_text_edit(nk_text_edit& ed) {
        constexpr nk_size first_block = 4 * 1024; // (nk_textedit_init_default's: NK_BUFFER_DEFAULT_INITIAL_SIZE)
        const nk_allocator blocks{nk_handle{}, &text_block_alloc, &text_block_free};
        nk_textedit_init(&ed, &blocks, first_block);
        if (ed.string.buffer.memory.ptr == nullptr) {
            throw std::bad_alloc();
        }
    }

    /**
     * @brief Makes room in @p ed's growing buffer for @p extra more bytes of text, with the buffer's own allocator.
     *
     * Nuklear's own growth can't fail safely (a failed reallocation leaves its buffer pointing nowhere): an insertion
     * that has the room never reallocates. This one leaves the buffer as it was if it fails.
     * @return False if the room couldn't be allocated (or the buffer doesn't grow: a fixed one is never made bigger).
     */
    [[nodiscard]] inline bool reserve_text(nk_text_edit& ed, std::size_t extra) noexcept {
        nk_buffer& b = ed.string.buffer;
        if (b.allocated + extra <= b.size) {
            return true;
        }
        if (b.type != NK_BUFFER_DYNAMIC || b.pool.alloc == nullptr || b.pool.free == nullptr ||
            b.size != b.memory.size || extra > std::numeric_limits <nk_size>::max() / 2 - b.allocated) {
            return false; // (a string has no back buffer: its front fills the memory)
        }
        const nk_size needed = b.allocated + extra;
        const auto grown = static_cast <nk_size>(static_cast <float>(b.memory.size) * b.grow_factor);
        const nk_size capacity = std::max(needed, grown);
        void* block = b.pool.alloc(b.pool.userdata, b.memory.ptr, capacity);
        if (block == nullptr) {
            return false;
        }
        if (b.memory.ptr != nullptr) {
            std::memcpy(block, b.memory.ptr, b.allocated);
            b.pool.free(b.pool.userdata, b.memory.ptr);
        }
        b.memory.ptr = block;
        b.memory.size = capacity;
        b.size = capacity;
        return true;
    }

    /**
     * @brief Replaces the @p remove bytes of @p ed's text at byte @p at with @p insert, and counts its glyphs again.
     * The room the text grows by is made first (reserve_text): if it can't be, nothing changes. A text the buffer
     * held before always fits: putting it back allocates nothing. The cursor and the selection are the caller's.
     * @pre `at + remove` is within the text, which is in a growing buffer (as an nkx::text_editor's).
     * @return False if the text couldn't grow.
     */
    [[nodiscard]] inline bool replace_bytes(nk_text_edit& ed, std::size_t at, std::size_t remove,
                                            std::string_view insert) noexcept {
        nk_str& s = ed.string;
        constexpr auto int_max = static_cast <std::size_t>(std::numeric_limits <int>::max());
        if (insert.size() > int_max || s.buffer.allocated - remove + insert.size() > int_max) {
            return false; // (Nuklear's strings count in int)
        }
        if (!reserve_text(ed, insert.size() > remove ? insert.size() - remove : 0)) {
            return false;
        }
        if (remove > 0) {
            nk_str_delete_chars(&s, static_cast <int>(at), static_cast <int>(remove));
        }
        if (!insert.empty()) {
            // (in the room made: Nuklear inserts without growing, so it can't fail)
            (void) nk_str_insert_at_char(&s, static_cast <int>(at), insert.data(), static_cast <int>(insert.size()));
        }
        const auto* text = static_cast <const char*>(s.buffer.memory.ptr);
        s.len = text != nullptr ? nk_utf_len(text, static_cast <int>(s.buffer.allocated)) : 0;
        return true;
    }

    /**
     * @brief Inserts @p text (UTF-8) at @p ed's cursor, replacing the selection.
     *
     * - The text goes in as Nuklear decodes it (see glyph_bytes); a character cut short at the end is left out.
     * - In a fixed-size buffer (a field over the application's memory) the text is cut, at a glyph, to the room left
     *   once the selection is gone; when no glyph fits, nothing changes.
     * - Nuklear's own history, which the wrapper's fields don't use but a field placed with Nuklear's own calls
     *   does (the clipboard's paste serves both), gets the insertion right: Nuklear records deleting the selection
     *   and inserting the text as two undo steps, and keeps code points (undone and redone, a byte that is no
     *   character comes back as U+FFFD). A paste of more glyphs than an undo record holds (32767) can't be undone
     *   there: that history is dropped, as Nuklear drops it for a deletion longer than it holds.
     * - The editor's mode is the caller's: Nuklear refuses a paste in view mode.
     *
     * @return True if text was inserted.
     * @throws std::bad_alloc if a growing buffer can't make room for the text (reserve_text; nothing changes then).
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
        if (run.glyphs == 0) {
            return false;
        }
        if (ed.string.buffer.type == NK_BUFFER_DYNAMIC && !reserve_text(ed, static_cast <std::size_t>(run.bytes))) {
            throw std::bad_alloc(); // (Nuklear's own growth can't fail safely)
        }
        if (nk_textedit_paste(&ed, text.data(), run.glyphs) == 0) {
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
