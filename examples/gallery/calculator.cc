/**
 * @file calculator.cc
 * @brief "Calculator": a display field and a 4x4 keypad
 */

#include "calculator.hh"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace gallery {
    void calculator_window::draw(nkx::context_ref ctx, bool& open) {
        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::title |
                               nkx::window_flags::closable | nkx::window_flags::no_scrollbar;
        nkx_window(ctx, open, "Calculator", nkx::rect(440, 570, 180, 245), flags) {
            // The display shows the current operand; typing into it replaces the operand
            nkx_row(ctx, 35, 1) {
                const auto field = nkx::edit(ctx, {.flags = nkx::edit_simple, .filter = nkx::filter::floating},
                                            m_display);
                if (field.changed) {
                    current() = std::strtod(m_display.c_str(), nullptr);
                }
                if (!field.focused) {
                    std::array<char, 64> text{};
                    std::snprintf(text.data(), text.size(), "%.2f", current());
                    m_display = text.data();
                }
            }

            static constexpr std::array<std::string_view, 4> keys{"789+", "456-", "123*", "C0=/"};
            nkx_grid(ctx, 35, 4) {
                for (const std::string_view row : keys) {
                    for (std::size_t i = 0; i < row.size(); ++i) {
                        if (nkx::button(ctx, row.substr(i, 1))) {
                            press(row[i]);
                        }
                    }
                }
            }
        }
    }

    void calculator_window::press(char key) {
        if (key >= '0' && key <= '9') {
            current() = current() * 10.0 + (key - '0');
            m_op_pressed = false;
        } else if (key == 'C') {
            *this = calculator_window{};
        } else if (key == '=') {
            const char pending = m_op;
            m_op = 0;
            solve(pending);
        } else { // + - * /
            const char pending = m_op;
            bool chained = false;
            if (!m_op_pressed) {
                chained = m_editing_b; // a second operator applies the first one
                m_editing_b = true;
            }
            m_op = key;
            m_op_pressed = true;
            if (chained) {
                solve(pending);
            }
        }
    }

    void calculator_window::solve(char pending) {
        switch (pending) {
            case '+': m_a += m_b; break;
            case '-': m_a -= m_b; break;
            case '*': m_a *= m_b; break;
            case '/': m_a /= m_b; break;
            default: break;
        }
        m_editing_b = m_op_pressed;
        m_b = 0;
        m_op_pressed = false;
    }
}
