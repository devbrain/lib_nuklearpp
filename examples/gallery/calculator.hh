#pragma once

/**
 * @file calculator.hh
 * @brief "Calculator" (Nuklear's demo/common/calculator.c): the four-function calculator, its state in a struct
 * instead of statics
 */

#include <nuklearpp/nuklearpp.hh>

#include <string>

namespace gallery {
    class calculator_window {
        public:
            void draw(nkx::context_ref ctx, bool& open);

        private:
            /// A key: a digit, an operator (+ - * /), '=' or 'C'
            void press(char key);
            /// Applies `pending` to the two operands
            void solve(char pending);
            /// The operand the digits go to
            [[nodiscard]] double& current() { return m_editing_b ? m_b : m_a; }

            double m_a{0};
            double m_b{0};
            bool m_editing_b{false}; ///< digits go to b (after an operator), else to a
            bool m_op_pressed{false}; ///< an operator was the last key
            char m_op{0};             ///< the pending operator, 0 for none
            std::string m_display{"0.00"};
    };
}
