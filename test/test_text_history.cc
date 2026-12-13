/**
 * @file test_text_history.cc
 * @brief Unit tests for nkx::detail::text_history and nkx::detail::difference, the undo history of nkx::text_editor
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/text_history.hh>

#include <string>

namespace {
    using nkx::detail::change_kind;
    using nkx::detail::difference;
    using nkx::detail::text_change;
    using nkx::detail::text_history;

    text_change change(std::size_t at, std::string removed, std::string inserted) {
        return text_change{at, std::move(removed), std::move(inserted), {}};
    }
}

TEST_SUITE("nuklearpp_text_history") {
    TEST_CASE("difference: the changed bytes, found around the caret") {
        CHECK_FALSE(difference("abc", "abc", 1, 1).has_value());
        const auto typed = difference("ac", "abc", 1, 2);
        REQUIRE(typed.has_value());
        CHECK(typed->at == 1);
        CHECK(typed->removed.empty());
        CHECK(typed->inserted == "b");
        // "aa" -> "aaa" with the caret after the third 'a': the insertion is where the caret says, not the first place
        const auto repeated = difference("aa", "aaa", 2, 3);
        REQUIRE(repeated.has_value());
        CHECK(repeated->at == 2);
        CHECK(repeated->inserted == "a");
        // the same with the caret after the first 'a'
        const auto first = difference("aa", "aaa", 0, 1);
        REQUIRE(first.has_value());
        CHECK(first->at == 0);
        CHECK(first->inserted == "a");
        // a replaced selection
        const auto replaced = difference("hello world", "hello X", 6, 7);
        REQUIRE(replaced.has_value());
        CHECK(replaced->at == 6);
        CHECK(replaced->removed == "world");
        CHECK(replaced->inserted == "X");
        // a deletion: the caret ends where the deleted text was
        const auto deleted = difference("abcd", "ad", 1, 1);
        REQUIRE(deleted.has_value());
        CHECK(deleted->at == 1);
        CHECK(deleted->removed == "bc");
        CHECK(deleted->inserted.empty());
        // a caret past the text is taken as its end
        const auto past = difference("ab", "abc", 9, 9);
        REQUIRE(past.has_value());
        CHECK(past->at == 2);
        CHECK(past->inserted == "c");
    }

    TEST_CASE("text_history: undo and redo walk the steps; a new step drops the undone ones") {
        text_history h{nkx::history_limits{}};
        CHECK_FALSE(h.can_undo());
        CHECK_FALSE(h.can_redo());
        h.record(change(0, "", "a"), change_kind::other);
        h.record(change(1, "", "b"), change_kind::other);
        CHECK(h.size() == 2);
        CHECK(h.bytes() == 2);
        REQUIRE(h.can_undo());
        CHECK(h.next_undo().inserted == "b");
        h.undone();
        CHECK(h.can_redo());
        CHECK(h.next_redo().inserted == "b");
        CHECK(h.next_undo().inserted == "a");
        h.record(change(1, "", "c"), change_kind::other);
        CHECK_FALSE(h.can_redo());
        CHECK(h.size() == 2);
        CHECK(h.bytes() == 2);
        CHECK(h.next_undo().inserted == "c");
        h.clear();
        CHECK_FALSE(h.can_undo());
        CHECK(h.size() == 0);
        CHECK(h.bytes() == 0);
    }

    TEST_CASE("text_history: typing joins at the caret until a space, a tab or a line break; the run ends on demand") {
        text_history h{nkx::history_limits{}};
        h.record(change(0, "", "a"), change_kind::typing);
        h.record(change(1, "", "b"), change_kind::typing);
        h.record(change(2, "", " "), change_kind::typing); // joins, and ends the run
        h.record(change(3, "", "c"), change_kind::typing);
        CHECK(h.size() == 2);
        CHECK(h.next_undo().inserted == "c");
        h.undone();
        CHECK(h.next_undo().at == 0);
        CHECK(h.next_undo().inserted == "ab ");
        h.redone();                            // closes the run: the next typing is a step
        h.record(change(4, "", "d"), change_kind::typing);
        CHECK(h.size() == 3);
        h.end_run();
        h.record(change(5, "", "e"), change_kind::typing);
        CHECK(h.size() == 4);
        h.record(change(9, "", "f"), change_kind::typing); // not at the end of the run
        CHECK(h.size() == 5);
        for (const char* ends : {"\t", "\n", "\r"}) {
            text_history g{nkx::history_limits{}};
            g.record(change(0, "", "a"), change_kind::typing);
            g.record(change(1, "", ends), change_kind::typing);
            g.record(change(2, "", "b"), change_kind::typing);
            CHECK(g.size() == 2);
        }
    }

    TEST_CASE("text_history: replace-mode typing joins what it typed over") {
        text_history h{nkx::history_limits{}};
        h.record(change(0, "a", "X"), change_kind::typing);
        h.record(change(1, "b", "Y"), change_kind::typing);
        REQUIRE(h.size() == 1);
        CHECK(h.next_undo().removed == "ab");
        CHECK(h.next_undo().inserted == "XY");
    }

    TEST_CASE("ends_typing_run: spaces, tabs and line breaks") {
        for (const char c : {' ', '\t', '\n', '\r'}) {
            CHECK(nkx::detail::ends_typing_run(c));
        }
        for (const char c : {'a', '0', '.', '\0', '\x7f', '\xe2'}) {
            CHECK_FALSE(nkx::detail::ends_typing_run(c));
        }
    }

    TEST_CASE("text_history: extend joins a change to the open run as record would, and records nothing else") {
        text_history h{nkx::history_limits{}};
        CHECK_FALSE(h.extend(change(0, "a", "a"), change_kind::typing)); // (no run open)
        CHECK(h.size() == 0);
        h.record(change(0, "a", "X"), change_kind::typing);
        CHECK(h.extend(change(1, "b", "b"), change_kind::typing));       // typed over the same 'b'
        REQUIRE(h.size() == 1);
        CHECK(h.next_undo().removed == "ab");
        CHECK(h.next_undo().inserted == "Xb");
        h.record(change(2, "c", "Y"), change_kind::typing);                // the run goes on
        REQUIRE(h.size() == 1);
        CHECK(h.next_undo().inserted == "XbY");
        CHECK_FALSE(h.extend(change(9, "d", "d"), change_kind::typing)); // not where the run ends
        CHECK_FALSE(h.extend(change(3, "d", "d"), change_kind::other));  // another kind
        CHECK(h.size() == 1);
        CHECK(h.extend(change(3, " ", " "), change_kind::typing));       // over a space: joins, and ends the run
        h.record(change(4, "e", "Z"), change_kind::typing);
        CHECK(h.size() == 2);
        h.undone();
        CHECK_FALSE(h.extend(change(4, "e", "e"), change_kind::typing)); // (an undo ended the run)
    }

    TEST_CASE("text_history: runs of Backspaces and of Deletes join; a change of another kind ends a run") {
        text_history h{nkx::history_limits{}};
        h.record(change(5, "e", ""), change_kind::deleting_back);
        h.record(change(4, "d", ""), change_kind::deleting_back);
        REQUIRE(h.size() == 1);
        CHECK(h.next_undo().at == 4);
        CHECK(h.next_undo().removed == "de");
        h.record(change(4, "x", ""), change_kind::deleting_forward); // another kind: a step
        h.record(change(4, "y", ""), change_kind::deleting_forward);
        REQUIRE(h.size() == 2);
        CHECK(h.next_undo().removed == "xy");
        h.record(change(4, "", "t"), change_kind::typing);
        h.record(change(5, "", "u"), change_kind::other);
        h.record(change(6, "", "v"), change_kind::typing); // (after an "other" step: a step)
        CHECK(h.size() == 5);
        h.record(change(3, "z", ""), change_kind::deleting_back);
        h.record(change(1, "w", ""), change_kind::deleting_back); // not just before the run: a step
        CHECK(h.size() == 7);
    }

    TEST_CASE("text_history: the limits drop the oldest steps, never the newest") {
        text_history steps{nkx::history_limits{.steps = 2}};
        for (std::size_t i = 0; i < 4; ++i) {
            steps.record(change(i, "", "x"), change_kind::other);
        }
        CHECK(steps.size() == 2);
        CHECK(steps.bytes() == 2);
        CHECK(steps.next_undo().at == 3);

        text_history bytes{nkx::history_limits{.bytes = 5}};
        bytes.record(change(0, "", "abc"), change_kind::other);
        bytes.record(change(3, "", "def"), change_kind::other);
        CHECK(bytes.size() == 1);
        CHECK(bytes.bytes() == 3);
        bytes.record(change(0, "abcdef", "0123456789"), change_kind::other);
        CHECK(bytes.size() == 1);
        CHECK(bytes.bytes() == 16);

        text_history none{nkx::history_limits{.steps = 0}};
        none.record(change(0, "", "a"), change_kind::typing);
        CHECK_FALSE(none.can_undo());
        CHECK(none.size() == 0);
    }

    TEST_CASE("text_history: a typing run that grows past the limits stays whole, and the older steps go") {
        text_history h{nkx::history_limits{.bytes = 4}};
        h.record(change(0, "", "ab"), change_kind::other);
        h.record(change(2, "", "c"), change_kind::typing);
        h.record(change(3, "", "d"), change_kind::typing);
        h.record(change(4, "", "e"), change_kind::typing); // the run is 3 bytes: "ab" goes
        CHECK(h.size() == 1);
        CHECK(h.next_undo().inserted == "cde");
        CHECK(h.bytes() == 3);
    }
}
