//
// Created by igor on 04/10/2026.
//

#pragma once

#include <concepts>
#include <cstdint>
#include <cstring>
#include <source_location>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nk {
    /// How a tree's header looks
    enum class tree_kind {
        tab  = NK_TREE_TAB, ///< a framed header, like a section tab
        node = NK_TREE_NODE ///< a triangle and a title, for nested items
    };

    /// Where a tree is written: the nk_tree / nk_tree_element macros pass `"file:line"`; any stable string works
    struct tree_site {
        const char* key;
    };

    /**
     * @brief A tree kind that remembers where it was written: what lets `nk::tree` be declared without the macros,
     * `if (auto t = nk::tree(ctx, nk::tree_kind::node, "Assets")) { ... }`. It converts from nk::tree_kind at the call,
     * capturing the caller's file, line and column as the tree's identity.
     */
    struct located_tree_kind {
        tree_kind kind;
        std::source_location where;

        constexpr located_tree_kind(tree_kind k, // NOLINT(google-explicit-constructor): converts at the call
                                    std::source_location w = std::source_location::current()) noexcept
            : kind(k),
              where(w) {
        }
    };

    /// Tells apart trees written at the same place (in a loop, or several on one line); any integer type
    class tree_id {
        public:
            constexpr tree_id() noexcept = default;

            template<std::integral T>
                requires (!std::same_as <T, bool>)
            constexpr tree_id(T value) noexcept // NOLINT(google-explicit-constructor): `.id = i`
                : m_seed(to_seed(value)) {
            }

            [[nodiscard]] constexpr int seed() const noexcept { return m_seed; }

        private:
            template<typename T>
            [[nodiscard]] static constexpr int to_seed(T value) noexcept {
                if constexpr (std::same_as <T, int>) {
                    return value;
                } else if constexpr (sizeof(T) > sizeof(int)) {
                    return static_cast <int>(value ^ (value >> 32)); // fold the high bits into the seed
                } else {
                    return static_cast <int>(value);
                }
            }

            int m_seed{0};
    };

    /// Options of nk::tree and nk::tree_element: `nk_tree(ctx, nk::tree_kind::node, {.open = true, .id = i}, "Item")`
    struct tree_options {
        bool open = false; ///< the state the first time this tree is seen; afterwards Nuklear remembers it
        tree_id id{};      ///< tells apart trees written at the same place
    };

    namespace detail {
        inline void check_tree(context_ref ctx) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk trees must be used inside a window or group");
            DEBUG_ENFORCE(!in_space(ctx) && "nk trees can't be placed in a layout space (the header is its own row)");
        }

        [[nodiscard]] inline int site_length(tree_site site) noexcept {
            return static_cast <int>(std::strlen(site.key));
        }

        [[nodiscard]] constexpr nk_collapse_states collapse_state(bool open) noexcept {
            return open ? NK_MAXIMIZED : NK_MINIMIZED;
        }

        /// The identity of a declared tree: its file is the key; its line, column and id make the seed
        struct located_identity {
            tree_site site;
            int seed;
        };

        [[nodiscard]] inline located_identity locate(const std::source_location& where, int id_seed) noexcept {
            // source_location's line and column are std::uint_least32_t: mix in that type
            std::uint_least32_t h = where.line() * 2654435761u;
            h ^= where.column() * 40503u + 0x9E3779B9u + (h << 6) + (h >> 2);
            h ^= static_cast <std::uint_least32_t>(id_seed) + 0x9E3779B9u + (h << 6) + (h >> 2);
            return {tree_site{where.file_name()}, static_cast <int>(h & 0x7FFFFFFFu)};
        }

        [[nodiscard]] inline tree_options with_seed(tree_options options, int seed) noexcept {
            options.id = seed;
            return options;
        }

        /// A tree header: an optional image (drawn left of the text) and the text
        struct tree_title {
            const struct nk_image* image;
            std::string_view text;
        };

        /// Splits a tree's title arguments: an nk_image first is the header's image, the rest is joined as text
        template<typename... Args>
        [[nodiscard]] tree_title split_tree_title(const Args&... args) {
            constexpr icon_position position = find_icon <Args...>();
            if constexpr (position == icon_position::none) {
                return {nullptr, to_text(args...)};
            } else {
                using icon = std::remove_cvref_t <std::tuple_element_t <icon_index <position, sizeof...(Args)>,
                                                                        std::tuple <Args...>>>;
                static_assert(position == icon_position::first && std::same_as <icon, struct nk_image>,
                              "nk trees: an image goes before the title; trees take no symbols");
                const auto all = std::forward_as_tuple(args...);
                return {&std::get <0>(all), text_slice <1>(all, std::make_index_sequence <sizeof...(Args) - 1>{})};
            }
        }
    }

    /**
     * @brief A collapsible section: a header the user clicks to open or close it, and indented content.
     *
     * Use it through the nk_tree macro, which keys the open state by the source line:
     * @code
     * nk_tree(ctx, nk::tree_kind::tab, "Widgets") {
     *     nk_row(ctx, 25, 1) { ... }
     * }
     * for (std::size_t i = 0; i < n; ++i) {
     *     nk_tree(ctx, nk::tree_kind::node, {.id = i}, "Item ", i) { ... }   // one state per id
     * }
     * @endcode
     *
     * Or declared, without the macro (the identity is then where the call is written: file, line and column):
     * @code
     * if (auto assets = nk::tree(ctx, nk::tree_kind::tab, "Assets")) { ... }
     * @endcode
     *
     * - The open state lives in the window, keyed by the place the tree is written and `options.id`: trees
     *   written in a loop, or in a helper function called for several sections, share one state unless they get
     *   different ids. `options.open` is used only the first time a tree is seen.
     * - The header is a row of its own (Nuklear starts a new layout row for it): don't put a tree inside
     *   nk_row, and start rows inside it. The header also resets the minimum row height (nk_min_row_height).
     * - Content is indented by `style.tab.indent`; nk_tree_pop runs only if the tree is open.
     * - The title is joined as in nk::label; it is only drawn, so it may change every frame. An nk_image before it
     *   is drawn in the header: `nk_tree(ctx, nk::tree_kind::tab, icons->image(), "Assets") { ... }`.
     */
    class [[nodiscard]] tree : public detail::scope_guard <detail::end_rule::if_open, nk_tree_pop> {
        public:
            template<typename... Args>
            tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, detail::split_tree_title(title...))) {
            }

            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, tree_site site, tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, site, kind, tree_options{}, first, rest...) {
            }

            /// Declared without the macro: the identity is where this call is written (plus `options.id`)
            template<typename... Args>
            tree(context_ref ctx, located_tree_kind kind, const tree_options& options, const Args&... title)
                : tree(ctx, detail::locate(kind.where, options.id.seed()), kind.kind, options, title...) {
            }

            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, located_tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, kind, tree_options{}, first, rest...) {
            }

        private:
            template<typename... Args>
            tree(context_ref ctx, detail::located_identity id, tree_kind kind, const tree_options& options,
                 const Args&... title)
                : tree(ctx, id.site, kind, detail::with_seed(options, id.seed), title...) {
            }

            static bool begin_tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options,
                                   detail::tree_title title) {
                detail::check_tree(ctx);
                const auto text = detail::to_null_terminated(title.text);
                const auto type = static_cast <nk_tree_type>(kind);
                const nk_collapse_states initial = detail::collapse_state(options.open);
                if (title.image != nullptr) {
                    return nk_tree_image_push_hashed(ctx.native(), type, *title.image, text.c_str(), initial, site.key,
                                                     detail::site_length(site), options.id.seed()) != 0;
                }
                return nk_tree_push_hashed(ctx.native(), type, text.c_str(), initial, site.key,
                                           detail::site_length(site), options.id.seed()) != 0;
            }
    };

    /**
     * @brief A collapsible section whose open state is your `bool`: clicking the header flips it, and setting it
     * opens or closes the section. No identity is needed.
     *
     * @code
     * nk_tree_state(ctx, nk::tree_kind::tab, app.settings_open, "Settings") { ... }
     * @endcode
     */
    class [[nodiscard]] tree_state : public detail::scope_guard <detail::end_rule::if_open, nk_tree_state_pop> {
        public:
            template<typename... Args>
            tree_state(context_ref ctx, tree_kind kind, bool& open, const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, kind, open, detail::split_tree_title(title...))) {
            }

        private:
            static bool begin_tree(context_ref ctx, tree_kind kind, bool& open, detail::tree_title title) {
                detail::check_tree(ctx);
                const auto text = detail::to_null_terminated(title.text);
                const auto type = static_cast <nk_tree_type>(kind);
                nk_collapse_states state = detail::collapse_state(open);
                const bool shown = (title.image != nullptr
                                        ? nk_tree_state_image_push(ctx.native(), type, *title.image, text.c_str(), &state)
                                        : nk_tree_state_push(ctx.native(), type, text.c_str(), &state)) != 0;
                open = state == NK_MAXIMIZED;
                return shown;
            }
    };

    /**
     * @brief A collapsible section whose title is also a selectable: clicking the title flips `selected`.
     * Identity and options as nk::tree.
     *
     * @code
     * nk_tree_element(ctx, nk::tree_kind::node, file.selected, file.name) { ... }
     * @endcode
     */
    class [[nodiscard]] tree_element : public detail::scope_guard <detail::end_rule::if_open, nk_tree_element_pop> {
        public:
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, bool& selected,
                         const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, selected, detail::split_tree_title(title...))) {
            }

            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, site, kind, tree_options{}, selected, title...) {
            }

            /// Declared without the macro: the identity is where this call is written (plus `options.id`)
            template<typename... Args>
            tree_element(context_ref ctx, located_tree_kind kind, const tree_options& options, bool& selected,
                         const Args&... title)
                : tree_element(ctx, detail::locate(kind.where, options.id.seed()), kind.kind, options, selected,
                               title...) {
            }

            template<typename... Args>
            tree_element(context_ref ctx, located_tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, kind, tree_options{}, selected, title...) {
            }

        private:
            template<typename... Args>
            tree_element(context_ref ctx, detail::located_identity id, tree_kind kind, const tree_options& options,
                         bool& selected, const Args&... title)
                : tree_element(ctx, id.site, kind, detail::with_seed(options, id.seed), selected, title...) {
            }

            static bool begin_tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options,
                                   bool& selected, detail::tree_title title) {
                detail::check_tree(ctx);
                const auto text = detail::to_null_terminated(title.text);
                const auto type = static_cast <nk_tree_type>(kind);
                const nk_collapse_states initial = detail::collapse_state(options.open);
                nk_bool is_selected = selected ? nk_true : nk_false;
                const bool shown = (title.image != nullptr
                                        ? nk_tree_element_image_push_hashed(ctx.native(), type, *title.image, text.c_str(),
                                                                            initial, &is_selected, site.key,
                                                                            detail::site_length(site), options.id.seed())
                                        : nk_tree_element_push_hashed(ctx.native(), type, text.c_str(), initial,
                                                                      &is_selected, site.key, detail::site_length(site),
                                                                      options.id.seed())) != 0;
                selected = is_selected != 0;
                return shown;
            }
    };
}

