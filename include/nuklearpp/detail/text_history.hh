//
// Created by igor on 11/12/2026.
//

#pragma once

/**
 * @file text_history.hh
 * @brief The undo history of an nkx::text_editor, kept by the wrapper: Nuklear's own is never used.
 *
 * A step is one change of the text, in bytes: at an offset, what was there replaced by what is there now, with where
 * the caret and the selection were before it. Undoing a step puts the old bytes back and the caret and selection with
 * them; redoing it puts the new bytes back. Typing runs join into one step (text_history::record).
 */

#include <algorithm>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace nkx {
    /// How much of its undo history an nkx::text_editor keeps (its constructor's `limits`).
    struct history_limits {
        /// The most steps kept, undone ones included; 0 keeps no history. The oldest steps go first.
        std::size_t steps = 100;
        /// The most bytes of text the steps keep together (what each deleted and inserted). The oldest steps go
        /// first, but never the newest: a change larger than this is kept alone.
        std::size_t bytes = std::size_t{1} << 20;
    };
}

namespace nkx::detail {
    /// Where an editor's caret and selection are, in glyphs, as Nuklear's nk_text_edit keeps them.
    struct text_selection {
        int cursor = 0;
        int select_start = 0;
        int select_end = 0;

        friend bool operator==(const text_selection&, const text_selection&) = default;
    };

    /// What a change was, for joining typing runs into one step (text_history::record).
    enum class change_kind {
        typing,           ///< text typed at the caret, with no selection (in replace mode, over what follows it)
        deleting_back,    ///< Backspace: what was before the caret, with no selection
        deleting_forward, ///< Delete: what was after the caret, with no selection
        other             ///< anything else: a step of its own
    };

    /// One change of a text: the bytes `removed` at byte `at` replaced by `inserted`.
    struct text_change {
        std::size_t at = 0;
        std::string removed;
        std::string inserted;
        text_selection before; ///< where the caret and selection were before the change

        [[nodiscard]] std::size_t bytes() const noexcept { return removed.size() + inserted.size(); }
    };

    /// A space, a tab or a line break: typing one ends a typing run.
    [[nodiscard]] constexpr bool ends_typing_run(char c) noexcept {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    }

    /**
     * @brief The change that made @p now of @p old, or none if they are equal: the bytes between their common start
     * and their common end.
     *
     * Where the text repeats, more than one change explains it ("ab" became "abb" by a "b" inserted at 1 or at 2):
     * the one around the caret is taken. @p start is the byte of @p old where the change began at the latest (the
     * caret before it, or its selection's start), @p end the byte of @p now where its new text ends at the earliest
     * (the caret after it). Either way the change undone gives @p old back, and redone gives @p now.
     */
    [[nodiscard]] inline std::optional <text_change> difference(std::string_view old, std::string_view now,
                                                                std::size_t start, std::size_t end) {
        if (old == now) {
            return std::nullopt;
        }
        std::size_t head = 0;
        const std::size_t head_max = std::min({old.size(), now.size(), start, end}); // (a deletion ends before start)
        while (head < head_max && old[head] == now[head]) {
            ++head;
        }
        std::size_t tail = 0;
        const std::size_t tail_max = std::min({old.size() - head, now.size() - head, now.size() - std::min(end, now.size())});
        while (tail < tail_max && old[old.size() - 1 - tail] == now[now.size() - 1 - tail]) {
            ++tail;
        }
        text_change change;
        change.at = head;
        change.removed.assign(old.substr(head, old.size() - head - tail));
        change.inserted.assign(now.substr(head, now.size() - head - tail));
        return change;
    }

    /**
     * @brief The steps of an undo history: those done, then those undone (the redo steps), oldest first.
     *
     * A change recorded drops the redo steps. While a run is open, a change of its kind that continues it joins its
     * step: typing at the end of the text the step inserted, a Backspace just before what it deleted, a Delete where
     * it deleted. A typing run ends after a space, a tab or a line break; any run ends at end_run(), at a change of
     * another kind, and at an undo or a redo. The limits are kept after each change, dropping the oldest steps.
     */
    class text_history {
        public:
            explicit text_history(history_limits limits = {}) noexcept
                : m_limits(limits) {}

            /// There is a step to undo.
            [[nodiscard]] bool can_undo() const noexcept { return m_done > 0; }
            /// There is a step to redo.
            [[nodiscard]] bool can_redo() const noexcept { return m_done < m_steps.size(); }

            /// The step an undo takes back. @pre can_undo().
            [[nodiscard]] const text_change& next_undo() const noexcept { return m_steps[m_done - 1]; }
            /// The step a redo puts back. @pre can_redo().
            [[nodiscard]] const text_change& next_redo() const noexcept { return m_steps[m_done]; }

