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
#include <nuklearpp/id.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /// How a tree's header looks
    enum class tree_kind {
        tab  = NK_TREE_TAB, ///< a framed header, like a section tab
        node = NK_TREE_NODE ///< a triangle and a title, for nested items
    };

    /// Where a tree is written: the nkx_tree / nkx_tree_element macros pass `"file:line"`; any stable string works
    struct tree_site {
        const char* key;
    };

    /**
     * @brief A tree kind that remembers where it was written: what lets `nkx::tree` be declared without the macros,
     * `if (auto t = nkx::tree(ctx, nkx::tree_kind::node, "Assets")) { ... }`. It converts from nkx::tree_kind at the call,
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

    namespace detail {
        /// The seed Nuklear's tree functions take, from a tree's identity (an integer as it is, a name's hash folded)
        [[nodiscard]] constexpr int tree_seed(nkx::id ident) noexcept {
            const std::uint64_t v = ident.value;
            const auto as_signed = static_cast<std::int64_t>(v);
            if (as_signed >= INT32_MIN && as_signed <= INT32_MAX) {
                return static_cast<int>(as_signed); // an int key, negative too, as it is
            }
            return static_cast<int>(static_cast<std::uint32_t>(v ^ (v >> 32))); // the high bits folded in
        }
    }

    /// Options of nkx::tree and nkx::tree_element: `nkx_tree(ctx, {.open = true, .id = i}, nkx::tree_kind::node, "Item")`
    /// (or after the kind)
    struct tree_options {
        bool open = false; ///< the state the first time this tree is seen; afterwards Nuklear remembers it
        nkx::id id{};      ///< tells apart trees written at the same place: an integer or a name (§29.2)
    };

    namespace detail {
        /// A tree's preconditions: a debug build traps on a broken one; a release build's tree doesn't open (§31.15)
        [[nodiscard]] inline bool check_tree(context_ref ctx) {
            const bool in_panel = current_panel(ctx) != nullptr;
            DEBUG_ENFORCE(in_panel && "nk trees must be used inside a window or group");
            DEBUG_ENFORCE(!in_space(ctx) && "nk trees can't be placed in a layout space (the header is its own row)");
            return in_panel && !in_space(ctx);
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
     * Use it through the nkx_tree macro, which keys the open state by where it is written:
     * @code
     * nkx_tree(ctx, nkx::tree_kind::tab, "Widgets") {
     *     nkx_row(ctx, 25, 1) { ... }
     * }
     * for (std::size_t i = 0; i < n; ++i) {
     *     nkx_tree(ctx, {.id = i}, nkx::tree_kind::node, "Item ", i) { ... }   // one state per id
     * }
     * @endcode
     *
     * Or declared, without the macro (the identity is then where the call is written: file, line and column):
     * @code
     * if (auto assets = nkx::tree(ctx, nkx::tree_kind::tab, "Assets")) { ... }
     * @endcode
     *
     * - The open state lives in the window, keyed by the place the tree is written and `options.id`: trees
     *   written in a loop, or in a helper function called for several sections, share one state unless they get
     *   different ids. `options.open` is used only the first time a tree is seen.
     * - The header is a row of its own (Nuklear starts a new layout row for it): don't put a tree inside
     *   nkx_row, and start rows inside it. The header also resets the minimum row height (nkx_min_row_height).
     * - Content is indented by `style.tab.indent`; nk_tree_pop runs only if the tree is open.
     * - The title is joined as in nkx::label; it is only drawn, so it may change every frame. An nk_image before it
     *   is drawn in the header: `nkx_tree(ctx, nkx::tree_kind::tab, icons->image(), "Assets") { ... }`.
     */
    class [[nodiscard]] tree : public detail::scope_guard <detail::end_rule::if_open, nk_tree_pop> {
        public:
            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, tree_site site, tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, site, kind, tree_options{}, first, rest...) {
            }

            /// With options: they come first, as every widget's (the macro's form of it, §25.10, §29.8)
            template<typename... Args>
            tree(context_ref ctx, tree_site site, const tree_options& options, tree_kind kind, const Args&... title)
                : tree(ctx, site, kind, options, title...) {
            }

            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, located_tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, kind, tree_options{}, first, rest...) {
            }

            /// The options first, as every other widget takes them: `nkx_tree(ctx, {.id = i}, kind, "Item")` (§25.10)
            template<typename... Args>
            tree(context_ref ctx, const tree_options& options, located_tree_kind kind, const Args&... title)
                : tree(ctx, kind, options, title...) {
            }

        private:
            // (the order the forms above come to: kind, then options)
            template<typename... Args>
            tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, detail::split_tree_title(title...))) {
            }

            /// Declared without the macro: the identity is where this call is written (plus `options.id`)
            template<typename... Args>
            tree(context_ref ctx, located_tree_kind kind, const tree_options& options, const Args&... title)
                : tree(ctx, detail::locate(kind.where, detail::tree_seed(options.id)), kind.kind, options, title...) {
            }

            template<typename... Args>
            tree(context_ref ctx, detail::located_identity id, tree_kind kind, const tree_options& options,
                 const Args&... title)
                : tree(ctx, id.site, kind, detail::with_seed(options, id.seed), title...) {
            }

            static bool begin_tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options,
                                   detail::tree_title title) {
                if (!detail::check_tree(ctx)) {
                    return false;
                }
                const auto text = detail::to_null_terminated(title.text);
                const auto type = static_cast <nk_tree_type>(kind);
                const nk_collapse_states initial = detail::collapse_state(options.open);
                if (title.image != nullptr) {
                    return nk_tree_image_push_hashed(ctx.native(), type, *title.image, text.c_str(), initial, site.key,
                                                     detail::site_length(site), detail::tree_seed(options.id)) != 0;
                }
                return nk_tree_push_hashed(ctx.native(), type, text.c_str(), initial, site.key,
                                           detail::site_length(site), detail::tree_seed(options.id)) != 0;
            }
    };

    /**
     * @brief A collapsible section whose open state is your `bool`: clicking the header flips it, and setting it
     * opens or closes the section. No identity is needed.
     *
     * @code
     * nkx_bool_tree(ctx, nkx::tree_kind::tab, app.settings_open, "Settings") { ... }
     * @endcode
     */
    class [[nodiscard]] bool_tree : public detail::scope_guard <detail::end_rule::if_open, nk_tree_state_pop> {
        public:
            template<typename... Args>
            bool_tree(context_ref ctx, tree_kind kind, bool& open, const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, kind, open, detail::split_tree_title(title...))) {
            }

        private:
            static bool begin_tree(context_ref ctx, tree_kind kind, bool& open, detail::tree_title title) {
                if (!detail::check_tree(ctx)) {
                    return false;
                }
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
     * Identity and options as nkx::tree.
     *
     * @code
     * nkx_tree_element(ctx, nkx::tree_kind::node, file.selected, file.name) { ... }
     * @endcode
     */
    class [[nodiscard]] tree_element : public detail::scope_guard <detail::end_rule::if_open, nk_tree_element_pop> {
        public:
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, site, kind, tree_options{}, selected, title...) {
            }

            /// The options first, as nkx_tree takes them (the macro's form of it, §25.10)
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, const tree_options& options, tree_kind kind, bool& selected,
                         const Args&... title)
                : tree_element(ctx, site, kind, options, selected, title...) {
            }

            /// The options first, declared without the macro
            template<typename... Args>
            tree_element(context_ref ctx, const tree_options& options, located_tree_kind kind, bool& selected,
                         const Args&... title)
                : tree_element(ctx, kind, options, selected, title...) {
            }

            template<typename... Args>
            tree_element(context_ref ctx, located_tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, kind, tree_options{}, selected, title...) {
            }

        private:
            // (the order the forms above come to: kind, then options)
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, bool& selected,
                         const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, selected, detail::split_tree_title(title...))) {
            }

            /// Declared without the macro: the identity is where this call is written (plus `options.id`)
            template<typename... Args>
            tree_element(context_ref ctx, located_tree_kind kind, const tree_options& options, bool& selected,
                         const Args&... title)
                : tree_element(ctx, detail::locate(kind.where, detail::tree_seed(options.id)), kind.kind, options, selected,
                               title...) {
            }

            template<typename... Args>
            tree_element(context_ref ctx, detail::located_identity id, tree_kind kind, const tree_options& options,
                         bool& selected, const Args&... title)
                : tree_element(ctx, id.site, kind, detail::with_seed(options, id.seed), selected, title...) {
            }

            static bool begin_tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options,
                                   bool& selected, detail::tree_title title) {
                if (!detail::check_tree(ctx)) {
                    return false;
                }
                const auto text = detail::to_null_terminated(title.text);
                const auto type = static_cast <nk_tree_type>(kind);
                const nk_collapse_states initial = detail::collapse_state(options.open);
                nk_bool is_selected = selected ? nk_true : nk_false;
                const bool shown = (title.image != nullptr
                                        ? nk_tree_element_image_push_hashed(ctx.native(), type, *title.image, text.c_str(),
                                                                            initial, &is_selected, site.key,
                                                                            detail::site_length(site), detail::tree_seed(options.id))
                                        : nk_tree_element_push_hashed(ctx.native(), type, text.c_str(), initial,
                                                                      &is_selected, site.key, detail::site_length(site),
                                                                      detail::tree_seed(options.id))) != 0;
                selected = is_selected != 0;
                return shown;
            }
    };
}