#define NUKLEARPP_STRINGIFY_IMPL(x) #x
#define NUKLEARPP_STRINGIFY(x) NUKLEARPP_STRINGIFY_IMPL(x)

/// The source location as a tree identity: `"file:line"`
#define NUKLEARPP_TREE_SITE ::nk::tree_site{__FILE__ ":" NUKLEARPP_STRINGIFY(__LINE__)}

/**
 * @brief `nk_tree(ctx, kind, [options,] title...) { content }`: a collapsible section keyed by this source line
 * (see nk::tree). The content runs only while it is open; an `else` after the block is a compile error.
 * Two nk_tree on the same source line need different `.id`s (they share the line's identity).
 */
#define nk_tree(ctx, ...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::tree, nk_tree_, (ctx), NUKLEARPP_TREE_SITE, __VA_ARGS__)

/**
 * @brief `nk_tree_state(ctx, kind, open, title...) { content }`: a collapsible section whose state is your bool
 * (see nk::tree_state).
 */
#define nk_tree_state(...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::tree_state, nk_tree_state_, __VA_ARGS__)

/**
 * @brief `nk_tree_element(ctx, kind, [options,] selected, title...) { content }`: a collapsible section with a
 * selectable title, keyed by this source line (see nk::tree_element).
 */
#define nk_tree_element(ctx, ...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::tree_element, nk_tree_element_, (ctx), NUKLEARPP_TREE_SITE, __VA_ARGS__)
