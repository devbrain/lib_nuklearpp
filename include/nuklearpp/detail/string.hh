//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file string.hh
 * @brief Conversion of any string type to the forms Nuklear's C API takes.
 *
 * Functions that take text accept anything convertible to std::string_view (std::string, string literals,
 * const char*) and any type with `data()` and `size()` returning characters. Nuklear takes text either as a pointer
 * and an int length or as a null-terminated C string; the helpers here produce both, copying only when a string
 * without a terminator has to be terminated.
 */

#include <concepts>
#include <type_traits>
#include <string_view>
#include <string>
#include <algorithm>
#include <limits>
#include <ranges>
#include <utility>
#include <nuklearpp/nuklear.hh>

namespace nkx::detail {

    // =========================================================================
    // String Concepts
    // =========================================================================

    /**
     * @brief Types implicitly convertible to std::string_view (std::string, std::string_view, const char*, literals).
     *
     * Not nullptr: it converts under C++20, to a view of nothing at all (C++23 deletes that constructor).
     */
    template<typename T>
    concept string_like = std::convertible_to<T, std::string_view> && !std::is_null_pointer_v<std::remove_cvref_t<T>>;

    /**
     * @brief Custom string-like types providing .data() and .size() (e.g. std::span<const char>).
     */
    template<typename T>
    concept string_custom_like = (!string_like<T>) && requires(const T& t) {
        { t.data() } -> std::convertible_to<const char*>;
        { t.size() } -> std::convertible_to<std::size_t>;
    };

    /**
     * @brief Any string or text-view type.
     */
    template<typename T>
    concept text_like = string_like<T> || string_custom_like<T>;

    /**
     * @brief A random-access, sized range of texts that can be read in place.
     *
     * Its elements are lvalues of a text type, or values of std::string_view or const char*. A range making strings
     * on the fly, such as a transform returning std::string, is rejected: it would leave a view of a destroyed
     * temporary. Core's combos and the toolkit's string_list take these.
     */
    template<typename R>
    concept in_place_text_range =
        std::ranges::random_access_range<const R> && std::ranges::sized_range<const R> &&
        (std::is_lvalue_reference_v<std::ranges::range_reference_t<const R>>
             ? text_like<std::remove_cvref_t<std::ranges::range_reference_t<const R>>>
             : (std::same_as<std::remove_cv_t<std::ranges::range_reference_t<const R>>, std::string_view> ||
                std::same_as<std::remove_cv_t<std::ranges::range_reference_t<const R>>, const char*>));

    /**
     * @brief Types guaranteed to be null-terminated C strings (const char*, char arrays, std::string).
     */
    template<typename T>
    concept c_string_like = (std::is_pointer_v<std::decay_t<T>> &&
                            std::is_same_v<std::remove_cv_t<std::remove_pointer_t<std::decay_t<T>>>, char>) ||
                           requires(const T& t) {
                               { t.c_str() } -> std::convertible_to<const char*>;
                           };

    // =========================================================================
    // string_span (Lightweight (const char* data, int length) for Nuklear C API)
    // =========================================================================

    /**
     * @brief Non-owning string slice with an int length, matching Nuklear's C API signatures.
     */
    struct string_span {
        const char* data{nullptr}; ///< First character; may be null for an empty span.
        int length{0};             ///< Length in bytes.

        /// True if the span has no characters.
        [[nodiscard]] constexpr bool empty() const noexcept { return length <= 0; }

        /// The span as a string_view (empty for a null or empty span).
        [[nodiscard]] constexpr std::string_view view() const noexcept {
            return (data && length > 0)
                ? std::string_view(data, static_cast<std::size_t>(length))
                : std::string_view{};
        }

        /// Same as view().
        [[nodiscard]] constexpr operator std::string_view() const noexcept {
            return view();
        }
    };

    // =========================================================================
    // String Converters
    // =========================================================================

    /**
     * @brief Converts any text-like type to a string_span (data and int length).
     *
     * A null const char* gives an empty span; lengths beyond INT_MAX are clamped.
     */
    template<text_like T>
    [[nodiscard]] constexpr string_span to_nk(const T& s) noexcept {
        if constexpr (std::is_pointer_v<std::decay_t<T>>) {
            const char* ptr = s;
            if (!ptr) return string_span{ nullptr, 0 };
            std::size_t sz = std::char_traits<char>::length(ptr);
            int len = static_cast<int>(std::min<std::size_t>(sz, static_cast<std::size_t>(std::numeric_limits<int>::max())));
            return string_span{ ptr, len };
        } else if constexpr (string_like<T>) {
            std::string_view sv = s;
            int len = static_cast<int>(std::min<std::size_t>(sv.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
            return string_span{ sv.data(), len };
        } else {
            int len = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(s.size()), static_cast<std::size_t>(std::numeric_limits<int>::max())));
            return string_span{ s.data(), len };
        }
    }

    /**
     * @brief Same as to_nk(s) for text.
     */
    template<text_like T>
    [[nodiscard]] constexpr string_span to_nk_text(const T& s) noexcept {
        return to_nk(s);
    }

