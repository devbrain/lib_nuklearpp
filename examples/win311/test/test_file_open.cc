/**
 * @file test_file_open.cc
 * @brief COMMDLG's File Open: its file patterns
 */

#include <doctest/doctest.h>

#include "ui/file_open.hh"

using win311::ui::file_open;

TEST_SUITE("file open") {
    TEST_CASE("patterns: DOS wildcards, several separated by ';', ignoring case") {
        CHECK(file_open::matches("*.exe;*.pif;*.com;*.bat", "CALC.EXE"));
        CHECK(file_open::matches("*.exe;*.pif;*.com;*.bat", "dosprmpt.pif"));
        CHECK_FALSE(file_open::matches("*.exe;*.pif;*.com;*.bat", "win.ini"));
        CHECK(file_open::matches("*.*", "README"));    // every file, with an extension or not
        CHECK(file_open::matches("*.*", "win.ini"));
        CHECK(file_open::matches("c?lc.*", "calc.hlp"));
        CHECK_FALSE(file_open::matches("c?lc.*", "clock.exe"));
        CHECK(file_open::matches("*.ini", "PROGMAN.INI"));
    }
}
