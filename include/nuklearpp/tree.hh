//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file tree.hh
 * @brief Collapsible sections: nkx::tree, nkx::bool_tree, nkx::tree_element and their scope macros.
 *
 * A tree is a header the user clicks to open or close, followed by indented content that is built only while it is
 * open. Nuklear keeps the open state in the window, keyed by the tree's identity; nkx::tree and nkx::tree_element
 * derive the identity from where they are written in the source (file, line and column) plus an optional
 * tree_options::id, so the usual code needs no names. nkx::bool_tree keeps the open state in a `bool` of yours and
 * needs no identity.
 *
 * @code
 * nkx_tree(ctx, nkx::tree_kind::tab, "Widgets") {
 *     nkx_row(ctx, 25, 1) { nkx::label(ctx, "Inside"); }
 * }
 * nkx_bool_tree(ctx, nkx::tree_kind::node, app.advanced_open, "Advanced") { ... }
 * @endcode
 */

#include <concepts>
#include <cstdint>
#include <cstring>
#include <optional>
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
    /// How a tree's header looks.
    enum class tree_kind {
        tab  = NK_TREE_TAB, ///< A framed header, like a section tab.
        node = NK_TREE_NODE ///< A triangle and a title, for nested items.
    };

    /**
     * @brief An explicit key for a tree's identity, for the constructors that take one instead of the source location.
     *
     * Any stable string works; together with tree_options::id it keys the tree's open state in the window.
     */
    struct tree_site {
        const char* key; ///< The key; a null-terminated string that must be valid during the constructor call.
    };

    /**
     * @brief A tree kind together with the place in the source where it was written.
     *
     * It converts implicitly from nkx::tree_kind at the call, capturing the caller's file, line and column as the
     * tree's identity. This is what lets a tree be declared without the macros:
     * `if (auto t = nkx::tree(ctx, nkx::tree_kind::node, "Assets")) { ... }`.
     */
    struct located_tree_kind {
        tree_kind kind;           ///< How the header looks.
        std::source_location where; ///< Where the tree is written.

        /// Captures `k` and, by default, the location of the call that converts it.
        constexpr located_tree_kind(tree_kind k, // NOLINT(google-explicit-constructor): converts at the call
                                    std::source_location w = std::source_location::current()) noexcept
            : kind(k),
              where(w) {
        }
    };

    namespace detail {
        /// The seed Nuklear's tree functions take, from a tree's identity (an integer as it is, a name's hash folded).
        [[nodiscard]] constexpr int tree_seed(nkx::id ident) noexcept {
            const std::uint64_t v = ident.value;
            const auto as_signed = static_cast<std::int64_t>(v);
            if (as_signed >= INT32_MIN && as_signed <= INT32_MAX) {
                return static_cast<int>(as_signed); // an int key, negative too, as it is
            }
            return static_cast<int>(static_cast<std::uint32_t>(v ^ (v >> 32))); // the high bits folded in
        }
    }

    /// Options of nkx::tree and nkx::tree_element, passed before the kind:
    /// `nkx_tree(ctx, {.open = true, .id = i}, nkx::tree_kind::node, "Item")`.
    struct tree_options {
        bool open = false; ///< The state the first time this tree is seen; afterwards Nuklear remembers it.
        nkx::id id{};      ///< Tells apart trees written at the same place (in a loop): an integer or a name.
    };

    namespace detail {
        /// Checks a tree's preconditions (inside a window or group, not in a layout space): a debug build traps on a
        /// broken one; in a release build the tree doesn't open.
        [[nodiscard]] inline bool check_tree(context_ref ctx) {
            const bool in_panel = current_panel(ctx) != nullptr;
            DEBUG_ENFORCE(in_panel && "nk trees must be used inside a window or group");
            DEBUG_ENFORCE(!in_space(ctx) && "nk trees can't be placed in a layout space (the header is its own row)");
            return in_panel && !in_space(ctx);
        }

        /// Length of a site key, as Nuklear's int.
        [[nodiscard]] inline int site_length(tree_site site) noexcept {
            return static_cast <int>(std::strlen(site.key));
        }

        /// Nuklear's collapse state for an open flag.
        [[nodiscard]] constexpr nk_collapse_states collapse_state(bool open) noexcept {
            return open ? NK_MAXIMIZED : NK_MINIMIZED;
        }

        /// The identity of a tree keyed by its source location: its file is the key; its line, column and id make the
        /// seed.
        struct located_identity {
            tree_site site;
            int seed;
        };

        /// Builds the identity of a tree written at `where`, with the seed of its tree_options::id.
        [[nodiscard]] inline located_identity locate(const std::source_location& where, int id_seed) noexcept {
            // source_location's line and column are std::uint_least32_t: mix in that type
            std::uint_least32_t h = where.line() * 2654435761u;
            h ^= where.column() * 40503u + 0x9E3779B9u + (h << 6) + (h >> 2);
            h ^= static_cast <std::uint_least32_t>(id_seed) + 0x9E3779B9u + (h << 6) + (h >> 2);
            return {tree_site{where.file_name()}, static_cast <int>(h & 0x7FFFFFFFu)};
        }

        /// `options` with its id replaced by `seed`.
        [[nodiscard]] inline tree_options with_seed(tree_options options, int seed) noexcept {
            options.id = seed;
            return options;
        }

        /// A tree header: an optional image (drawn left of the text) and the text.
        struct tree_title {
            std::optional <struct nk_image> image;
            std::string_view text;
        };

        /// Splits a tree's title arguments: an image first is the header's image, the rest is joined as text.
        template<typename... Args>
        [[nodiscard]] tree_title split_tree_title(const Args&... args) {
            constexpr icon_position position = find_icon <Args...>();
            if constexpr (position == icon_position::none) {
                return {std::nullopt, to_text(args...)};
            } else {
                using icon = std::remove_cvref_t <std::tuple_element_t <icon_index <position, sizeof...(Args)>,
                                                                        std::tuple <Args...>>>;
                static_assert(position == icon_position::first && is_image_v <icon>,
                              "nk trees: an image goes before the title; trees take no symbols");
                const auto all = std::forward_as_tuple(args...);
                return {image_ref(std::get <0>(all)).native(),
                        text_slice <1>(all, std::make_index_sequence <sizeof...(Args) - 1>{})};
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
     * Or declared without the macro (the identity is then where the call is written: file, line and column):
     * @code
     * if (auto assets = nkx::tree(ctx, nkx::tree_kind::tab, "Assets")) { ... }
     * @endcode
     *
     * - The open state lives in the window, keyed by the place the tree is written (or an explicit tree_site) and
     *   `options.id`: trees written in a loop, or in a helper function called for several sections, share one state
     *   unless they get different ids. `options.open` is used only the first time a tree is seen.
     * - The tree must be inside a window or group and not in a layout space: a debug build traps otherwise; in a
     *   release build the tree stays closed.
     * - The header is a row of its own (Nuklear starts a new layout row for it): don't put a tree inside
     *   nkx_row, and start rows inside it. The header also resets the minimum row height (nkx_min_row_height).
     * - Content is indented by `style.tab.indent`; nk_tree_pop runs at the end of the scope, only if the tree is
     *   open.
     * - The title is joined as in nkx::label; it is only drawn, so it may change every frame. An image before it
     *   is drawn in the header: `nkx_tree(ctx, nkx::tree_kind::tab, icons->image(), "Assets") { ... }`.
     */
    class [[nodiscard]] tree : public detail::scope_guard <detail::end_rule::if_open, nk_tree_pop> {
        public:
            /**
             * @brief Begins a tree keyed by an explicit site string.
             * @param ctx   The context.
             * @param site  The key of the tree's open state (with an id of 0).
             * @param kind  How the header looks.
             * @param first The first title argument (an image here draws an icon); the title is joined from `first`
             *              and `rest` as in nkx::label.
             * @param rest  The remaining title arguments.
             */
            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, tree_site site, tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, site, kind, tree_options{}, first, rest...) {
            }

            /**
             * @brief As above, with options; they come before the kind, as with every widget.
             * @param ctx     The context.
             * @param site    The key of the tree's open state.
             * @param options The initial state and the id that, with `site`, keys the open state.
             * @param kind    How the header looks.
             * @param title   The title arguments (an image first draws an icon).
             */
            template<typename... Args>
            tree(context_ref ctx, tree_site site, const tree_options& options, tree_kind kind, const Args&... title)
                : tree(ctx, site, kind, options, title...) {
            }

            /**
             * @brief Begins a tree identified by where this call is written (file, line and column).
             *
             * This is the form nkx_tree uses.
             *
             * @param ctx   The context.
             * @param kind  How the header looks; converting it captures the call's source location.
             * @param first The first title argument (an image here draws an icon); the title is joined from `first`
             *              and `rest` as in nkx::label.
             * @param rest  The remaining title arguments.
             */
            template<typename First, typename... Rest>
                requires (!std::same_as <std::remove_cvref_t <First>, tree_options>)
            tree(context_ref ctx, located_tree_kind kind, const First& first, const Rest&... rest)
                : tree(ctx, kind, tree_options{}, first, rest...) {
            }

            /**
             * @brief As above, with options first, as every other widget takes them: `nkx_tree(ctx, {.id = i}, kind,
             * "Item")`.
             * @param ctx     The context.
             * @param options The initial state and the id that tells apart trees written at the same place.
             * @param kind    How the header looks; converting it captures the call's source location.
             * @param title   The title arguments (an image first draws an icon).
             */
            template<typename... Args>
            tree(context_ref ctx, const tree_options& options, located_tree_kind kind, const Args&... title)
                : tree(ctx, kind, options, title...) {
            }

        private:
            // The form the public constructors with a site come to: kind, then options.
            template<typename... Args>
            tree(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, detail::split_tree_title(title...))) {
            }

            /// Keyed by source location: the identity is where the call is written (plus `options.id`).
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
                if (title.image.has_value()) {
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
     * Usually used through nkx_bool_tree. The same placement rules as nkx::tree apply (inside a window or group, a
     * row of its own); when they are broken, a release build leaves the section closed without changing the bool.
     *
     * @code
     * nkx_bool_tree(ctx, nkx::tree_kind::tab, app.settings_open, "Settings") { ... }
     * @endcode
     */
    class [[nodiscard]] bool_tree : public detail::scope_guard <detail::end_rule::if_open, nk_tree_state_pop> {
        public:
            /**
             * @brief Begins the section; it is open (the object tests true) when `open` is true after the header
             * handled this frame's click.
             * @param ctx   The context.
             * @param kind  How the header looks.
             * @param[in,out] open The open state: read to draw the header, written when the header is clicked.
             * @param title The title arguments, joined as in nkx::label (an image first draws an icon).
             */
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
                const bool shown = (title.image.has_value()
                                        ? nk_tree_state_image_push(ctx.native(), type, *title.image, text.c_str(), &state)
                                        : nk_tree_state_push(ctx.native(), type, text.c_str(), &state)) != 0;
                open = state == NK_MAXIMIZED;
                return shown;
            }
    };

    /**
     * @brief A collapsible section whose title is also a selectable: clicking the title flips `selected`.
     *
     * Identity, options and placement rules are as for nkx::tree; clicking the triangle opens or closes the section.
     * Usually used through nkx_tree_element.
     *
     * @code
     * nkx_tree_element(ctx, nkx::tree_kind::node, file.selected, file.name) { ... }
     * @endcode
     */
    class [[nodiscard]] tree_element : public detail::scope_guard <detail::end_rule::if_open, nk_tree_element_pop> {
        public:
            /**
             * @brief Begins a tree element keyed by an explicit site string.
             * @param ctx      The context.
             * @param site     The key of the open state (with an id of 0).
             * @param kind     How the header looks.
             * @param[in,out] selected The title's selection, flipped when the title is clicked.
             * @param title    The title arguments, joined as in nkx::label (an image first draws an icon).
             */
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, site, kind, tree_options{}, selected, title...) {
            }

            /**
             * @brief As above, with options first, as every widget takes them.
             * @param ctx      The context.
             * @param site     The key of the open state.
             * @param options  The initial state and the id that, with `site`, keys the open state.
             * @param kind     How the header looks.
             * @param[in,out] selected The title's selection, flipped when the title is clicked.
             * @param title    The title arguments.
             */
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, const tree_options& options, tree_kind kind, bool& selected,
                         const Args&... title)
                : tree_element(ctx, site, kind, options, selected, title...) {
            }

            /**
             * @brief Begins a tree element identified by where this call is written, with options first.
             *
             * This is the form nkx_tree_element uses when given options.
             *
             * @param ctx      The context.
             * @param options  The initial state and the id that tells apart elements written at the same place.
             * @param kind     How the header looks; converting it captures the call's source location.
             * @param[in,out] selected The title's selection, flipped when the title is clicked.
             * @param title    The title arguments.
             */
            template<typename... Args>
            tree_element(context_ref ctx, const tree_options& options, located_tree_kind kind, bool& selected,
                         const Args&... title)
                : tree_element(ctx, kind, options, selected, title...) {
            }

            /**
             * @brief Begins a tree element identified by where this call is written (file, line and column).
             * @param ctx      The context.
             * @param kind     How the header looks; converting it captures the call's source location.
             * @param[in,out] selected The title's selection, flipped when the title is clicked.
             * @param title    The title arguments, joined as in nkx::label (an image first draws an icon).
             */
            template<typename... Args>
            tree_element(context_ref ctx, located_tree_kind kind, bool& selected, const Args&... title)
                : tree_element(ctx, kind, tree_options{}, selected, title...) {
            }

        private:
            // The form the public constructors with a site come to: kind, then options.
            template<typename... Args>
            tree_element(context_ref ctx, tree_site site, tree_kind kind, const tree_options& options, bool& selected,
                         const Args&... title)
                : scope_guard(ctx, begin_tree(ctx, site, kind, options, selected, detail::split_tree_title(title...))) {
            }

            /// Keyed by source location: the identity is where the call is written (plus `options.id`).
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
                const bool shown = (title.image.has_value()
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
 * @brief A collapsible section, identified by where it is written: its file, line and column, so two on one line are
 * two separate trees. The body runs only while it is open; an `else` after the block doesn't compile.
 *
 * Forms (`kind` = nkx::tree_kind::tab (framed header) or nkx::tree_kind::node (triangle and title)):
 * - `nkx_tree(ctx, kind, title...)`            the title's parts are joined as in nkx::label;
 *                                              an image first shows an icon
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
 * Form: `nkx_bool_tree(ctx, kind, open, title...)`, `kind` = nkx::tree_kind::tab or nkx::tree_kind::node,
 * `open` = bool&, title parts joined as in nkx::label. No identity is needed.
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
 * Forms (`kind` = nkx::tree_kind::tab or nkx::tree_kind::node; `selected` = bool&, flipped by clicking the title):
 * - `nkx_tree_element(ctx, kind, selected, title...)`
 * - `nkx_tree_element(ctx, options, kind, selected, title...)`   nkx::tree_options{.open = true, .id = i}, first
 * @code
 * nkx_tree_element(ctx, nkx::tree_kind::node, app.root_selected, "Root") { ... }
 * @endcode
 * @see nkx::tree_element
 */
#define nkx_tree_element(ctx, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::tree_element, nkx_tree_element_, (ctx), __VA_ARGS__)
