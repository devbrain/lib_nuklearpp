#pragma once

/**
 * @file calc_engine.hh
 * @brief Calculator's standard mode: number entry, the four operations, sqrt, %, 1/x, +/-, the memory, and the
 * display text as Windows 3.1's Calculator shows it ("0.", "12.5", errors from CALC.EXE's strings)
 */

#include <cstdint>
#include <string>

namespace win311::apps {
    class calc_engine {
        public:
            enum class op : std::uint8_t { none, add, subtract, multiply, divide };
            /// What went wrong: CALC.EXE's strings 67 to 70
            enum class error : std::uint8_t { none, divide_by_zero = 67, invalid = 68, undefined = 69, too_large = 70 };

            // Keys
            void digit(int d);
            void point();
            void operation(op o);
            void equals();
            void sqrt();
            void percent();
            void reciprocal();
            void negate();
            void clear();        ///< C: everything but the memory
            void clear_entry();  ///< CE: the number being entered
            void back();         ///< Back: the last digit entered
            void memory_clear();
            void memory_recall();
            void memory_store();
            void memory_add();
            /// Paste: the number in `text`, if it is one (as if typed)
            void paste(const std::string& text);

            /// The display's text (without an error: see failure())
            [[nodiscard]] std::string display() const;
            [[nodiscard]] error failure() const noexcept { return m_error; }
            [[nodiscard]] bool has_memory() const noexcept { return m_memory != 0.0; }
            /// The value shown
            [[nodiscard]] double value() const;

            /// A number as Calculator shows it: up to 13 significant digits, always with a point ("0.", "2.5"), an
            /// exponent beyond them ("1.e+15")
            [[nodiscard]] static std::string format(double v);

        private:
            void show(double v);
            [[nodiscard]] double apply(double a, op o, double b);

            std::string m_entry{"0"};  ///< the number being typed
            bool m_entering{false};
            double m_shown{0};         ///< the value shown when not entering
            double m_acc{0};
            op m_pending{op::none};
            op m_last_op{op::none};    ///< for = again
            double m_last_operand{0};
            double m_memory{0};
            error m_error{error::none};
    };
}
