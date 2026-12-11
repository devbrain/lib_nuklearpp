//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file format.hh
 * @brief How the text arguments of labels and other widgets are turned into text, and nkx::fixed for numbers.
 *
 * Widgets that show text take any number of arguments and print them one after another, without separators, the
 * way `std::cout << a << b` would: `nkx::label(ctx, "Size: ", w, "x", h)`. A single string argument is used as it is,
 * without copying. Byte-sized integers print as numbers, not characters; floating-point values use the stream
 * default (6 significant digits), or a fixed number of decimals when wrapped in nkx::fixed.
 *
 * @code
 * nkx::label(ctx, "Zoom: ", nkx::fixed(zoom * 100.0f, 0), "%");   // "Zoom: 150%"
 * @endcode
 */

#include <concepts>
#include <cstddef>
#include <iomanip>
#include <ios>
#include <ostream>
#include <sstream>
#include <string_view>
#include <type_traits>

#include <failsafe/detail/string_utils.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/image_ref.hh>

namespace nkx {
    /// A number to be printed with a fixed number of digits after the decimal point; made by nkx::fixed().
    struct fixed_value {
        double value; ///< The number.
        int digits;   ///< Digits after the decimal point; 0 or negative prints no fractional part.
    };

    /**
     * @brief Wraps a number so that it prints with `digits` digits after the decimal point.
     *
     * `nkx::fixed(40.0f, 1)` prints "40.0". Without it, floating-point values use the stream default: 6 significant
     * digits, switching to scientific notation for large values ("1.23457e+06").
     *
     * @param value  Any arithmetic value; it is converted to double.
     * @param digits Digits after the decimal point; 0 or negative prints no fractional part.
     * @return The wrapped value, to pass as a text argument or to stream with `operator<<`.
     */
    template<typename T>
        requires std::is_arithmetic_v <T>
    [[nodiscard]] constexpr fixed_value fixed(T value, int digits = 2) noexcept {
        if constexpr (std::same_as <T, double>) {
            return {value, digits};
        } else {
            return {static_cast <double>(value), digits};
        }
    }

    /**
     * @brief Prints a fixed_value in fixed notation.
     *
     * The stream's format flags and precision are restored afterwards.
     *
     * @param os The stream.
     * @param f  The number and its digits.
     * @return `os`.
     */
    inline std::ostream& operator<<(std::ostream& os, const fixed_value& f) {
        const std::ios_base::fmtflags saved_flags = os.flags();
        const std::streamsize saved_precision = os.precision();
        os << std::fixed << std::setprecision(f.digits > 0 ? f.digits : 0) << f.value;
        os.flags(saved_flags);
        os.precision(saved_precision);
        return os;
    }
}

namespace nkx::detail {
    /// The stream behind format_text: one per thread, reused so formatting doesn't allocate once it has grown.
    [[nodiscard]] inline std::ostringstream& text_stream() {
        thread_local std::ostringstream stream;
        return stream;
    }

    /// Appends one argument: byte-sized integers as numbers, text (any text_like type, an image too among them)
    /// as its characters, as to_text takes a lone argument (a null const char* is no text), an enum through the
    /// application's `operator<<` (an unscoped enum without one as its number), everything else through
    /// failsafe's stringification (numbers, bool, optional, containers, wstring...).
    template<typename T>
    void append_text(std::ostringstream& oss, const T& value) {
        // Reject icons, flags and images up front with one readable message instead of failsafe's page of
        // overload candidates.
        static_assert(!(std::is_enum_v <T> && !std::is_convertible_v <T, int> &&
                        !requires(std::ostream& os, const T& v) { os << v; }),
                      "nkx: a scoped enum (an icon such as nkx::symbol, a flag) isn't text: pass an icon where the "
                      "widget takes one, or format the value yourself");
        // (a type that is text and an image too is text: one rule here and in to_text)
        static_assert(!image_like <T> || text_like <T>,
                      "nkx: an image isn't text: pass it where the widget takes an icon");
        if constexpr (std::same_as <T, signed char> || std::same_as <T, unsigned char>) {
            oss << static_cast <int>(value);
        } else if constexpr (text_like <T>) {
            const string_span text = to_nk_text(value);
            if (text.length > 0) {
                oss.write(text.data, text.length);
            }
        } else if constexpr (std::is_enum_v <T>) {
            // Streamed here, not by failsafe: failsafe prints an enum its own way (the enumerator's name, or
            // "(type:value)"), without the application's operator<<.
            oss << value;
        } else {
            failsafe::detail::append_to_stream(oss, value);
        }
    }

    /**
     * @brief Joins `args` into one text, without separators, like `std::cout << a << b`.
     *
     * The result views a per-thread buffer that the next call on the same thread overwrites: use it
     * immediately (Nuklear copies text into its draw buffer, so passing it to a widget is fine).
     */
    template<typename... Args>
    [[nodiscard]] std::string_view format_text(const Args&... args) {
        std::ostringstream& oss = text_stream();
        oss.clear();
        oss.seekp(0); // rewind; the buffer keeps its capacity, and text past the new end is cut below
        oss.flags(std::ios_base::dec | std::ios_base::skipws);
        oss.precision(6);
        oss.fill(' ');
        oss.width(0);
        (append_text(oss, args), ...);
        const auto length = static_cast <std::streamoff>(oss.tellp());
        return length > 0 ? oss.view().substr(0, static_cast <std::size_t>(length)) : std::string_view{};
    }

    /// The text of a label: a single string is used as it is, anything else goes through format_text.
    template<typename... Args>
    [[nodiscard]] std::string_view to_text(const Args&... args) {
        if constexpr (sizeof...(Args) == 1 && (text_like <Args> && ...)) {
            return to_nk_text(args...).view();
        } else {
            return format_text(args...);
        }
    }
}
