#pragma once

/**
 * @file id.hh
 * @brief nkx::id, an identity built from an application's key (an integer or an enumerator), a name, or a handle of
 * the application's own with a to_nk_id(); the same type in the core and the toolkit.
 *
 * Widgets whose labels repeat or change (rows of a table, menu items, tree nodes, groups, list views) take an
 * explicit identity so their state survives the change. A name and an id built from that name are the same
 * identity: `nkx::id{"log"}` and `"log"` name the same group.
 *
 * An enumerator is a key (its value), and an application's own handle type becomes one with an
 * `nkx::id to_nk_id(const T&)` found by argument-dependent lookup, that is, declared in the handle's namespace:
 *
 * @code
 * namespace game {
 *     struct unit_handle { std::uint32_t index; };
 *     constexpr nkx::id to_nk_id(unit_handle h) noexcept { return nkx::id{h.index}; }
 * }
 * nkx_tree(ctx, {.id = unit.handle}, nkx::tree_kind::node, unit.name) { ... }
 * @endcode
 */

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace nkx {
    namespace detail {
        /// Returns a name's identity value: the 64-bit FNV-1a hash of its bytes (the toolkit hashes names likewise).
        [[nodiscard]] constexpr std::uint64_t name_hash(std::string_view text) noexcept {
            std::uint64_t h = 0xCBF29CE484222325ull;
            for (const char c : text) {
                h ^= static_cast<unsigned char>(c);
                h *= 0x100000001B3ull;
            }
            return h;
        }
    }

    struct id;

    namespace detail::id_hook {
        // Only argument-dependent lookup may find a type's conversion: this declaration hides every to_nk_id of the
        // enclosing namespaces from the unqualified call below.
        void to_nk_id() = delete;

        /// T's library converts it to an identity with a to_nk_id(const T&) found by argument-dependent lookup,
        /// returning an nkx::id by value or by reference.
        template<typename T>
        concept convertible = requires(const T& t) { to_nk_id(t); } &&
                              std::same_as<std::remove_cvref_t<decltype(to_nk_id(std::declval<const T&>()))>, id>;

        /// Converts `key` with its library's to_nk_id.
        template<convertible T>
        [[nodiscard]] constexpr id convert(const T& key);
    }

    /**
     * @brief An explicit identity for things whose labels repeat or change: rows of a table, a toolkit control's
     * `.identity`, a menu item, a tree node, a group, a list view.
     *
     * It is built from either:
     * - an application's key, an integer kept as it is (`nkx::id{row.key}`; 0 is a valid key, for example a table's
     *   first row). Where an identity is reported back (a tree's selection), the value is that key;
     * - a name (`.identity = "ok"`), whose value is the name's hash. It is the same identity as the name itself
     *   where a name is taken;
     * - an enumerator, the key of its value;
     * - a handle of the application's own type, with an `nkx::id to_nk_id(const T&)` found by argument-dependent
     *   lookup (see this file's description).
     *
     * A default-constructed id is empty: it means "no identity given", and a widget then falls back to its label.
     * An identity given to a toolkit menu item never equals the identity of any label. In the toolkit, identities
     * are interpreted within the identity scopes that are open (nkx_ui_id_scope), as names are.
     *
     * @code
     * for (const auto& row : app.rows) {
     *     nkx_tree(ctx, {.id = row.key}, nkx::tree_kind::node, row.title) { ... }   // one state per key
     * }
     * @endcode
     */
    struct id {
        std::uint64_t value{0}; ///< The key as given, or the name's hash; 0 when empty (but 0 is also a valid key).
        bool given{false}; ///< True if built from a key or a name; false for the empty (default) id.

        /// The empty identity: none given.
        constexpr id() noexcept = default;

        /// An application's key: any integer type except bool and the character types (`'a'` would be the key 97,
        /// not the name "a").
        template<std::integral I>
            requires (!std::same_as<I, bool> && !std::same_as<I, char> && !std::same_as<I, wchar_t> &&
                      !std::same_as<I, char8_t> && !std::same_as<I, char16_t> && !std::same_as<I, char32_t>)
        constexpr id(I key) noexcept // NOLINT(google-explicit-constructor)
            : value(static_cast<std::uint64_t>(key)),
              given(true) {
        }

        /// A name (anything convertible to std::string_view): the same identity as the name gives where a name is
        /// taken. Only the name's hash is kept, so the string need not outlive the id.
        template<typename S>
            requires std::convertible_to<const S&, std::string_view> && (!std::integral<S>) &&
                     (!std::same_as<S, std::nullptr_t>)
        constexpr id(const S& name) noexcept // NOLINT(google-explicit-constructor)
            : value(detail::name_hash(std::string_view(name))),
              given(true) {
        }

        /// An enumerator, as the key of its value (a scoped or unscoped enumeration of any underlying type).
        template<typename E>
            requires std::is_enum_v<E>
        constexpr id(E key) noexcept // NOLINT(google-explicit-constructor)
            : value(static_cast<std::uint64_t>(static_cast<std::underlying_type_t<E>>(key))),
              given(true) {
        }

        /// An application's handle, as its library's to_nk_id() makes it (see this file's description).
        template<typename T>
            requires (!std::same_as<T, id> && !std::is_enum_v<T> && !std::integral<T> &&
                      !std::convertible_to<const T&, std::string_view> && detail::id_hook::convertible<T>)
        constexpr id(const T& key) // NOLINT(google-explicit-constructor)
            : id(detail::id_hook::convert(key)) {
        }

        id(std::nullptr_t) = delete; ///< Deleted: a null pointer is not a name.

        /// True if no identity was given (the default-constructed id).
        [[nodiscard]] constexpr bool empty() const noexcept { return !given; }

        /// True if both are empty, or both are given with the same value (a key equal to a name's hash compares equal
        /// to that name).
        friend constexpr bool operator==(const id&, const id&) noexcept = default;
    };

    template<detail::id_hook::convertible T>
    constexpr id detail::id_hook::convert(const T& key) {
        return to_nk_id(key);
    }

    /// Any type the library takes as an identity: an integer key, a name, an enumerator, or a handle with a to_nk_id().
    template<typename T>
    concept id_like = std::convertible_to<const T&, id>;

    namespace detail {
        /// Returns an identity as a string for Nuklear's functions that identify things by a string (a menu, a
        /// group): "##" followed by the value's 16 hex digits. The string is an identifier only and is never displayed.
        [[nodiscard]] inline std::string id_text(id ident) {
            std::string out = "##0000000000000000";
            std::uint64_t v = ident.value;
            for (std::size_t i = out.size(); i > 2; --i) {
                out[i - 1] = "0123456789abcdef"[v & 0xF];
                v >>= 4;
            }
            return out;
        }
    }
}
