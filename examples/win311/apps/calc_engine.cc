/**
 * @file calc_engine.cc
 * @brief Calculator's standard mode
 */

#include "apps/calc_engine.hh"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace win311::apps {
    namespace {
        constexpr int max_digits = 13;

        [[nodiscard]] int digits_in(const std::string& s) {
            int n = 0;
            for (const char c : s) {
                n += c >= '0' && c <= '9' ? 1 : 0;
            }
            return n;
        }
    }

    std::string calc_engine::format(double v) {
        if (v == 0.0 || !std::isfinite(v)) {
            return "0.";
        }
        const double mag = std::fabs(v);
        const int exponent = static_cast<int>(std::floor(std::log10(mag)));
        char buf[64];
        if (exponent >= max_digits || exponent < -(max_digits - 1)) {
            // Exponent form: the mantissa's trailing zeros dropped, its point kept
            std::snprintf(buf, sizeof buf, "%.*e", max_digits - 1, v);
            std::string s(buf);
            const std::size_t e = s.find('e');
            std::string mantissa = s.substr(0, e);
            std::string exp = s.substr(e);
            while (!mantissa.empty() && mantissa.back() == '0') {
                mantissa.pop_back();
            }
            return mantissa + exp;
        }
        const int decimals = std::max(0, max_digits - 1 - exponent);
        std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
        std::string s(buf);
        if (s.find('.') != std::string::npos) {
            while (s.back() == '0') {
                s.pop_back();
            }
        } else {
            s.push_back('.');
        }
        return s == "-0." ? "0." : s;
    }

    std::string calc_engine::display() const {
        if (m_entering) {
            return m_entry.find('.') == std::string::npos ? m_entry + "." : m_entry;
        }
        return format(m_shown);
    }

    double calc_engine::value() const {
        return m_entering ? std::strtod(m_entry.c_str(), nullptr) : m_shown;
    }

    void calc_engine::show(double v) {
        m_entering = false;
        if (!std::isfinite(v)) {
            m_error = error::too_large;
            v = 0;
        }
        m_shown = v;
    }

    double calc_engine::apply(double a, op o, double b) {
        switch (o) {
            case op::add: return a + b;
            case op::subtract: return a - b;
            case op::multiply: return a * b;
            case op::divide:
                if (b == 0.0) {
                    m_error = error::divide_by_zero;
                    return 0;
                }
                return a / b;
            default: return b;
        }
    }

    void calc_engine::digit(int d) {
        if (m_error != error::none) {
            return;
        }
        if (!m_entering) {
            m_entry = "0";
            m_entering = true;
        }
        if (digits_in(m_entry) >= max_digits) {
            return;
        }
        const char c = static_cast<char>('0' + d);
        if (m_entry == "0") {
            m_entry = std::string(1, c);
        } else if (m_entry == "-0") {
            m_entry = std::string("-") + c;
        } else {
            m_entry.push_back(c);
        }
    }

    void calc_engine::point() {
        if (m_error != error::none) {
            return;
        }
        if (!m_entering) {
            m_entry = "0";
            m_entering = true;
        }
        if (m_entry.find('.') == std::string::npos) {
            m_entry.push_back('.');
        }
    }

    void calc_engine::operation(op o) {
        if (m_error != error::none) {
            return;
        }
        const double v = value();
        if (m_pending != op::none && m_entering) {
            m_acc = apply(m_acc, m_pending, v);
            show(m_acc);
        } else if (m_pending == op::none) {
            m_acc = v;
            show(v);
        }
        m_pending = o; // pressed again: the new one replaces it
        m_entering = false;
    }

    void calc_engine::equals() {
        if (m_error != error::none) {
            return;
        }
        if (m_pending != op::none) {
            const double operand = value();
            m_last_op = m_pending;
            m_last_operand = operand;
            m_acc = apply(m_acc, m_pending, operand);
            m_pending = op::none;
            show(m_acc);
        } else if (m_last_op != op::none) {
            m_acc = apply(value(), m_last_op, m_last_operand); // = again repeats the last operation
            show(m_acc);
        } else {
            show(value());
        }
    }

    void calc_engine::sqrt() {
        if (m_error != error::none) {
            return;
        }
        const double v = value();
        if (v < 0) {
            m_error = error::invalid;
            return;
        }
        show(std::sqrt(v));
    }

    void calc_engine::percent() {
        if (m_error != error::none) {
            return;
        }
        // x op y %: y becomes x * y / 100 (alone: 0)
        show(m_pending != op::none ? m_acc * value() / 100.0 : 0.0);
    }

    void calc_engine::reciprocal() {
        if (m_error != error::none) {
            return;
        }
        const double v = value();
        if (v == 0.0) {
            m_error = error::divide_by_zero;
            return;
        }
        show(1.0 / v);
    }

    void calc_engine::negate() {
        if (m_error != error::none) {
            return;
        }
        if (m_entering) {
            m_entry = m_entry[0] == '-' ? m_entry.substr(1) : "-" + m_entry;
        } else {
            show(-m_shown);
        }
    }

    void calc_engine::clear() {
        const double memory = m_memory;
        *this = calc_engine{};
        m_memory = memory;
    }

    void calc_engine::clear_entry() {
        m_error = error::none;
        m_entry = "0";
        m_entering = true;
    }

    void calc_engine::back() {
        if (m_error != error::none || !m_entering) {
            return;
        }
        m_entry.pop_back();
        if (m_entry.empty() || m_entry == "-") {
            m_entry = "0";
        }
    }

    void calc_engine::memory_clear() {
        m_memory = 0;
    }

    void calc_engine::memory_recall() {
        if (m_error == error::none) {
            show(m_memory);
        }
    }

    void calc_engine::memory_store() {
        if (m_error == error::none) {
            m_memory = value();
            m_entering = false;
            m_shown = m_memory;
        }
    }

    void calc_engine::memory_add() {
        if (m_error == error::none) {
            m_memory += value();
            m_shown = value();
            m_entering = false;
        }
    }

    void calc_engine::paste(const std::string& text) {
        char* end = nullptr;
        const double v = std::strtod(text.c_str(), &end);
        if (end == text.c_str()) {
            return;
        }
        if (m_error != error::none) {
            return;
        }
        show(v);
    }
}
