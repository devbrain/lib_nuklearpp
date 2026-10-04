//
// Created by igor on 01/10/2026.
//

#pragma once

#include <concepts>
#include <type_traits>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/detail/type_utils.hh>

namespace nkx {
    /**
     * @brief Opt-in trait marking an enum as a combinable bit-flag set.
     *        True when NKX_DECLARE_FLAGS(E) was used next to the enum (detected through ADL);
     *        enums that don't opt in get no bitwise operators.
     */
    template<typename E>
    inline constexpr bool is_flags_enum = requires(E e) {
        { nk_flags_enum_opt_in(e) } -> std::same_as <bool>;
    };

    template<typename E>
    concept flags_enum = std::is_enum_v <E> && is_flags_enum <E>;

    /**
     * @brief Type-safe set of flags from a single opted-in enum.
     *        Never converts implicitly to an integer; use raw() or detail::to_nk() for the C API.
     */
    template<flags_enum E>
    class flags {
        public:
            using enum_type = E;
            using underlying_type = std::underlying_type_t <E>;

            constexpr flags() noexcept = default;

            constexpr flags(E flag) noexcept
                : m_mask(static_cast <underlying_type>(flag)) {
            }

            constexpr explicit flags(underlying_type mask) noexcept
                : m_mask(mask) {
            }

            // Hidden friends: also cover `flags op E` and `E op flags` via the implicit flags(E)
            friend constexpr flags operator|(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask | rhs.m_mask));
            }

            friend constexpr flags operator&(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask & rhs.m_mask));
            }

            friend constexpr flags operator^(flags lhs, flags rhs) noexcept {
                return flags(detail::cast_to <underlying_type>(lhs.m_mask ^ rhs.m_mask));
            }

            // Inverts all bits of the underlying type, including ones no enumerator defines;
            // intended for clearing: f &= ~E::x
            friend constexpr flags operator~(flags f) noexcept {
                return flags(detail::cast_to <underlying_type>(~f.m_mask));
            }

            constexpr flags& operator|=(flags rhs) noexcept { return *this = *this | rhs; }
            constexpr flags& operator&=(flags rhs) noexcept { return *this = *this & rhs; }
            constexpr flags& operator^=(flags rhs) noexcept { return *this = *this ^ rhs; }

            friend constexpr bool operator==(flags, flags) noexcept = default;

            /// True if every bit of `f` is set
            [[nodiscard]] constexpr bool has(flags f) const noexcept { return (m_mask & f.m_mask) == f.m_mask; }

            /// True if at least one bit of `f` is set
            [[nodiscard]] constexpr bool any(flags f) const noexcept { return (m_mask & f.m_mask) != 0; }

            [[nodiscard]] constexpr bool empty() const noexcept { return m_mask == 0; }
            constexpr explicit operator bool() const noexcept { return !empty(); }

            [[nodiscard]] constexpr underlying_type raw() const noexcept { return m_mask; }

        private:
            underlying_type m_mask{};
    };

    namespace detail {
        /**
         * @brief Convert a flag set to Nuklear's nk_flags
         */
        template<flags_enum E>
        [[nodiscard]] constexpr nk_flags to_nk(flags <E> f) noexcept {
            return cast_to <nk_flags>(f.raw());
        }
    }
}

/**
 * @brief Opt an enum into nkx::flags and define its `E op E` operators.
 *        Use in the enum's own namespace (not inside a class), right after the enum:
 * @code
 * namespace app {
 *     enum class window_flags : nk_flags { border = NK_WINDOW_BORDER, title = NK_WINDOW_TITLE };
 *     NKX_DECLARE_FLAGS(window_flags);
 * }
 * @endcode
 *
 *        The operators live next to the enum so argument-dependent lookup finds them from any namespace;
 *        `flags op E` and `E op flags` are handled by nkx::flags' hidden friends.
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
