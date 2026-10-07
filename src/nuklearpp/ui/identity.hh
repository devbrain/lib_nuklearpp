#pragma once

/**
 * @file identity.hh
 * @brief Identities (internal): a text's hash and the mix of two identities, the same everywhere in the toolkit
 * (docs/design/toolkit.md §19.2)
 */

#include <nuklearpp/ui/context.hh>

#include <cstdint>
#include <string>
#include <string_view>

namespace nkx::ui::identity {
    /// FNV-1a of `text`
    [[nodiscard]] constexpr std::uint64_t hash(std::string_view text) noexcept {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const char c : text) {
            h ^= static_cast<unsigned char>(c);
            h *= 0x100000001B3ull;
        }
        return h;
    }

    /// A number spread over all bits (splitmix64's finalizer)
    [[nodiscard]] constexpr std::uint64_t scramble(std::uint64_t h) noexcept {
        h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
        h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
        return h ^ (h >> 31);
    }

    /// `b` within `a` (order matters: mix(a, b) != mix(b, a))
    [[nodiscard]] constexpr std::uint64_t mix(std::uint64_t a, std::uint64_t b) noexcept {
        return scramble(a ^ (b + 0x9E3779B97F4A7C15ull + (a << 6) + (a >> 2)));
    }

    /// The key of a widget kind's state kept under `name` (§19.3): kinds never share a key, nor an application's
    /// `ui.state(name)`. Use as `ui.state<T>(id{kept(kind, name)})`
    [[nodiscard]] constexpr std::uint64_t kept(std::string_view kind, std::string_view name) noexcept {
        return mix(hash(kind), hash(name));
    }

    /// A widget kind's state kept under `name` in the window being built (§19.3, §21.2): asked outside any window, it
    /// would be another, empty state, so a debug check catches it
    template<typename T>
    [[nodiscard]] T& kept_state(context& ui, std::string_view kind, std::string_view name) {
        DEBUG_ENFORCE(ui.native()->current != nullptr &&
                      "nkx::ui: a widget's kept state (list_state_of and the like) belongs inside its window");
        return ui.state<T>(id{kept(kind, name)});
    }

    /// The name Nuklear knows a toolkit widget's group or list view by (its scroll position is kept under it): the
    /// kind's kept key within the identity scopes open, so equal names of other kinds or in other scopes are other
    /// groups (§19.4)
    [[nodiscard]] inline std::string nuklear_name(const context& ui, std::string_view kind, std::string_view name) {
        std::uint64_t k = ui.scoped(kept(kind, name));
        std::string out = "##nkx.0000000000000000";
        for (std::size_t i = out.size(); i > out.size() - 16; --i) {
            out[i - 1] = "0123456789abcdef"[k & 0xF];
            k >>= 4;
        }
        return out;
    }

    // The values identities had before this module (FNV-1a's published vectors): ids kept elsewhere stay valid
    static_assert(hash("") == 0xCBF29CE484222325ull);
    static_assert(hash("a") == 0xAF63DC4C8601EC8Cull);
    static_assert(hash("foobar") == 0x85944171F73967E8ull);
}