/**
 * @brief A collapsible section, identified by where it is written (its file, line and column: two on one line are
 * two, §31.14). The body runs only while it is open; an `else` after the block doesn't compile.
 *
 * Forms (`kind` = nkx::tree_kind::tab (framed header) or nkx::tree_kind::node (triangle and title)):
 * - `nkx_tree(ctx, kind, title...)`            the title's parts are joined as in nkx::label;
 *                                              an image (nk_image) first shows an icon
 * - `nkx_tree(ctx, options, kind, title...)`   nkx::tree_options{.open = true, .id = i}, first (as every widget's)
 *
 * Trees in a loop (written once) need `{.id = i}` to tell them apart. `.open` is the state the first time.
 * @code
 * nkx_tree(ctx, nkx::tree_kind::tab, "Settings") { ... }
 * for (int i = 0; i < n; ++i) { nkx_tree(ctx, {.id = i}, nkx::tree_kind::node, "Item ", i) { ... } }
 * @endcode
 * @see nkx::tree, nkx_bool_tree (open state in your bool)
 */
#define nkx_tree(ctx, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::tree, nkx_tree_, (ctx), __VA_ARGS__)

/**
 * @brief A collapsible section whose open state is your bool: clicking the header flips it, setting it opens or
 * closes the section. The body runs only while it is open.
 *
 * Form: `nkx_bool_tree(ctx, kind, open, title...)`, `kind` = nkx::tree_kind::tab or ::node, `open` = bool&,
 * title parts joined as in nkx::label. No identity is needed.
 * @code
 * nkx_bool_tree(ctx, nkx::tree_kind::tab, app.settings_open, "Settings") { ... }
 * @endcode
 * @see nkx::bool_tree
 */
#define nkx_bool_tree(...) \
    NKX_SCOPE_IF_OPEN(::nkx::bool_tree, nkx_bool_tree_, __VA_ARGS__)

/**
 * @brief A collapsible section with a selectable title, identified by where it is written (as nkx_tree). The body
 * runs only while it is open; an `else` after the block doesn't compile.
 *
 * Forms (`kind` = nkx::tree_kind::tab or ::node; `selected` = bool&, flipped by clicking the title):
 * - `nkx_tree_element(ctx, kind, selected, title...)`
 * - `nkx_tree_element(ctx, options, kind, selected, title...)`   nkx::tree_options{.open = true, .id = i}, first
 * @code
 * nkx_tree_element(ctx, nkx::tree_kind::node, app.root_selected, "Root") { ... }
 * @endcode
 * @see nkx::tree_element
 */
#define nkx_tree_element(ctx, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::tree_element, nkx_tree_element_, (ctx), __VA_ARGS__)
