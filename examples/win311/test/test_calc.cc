/**
 * @file test_calc.cc
 * @brief Calculator's standard mode
 */

#include <doctest/doctest.h>

#include "apps/calc_engine.hh"

#include <string>

using win311::apps::calc_engine;
using op = calc_engine::op;

namespace {
    /// Types `keys`: digits, '.', + - * /, '=', 'n' (+/-), 'q' (sqrt), '%', 'r' (1/x), 'b' (Back)
    void type(calc_engine& c, const std::string& keys) {
        for (const char k : keys) {
            if (k >= '0' && k <= '9') c.digit(k - '0');
            else if (k == '.') c.point();
            else if (k == '+') c.operation(op::add);
            else if (k == '-') c.operation(op::subtract);
            else if (k == '*') c.operation(op::multiply);
            else if (k == '/') c.operation(op::divide);
            else if (k == '=') c.equals();
            else if (k == 'n') c.negate();
            else if (k == 'q') c.sqrt();
            else if (k == '%') c.percent();
            else if (k == 'r') c.reciprocal();
            else if (k == 'b') c.back();
        }
    }
}

TEST_SUITE("calculator") {
    TEST_CASE("the display: a point always, 13 digits, an exponent beyond") {
        CHECK(calc_engine::format(0) == "0.");
        CHECK(calc_engine::format(42) == "42.");
        CHECK(calc_engine::format(2.5) == "2.5");
        CHECK(calc_engine::format(-0.125) == "-0.125");
        CHECK(calc_engine::format(1.0 / 3) == "0.3333333333333");
        CHECK(calc_engine::format(1234567890123.0) == "1234567890123.");
        CHECK(calc_engine::format(1e15) == "1.e+15");
        calc_engine c;
        CHECK(c.display() == "0.");
        type(c, "12.50");
        CHECK(c.display() == "12.50");
        type(c, "b");
        CHECK(c.display() == "12.5");
    }

    TEST_CASE("arithmetic chains from left to right; = repeats the last operation") {
        calc_engine c;
        type(c, "2+3*4=");
        CHECK(c.display() == "20.");
        type(c, "=");
        CHECK(c.display() == "80.");
        c.clear();
        type(c, "10-4=");
        CHECK(c.display() == "6.");
        c.clear();
        type(c, "7+*2="); // the second operator replaces the first
        CHECK(c.display() == "14.");
    }

    TEST_CASE("unary keys, percent, errors") {
        calc_engine c;
        type(c, "9q");
        CHECK(c.display() == "3.");
        type(c, "n");
        CHECK(c.display() == "-3.");
        c.clear();
        type(c, "4r");
        CHECK(c.display() == "0.25");
        c.clear();
        type(c, "200+10%");
        CHECK(c.display() == "20.");
        type(c, "=");
        CHECK(c.display() == "220.");
        c.clear();
        type(c, "1/0=");
        CHECK(c.failure() == calc_engine::error::divide_by_zero);
        type(c, "5"); // ignored until cleared
        CHECK(c.failure() == calc_engine::error::divide_by_zero);
        c.clear();
        CHECK(c.failure() == calc_engine::error::none);
        type(c, "4nq");
        CHECK(c.failure() == calc_engine::error::invalid);
    }

    TEST_CASE("the memory survives C") {
        calc_engine c;
        type(c, "5");
        c.memory_store();
        CHECK(c.has_memory());
        type(c, "3");
        c.memory_add();
        c.clear();
        c.memory_recall();
        CHECK(c.display() == "8.");
        c.memory_clear();
        CHECK_FALSE(c.has_memory());
    }
}