    /**
     * @brief Returns the null-terminated pointer of a c_string_like value.
     */
    template<c_string_like T>
    [[nodiscard]] constexpr const char* to_c_str(const T& s) noexcept {
        if constexpr (std::is_pointer_v<std::decay_t<T>> || std::is_array_v<std::remove_reference_t<T>>) {
            return s;
        } else {
            return s.c_str();
        }
    }

    // =========================================================================
    // null_terminated_string (RAII null-terminator for string_view when needed)
    // =========================================================================

    /**
     * @brief Wrapper providing a guaranteed null-terminated C string.
     *
     * - c_string_like sources are borrowed (no copy, no allocation); they must outlive the wrapper.
     * - std::string_view sources are copied: up to inline_capacity characters into an internal buffer
     *   (no allocation, suitable for per-frame titles and names), longer ones onto the heap.
     *
     * Copies and moves are independent of the source object. Embedded '\0' characters truncate c_str().
     */
    class null_terminated_string {
    public:
        /// Longest string_view stored without allocating (excludes the terminator)
        static constexpr std::size_t inline_capacity = 127;

        /// An empty string.
        constexpr null_terminated_string() noexcept = default;

        /// Borrows the pointer of a null-terminated source, which must outlive this object.
        template<c_string_like T>
        constexpr null_terminated_string(const T& s) noexcept
            : ptr_(to_c_str(s)) {}

        /// Copies `sv` (inline up to inline_capacity characters, on the heap beyond).
        constexpr explicit null_terminated_string(std::string_view sv) {
            if (sv.size() <= inline_capacity) {
                std::char_traits<char>::copy(inline_, sv.data(), sv.size());
                inline_[sv.size()] = '\0';
                storage_ = storage::inline_buffer;
            } else {
                heap_.assign(sv.data(), sv.size());
                storage_ = storage::heap;
            }
        }

        /// The null-terminated string; "" for a default-constructed object or a null borrowed pointer.
        [[nodiscard]] constexpr const char* c_str() const noexcept {
            // Resolved on access so copies/moves never point into another object's storage
            switch (storage_) {
                case storage::inline_buffer:
                    return inline_;
                case storage::heap:
                    return heap_.c_str();
                case storage::borrowed:
                    break;
            }
            return ptr_ ? ptr_ : "";
        }

        /// Same as c_str().
        [[nodiscard]] constexpr operator const char*() const noexcept {
            return c_str();
        }

    private:
        enum class storage : unsigned char { borrowed, inline_buffer, heap };

        const char* ptr_{nullptr};
        std::string heap_{};
        storage storage_{storage::borrowed};
        char inline_[inline_capacity + 1]{};
    };

    /**
     * @brief Makes any text-like value null-terminated, borrowing it when it already is and copying otherwise.
     */
    template<text_like T>
    [[nodiscard]] inline null_terminated_string to_null_terminated(const T& s) {
        if constexpr (c_string_like<T>) {
            return null_terminated_string(s);
        } else {
            std::string_view sv = to_nk(s);
            return null_terminated_string(sv);
        }
    }

    // =========================================================================
    // UTF-8 Helpers wrapping Nuklear's native UTF routines
    // =========================================================================

    /// One rune encoded as UTF-8, null-terminated.
    struct utf8_encoded {
        char data[5]{0, 0, 0, 0, 0}; ///< Up to 4 bytes and the terminator.
        int length{0};               ///< Number of bytes.

        /// The encoded bytes as a string_view.
        [[nodiscard]] constexpr std::string_view view() const noexcept {
            return (length > 0)
                ? std::string_view(data, static_cast<std::size_t>(length))
                : std::string_view{};
        }
        /// The encoded bytes as a C string.
        [[nodiscard]] constexpr const char* c_str() const noexcept { return data; }
    };

    /**
     * @brief Counts the Unicode runes in a UTF-8 string.
     */
    [[nodiscard]] inline int utf8_rune_count(std::string_view sv) noexcept {
        if (sv.empty()) return 0; // data() may be null; Nuklear asserts on null input
        int len = static_cast<int>(std::min<std::size_t>(sv.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
        return nk_utf_len(sv.data(), len);
    }

    /**
     * @brief Decodes the first Unicode rune of a UTF-8 string.
     * @return The rune and the number of bytes it took (0 for an empty string).
     */
    [[nodiscard]] inline std::pair<nk_rune, int> utf8_decode(std::string_view sv) noexcept {
        nk_rune rune = 0;
        if (sv.empty()) return { rune, 0 }; // data() may be null; Nuklear asserts on null input
        int len = static_cast<int>(std::min<std::size_t>(sv.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
        int bytes = nk_utf_decode(sv.data(), &rune, len);
        return { rune, bytes };
    }

    /**
     * @brief Encodes a Unicode rune as UTF-8 (an invalid rune becomes U+FFFD, the replacement character).
     */
    [[nodiscard]] inline utf8_encoded utf8_encode(nk_rune rune) noexcept {
        utf8_encoded enc{};
        enc.length = nk_utf_encode(rune, enc.data, 4);
        enc.data[enc.length] = '\0';
        return enc;
    }

} // namespace nkx::detail