            /// next_undo() was undone: it becomes the next redo step, and the open run ends. @pre can_undo().
            void undone() noexcept {
                --m_done;
                m_open = false;
            }

            /// next_redo() was redone: it becomes the last step done, and the open run ends. @pre can_redo().
            void redone() noexcept {
                ++m_done;
                m_open = false;
            }

            /// The next change starts a step of its own.
            void end_run() noexcept { m_open = false; }

            /**
             * @brief Joins @p change to the open run's step if it continues it, as record() would, and otherwise
             * records nothing: for a change that leaves the text as it was (typing over the same characters in
             * replace mode), which may only carry a run on.
             * @return True if it joined.
             */
            bool extend(const text_change& change, change_kind kind) {
                if (!join(change, kind)) {
                    return false;
                }
                end_typing_after_break();
                trim();
                return true;
            }

            /// Forgets every step.
            void clear() noexcept {
                m_steps.clear();
                m_done = 0;
                m_bytes = 0;
                m_open = false;
            }

            /// The bytes of text the steps keep together.
            [[nodiscard]] std::size_t bytes() const noexcept { return m_bytes; }
            /// The number of steps, undone ones included.
            [[nodiscard]] std::size_t size() const noexcept { return m_steps.size(); }

            /**
             * @brief Records a change: joins the open run's step if the change continues it, or else drops the redo
             * steps and adds a step, which opens a run unless it is change_kind::other. Then drops the oldest steps
             * past the limits. Nothing is recorded with a limit of 0 steps. On an exception (an allocation) the
             * history stays valid: the step is not added, and the redo steps may be gone.
             */
            void record(text_change change, change_kind kind) {
                if (m_limits.steps == 0) {
                    return;
                }
                if (!join(change, kind)) {
                    for (std::size_t i = m_done; i < m_steps.size(); ++i) {
                        m_bytes -= m_steps[i].bytes();
                    }
                    m_steps.erase(m_steps.begin() + static_cast <std::ptrdiff_t>(m_done), m_steps.end());
                    m_open = false;
                    m_steps.push_back(std::move(change)); // (a deque's push_back adds nothing if it throws)
                    m_bytes += m_steps.back().bytes();
                    m_done = m_steps.size();
                    m_open = kind != change_kind::other;
                    m_kind = kind;
                }
                end_typing_after_break();
                trim();
            }

        private:
            /// A typing run ends after a space, a tab or a line break (typed_pieces cuts a change after each).
            void end_typing_after_break() noexcept {
                if (m_open && m_kind == change_kind::typing) {
                    const std::string& typed = m_steps.back().inserted;
                    if (!typed.empty() && ends_typing_run(typed.back())) {
                        m_open = false;
                    }
                }
            }

            /// Joins @p change to the open run's step if it continues it.
            bool join(const text_change& change, change_kind kind) {
                if (!m_open || kind != m_kind || kind == change_kind::other || m_done == 0 ||
                    m_done != m_steps.size()) {
                    return false;
                }
                text_change& last = m_steps.back();
                std::string removed;
                std::string inserted;
                std::size_t at = last.at;
                switch (kind) {
                    case change_kind::typing:
                        if (change.at != last.at + last.inserted.size()) {
                            return false;
                        }
                        removed = last.removed + change.removed;
                        inserted = last.inserted + change.inserted;
                        break;
                    case change_kind::deleting_back:
                        if (!change.inserted.empty() || change.at + change.removed.size() != last.at) {
                            return false;
                        }
                        removed = change.removed + last.removed;
                        at = change.at;
                        break;
                    case change_kind::deleting_forward:
                        if (!change.inserted.empty() || change.at != last.at) {
                            return false;
                        }
                        removed = last.removed + change.removed;
                        break;
                    case change_kind::other:
                        return false;
                }
                m_bytes = m_bytes - last.bytes() + removed.size() + inserted.size();
                last.removed.swap(removed);
                last.inserted.swap(inserted);
                last.at = at;
                return true;
            }

            /// Drops the oldest steps past the limits, never the newest.
            void trim() noexcept {
                while (m_steps.size() > 1 && (m_steps.size() > m_limits.steps || m_bytes > m_limits.bytes)) {
                    m_bytes -= m_steps.front().bytes();
                    m_steps.pop_front();
                    if (m_done > 0) {
                        --m_done;
                    }
                }
            }

            history_limits m_limits;
            std::deque <text_change> m_steps;
            std::size_t m_done = 0;  ///< the steps done: [0, m_done); the redo steps follow
            std::size_t m_bytes = 0; ///< the bytes the steps keep
            bool m_open = false;     ///< the last step done is a run that a change of m_kind may join
            change_kind m_kind = change_kind::other;
    };
}
