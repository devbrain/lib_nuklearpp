//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file flags.hh
 * @brief nkx::flags, a type-safe bit set over an opted-in scoped enum, and the NKX_DECLARE_FLAGS macro.
 *
 * A scoped enum whose enumerators are single bits (usually Nuklear's NK_* constants) becomes a flag set by putting
 * NKX_DECLARE_FLAGS(E) right after it. Combining enumerators with `|`, `&`, `^` or `~` then yields an nkx::flags<E>,
 * which can be tested with has(), any() and empty() and handed to the C API through raw(). Enums that don't opt in
 * get no bitwise operators, and flags never converts implicitly to an integer, so bits from different enums can't
 * be mixed by accident.
 *
 * @code
 * nkx::flags<nkx::align> a = nkx::align::left | nkx::align::middle;
 * a &= ~nkx::align::middle;
 * if (a.has(nkx::align::left)) { ... }
 * @endcode
 */

#include <concepts>
#include <type_traits>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/detail/type_utils.hh>

namespace nkx {
    /**
     * @brief True when the enum E opted into nkx::flags.
     *
     * An enum opts in with NKX_DECLARE_FLAGS(E), which declares a marker function next to the enum; the trait finds
     * it through argument-dependent lookup. Enums that don't opt in get no bitwise operators.
     *
     * @tparam E The type to test.
     */
    template<typename E>
    inline constexpr bool is_flags_enum = requires(E e) {
        { nk_flags_enum_opt_in(e) } -> std::same_as <bool>;
    };

    /// An enum type that opted into nkx::flags with NKX_DECLARE_FLAGS.
    template<typename E>
    concept flags_enum = std::is_enum_v <E> && is_flags_enum <E>;

    /**
     * @brief A type-safe set of flags from a single opted-in enum.
     *
     * Holds a bit mask of the enum's underlying type. An enumerator converts implicitly to a one-flag set, so a
     * function taking `flags<E>` accepts a single `E` too. The set never converts implicitly to an integer: use raw()
     * to pass it to the C API. The default-constructed set is empty.
     *
     * @tparam E The flag enum; it must have opted in with NKX_DECLARE_FLAGS.
     */
    template<flags_enum E>
    class flags {
        public:
            using enum_type = E;                                ///< The flag enum.
            using underlying_type = std::underlying_type_t <E>; ///< The integer type of the mask.

            /// Creates an empty set.
            constexpr flags() noexcept = default;

            /// Creates a set holding `flag` (implicit, so an enumerator can be passed where a set is expected).
            constexpr flags(E flag) noexcept
                : m_mask(static_cast <underlying_type>(flag)) {
            }

            /// Creates a set from a raw bit mask; bits no enumerator defines are kept as they are.
            constexpr explicit flags(underlying_type mask) noexcept
                : m_mask(mask) {
            }

            // The operators are hidden friends: through the implicit flags(E) they also cover `flags op E` and
            // `E op flags`.

            /// Returns the union of two sets.
            friend constexpr flags operator|(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask | rhs.m_mask));
            }

            /// Returns the intersection of two sets.
            friend constexpr flags operator&(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask & rhs.m_mask));
            }

            /// Returns the flags set in exactly one of the two sets.
            friend constexpr flags operator^(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask ^ rhs.m_mask));
            }

            /**
             * @brief Returns the complement of a set.
             *
             * Inverts all bits of the underlying type, including those no enumerator defines, so the result is meant
             * for clearing flags (`f &= ~E::x`) rather than for storing.
             */
            friend constexpr flags operator~(flags f) noexcept {
                return flags(detail::cast_to <underlying_type>(~f.m_mask));
            }

            /// Adds the flags of `rhs`; returns `*this`.
            constexpr flags& operator|=(flags rhs) noexcept { return *this = *this | rhs; }
            /// Keeps only the flags also in `rhs`; returns `*this`.
            constexpr flags& operator&=(flags rhs) noexcept { return *this = *this & rhs; }
            /// Toggles the flags of `rhs`; returns `*this`.
            constexpr flags& operator^=(flags rhs) noexcept { return *this = *this ^ rhs; }

            /// Two sets are equal when their masks are equal.
            friend constexpr bool operator==(flags, flags) noexcept = default;

            /// Returns true if every flag of `f` is set (true for an empty `f`).
            [[nodiscard]] constexpr bool has(flags f) const noexcept { return (m_mask & f.m_mask) == f.m_mask; }

            /// Returns true if at least one flag of `f` is set (false for an empty `f`).
            [[nodiscard]] constexpr bool any(flags f) const noexcept { return (m_mask & f.m_mask) != 0; }

            /// Returns true if no flag is set.
            [[nodiscard]] constexpr bool empty() const noexcept { return m_mask == 0; }
            /// Returns true if at least one flag is set.
            constexpr explicit operator bool() const noexcept { return !empty(); }

            /// Returns the bit mask, for passing to the C API.
            [[nodiscard]] constexpr underlying_type raw() const noexcept { return m_mask; }

        private:
            underlying_type m_mask{};
    };

    namespace detail {
        /// Converts a flag set to Nuklear's nk_flags.
        template<flags_enum E>
        [[nodiscard]] constexpr nk_flags to_nk(flags <E> f) noexcept {
            return cast_to <nk_flags>(f.raw());
        }
    }
}

/**
 * @brief Opts the scoped enum E into nkx::flags and defines its `E op E` operators.
 *
 * Use it in the enum's own namespace (not inside a class), right after the enum, followed by a semicolon:
 * @code
 * namespace app {
 *     enum class window_flags : nk_flags { border = NK_WINDOW_BORDER, title = NK_WINDOW_TITLE };
 *     NKX_DECLARE_FLAGS(window_flags);
 * }
 * @endcode
 *
 * The macro defines a marker function that nkx::is_flags_enum detects, plus `|`, `&`, `^` and `~` on E, each
 * returning nkx::flags<E>. They live next to the enum so argument-dependent lookup finds them from any namespace;
 * `flags op E` and `E op flags` are handled by nkx::flags' own operators.
 *
 * @param E The enum type (unqualified, as declared in the current namespace).
 */
#define NKX_DECLARE_FLAGS(E)                                                                         \
    [[maybe_unused]] constexpr bool nk_flags_enum_opt_in(E) noexcept { return true; }               \
    [[nodiscard]] constexpr ::nkx::flags<E> operator|(E lhs, E rhs) noexcept {                       \
        return ::nkx::flags<E>(lhs) | rhs;                                                           \
    }                                                                                               \
    [[nodiscard]] constexpr ::nkx::flags<E> operator&(E lhs, E rhs) noexcept {                       \
        return ::nkx::flags<E>(lhs) & rhs;                                                           \
    }                                                                                               \
    [[nodiscard]] constexpr ::nkx::flags<E> operator^(E lhs, E rhs) noexcept {                       \
        return ::nkx::flags<E>(lhs) ^ rhs;                                                           \
    }                                                                                               \
    [[nodiscard]] constexpr ::nkx::flags<E> operator~(E e) noexcept { return ~::nkx::flags<E>(e); }    \
    static_assert(true, "require a trailing semicolon")
