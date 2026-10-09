#pragma once

/**
 * @file id.hh
 * @brief An identity: an application's key or a name, the same type in core and the toolkit
 * (docs/design/toolkit.md §25.7, §29.2)
 */

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nkx {
    namespace detail {
        /// A name's identity: FNV-1a over its bytes (identities are built on it)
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
     * An explicit identity, where labels repeat or change (rows of a table, a control's `.identity`, a menu item, a
     * tree node, a core tree or menu): an integer of the application's (`nkx::id{row.key}`, kept as it is: a tree's
     * selection is it; 0 too) or a name (`.identity = "ok"`: the same as the name would be where a name is taken; a
     * menu item's never equals a label, whatever it is). In the toolkit, within
     * the identity scopes open, as names are (nkx_ui_id_scope). Empty (default): none (docs/design/toolkit.md §25.7,
     * §28.13, §29.2)
     */
    struct id {
        std::uint64_t value{0};
        bool given{false}; ///< built from a key or a name (a key may be 0: a table's first row)

        constexpr id() noexcept = default;

        /// An application's key: an integer, not a character or bool (`'a'` would be 97, not the name "a")
        template<std::integral I>
            requires (!std::same_as<I, bool> && !std::same_as<I, char> && !std::same_as<I, wchar_t> &&
                      !std::same_as<I, char8_t> && !std::same_as<I, char16_t> && !std::same_as<I, char32_t>)
        constexpr id(I key) noexcept // NOLINT(google-explicit-constructor)
            : value(static_cast<std::uint64_t>(key)),
              given(true) {
        }

        /// A name: the same identity as the name gives where a name is taken
        template<typename S>
            requires std::convertible_to<const S&, std::string_view> && (!std::integral<S>) &&
                     (!std::same_as<S, std::nullptr_t>)
        constexpr id(const S& name) noexcept // NOLINT(google-explicit-constructor)
            : value(detail::name_hash(std::string_view(name))),
              given(true) {
        }

        id(std::nullptr_t) = delete; ///< not a name

        [[nodiscard]] constexpr bool empty() const noexcept { return !given; }

        friend constexpr bool operator==(const id&, const id&) noexcept = default;
    };

    namespace detail {
        /// An identity as a string, for Nuklear's functions that identify by a string (a menu, a group): "##" and
        /// its 16 hex digits (shown nowhere)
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
