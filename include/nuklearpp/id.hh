#pragma once

/**
 * @file id.hh
 * @brief nkx::id, an identity built from an application's key (an integer) or a name; the same type in the core and
 * the toolkit.
 *
 * Widgets whose labels repeat or change (rows of a table, menu items, tree nodes, groups, list views) take an
 * explicit identity so their state survives the change. A name and an id built from that name are the same
 * identity: `nkx::id{"log"}` and `"log"` name the same group.
 */

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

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

    /**
     * @brief An explicit identity for things whose labels repeat or change: rows of a table, a toolkit control's
     * `.identity`, a menu item, a tree node, a group, a list view.
     *
     * It is built from either:
     * - an application's key, an integer kept as it is (`nkx::id{row.key}`; 0 is a valid key, for example a table's
     *   first row). Where an identity is reported back (a tree's selection), the value is that key;
     * - a name (`.identity = "ok"`), whose value is the name's hash. It is the same identity as the name itself
     *   where a name is taken.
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

        id(std::nullptr_t) = delete; ///< Deleted: a null pointer is not a name.

        /// True if no identity was given (the default-constructed id).
        [[nodiscard]] constexpr bool empty() const noexcept { return !given; }

        /// True if both are empty, or both are given with the same value (a key equal to a name's hash compares equal
        /// to that name).
        friend constexpr bool operator==(const id&, const id&) noexcept = default;
    };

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
