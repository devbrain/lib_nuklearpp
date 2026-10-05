/**
 * @file test_shell.cc
 * @brief The shell's pure parts: the clock's format
 */

#include <doctest/doctest.h>

#include "shell/taskbar.hh"

using namespace win95::shell;

TEST_SUITE("win95::shell") {
    TEST_CASE("the clock: WIN.INI's time settings, without seconds") {
        CHECK(clock_format(1, 0, ":", "", "") == "H:mm");     // Russian: 24 hours, no leading zero
        CHECK(clock_format(1, 1, ".", "", "") == "HH.mm");
        CHECK(clock_format(0, 0, ":", "AM", "PM") == "h:mm tt");
        CHECK(format_time("H:mm", 9, 5) == "9:05");
        CHECK(format_time("HH:mm", 9, 5) == "09:05");
        CHECK(format_time("h:mm tt", 13, 7) == "1:07 PM");
        CHECK(format_time("h:mm tt", 0, 30) == "12:30 AM");
        CHECK(format_time("h:mm tt", 15, 0, "am", "pm") == "3:00 pm"); // WIN.INI's own strings
    }
}
