#pragma once

/**
 * @file context.hh
 * @brief nkx::ui::context: the toolkit's context, its frame and its state store (docs/design/toolkit.md §3, §4)
 */

#include <nuklearpp/context.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp_ui_export.h>

#include <failsafe/enforce.hh>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <vector>

namespace nkx::ui {
    class keys;
    class menu_painter;
    class message_box_painter;
    class widget_painter;
    class scrollbar_painter;
    class control_painter;
    class window_painter;
    class window_tracker;
    class popup_layer;
    class keyboard;
    class splitter;
    class status_bar;
    class toolbar;
    class list;
    class tree_view;
    class property_grid;
    class mdi_area;
    class mdi_state;
    struct tree_row_view;

    /// The containers being built, innermost (internal: their parts find them here)
    struct building_scopes {
        splitter* split{nullptr};
        status_bar* status{nullptr};
        toolbar* tools{nullptr};
        list* rows{nullptr};
        tree_view* tree{nullptr};
        property_grid* grid{nullptr};
        mdi_area* mdi{nullptr};
        /// The child window being built (an MDI area's, docs/design/toolkit.md §27.4): the keyboard's window
        /// there, where Nuklear's is its top-level window; 0 outside one
        nk_hash child_window{0};
        /// A child_scope's: the state and the child it is for (a widget focused in it activates the child, §27.5)
        mdi_state* scoped_state{nullptr};
        std::uint64_t scoped_child{0};
    };

    /// The keys the toolkit understands (Nuklear's own key list has no Alt, Space, letters or function keys)
    enum class key : std::uint8_t {
        none, escape, tab, enter, space, backspace, del, insert,
        up, down, left, right, home, end, page_up, page_down,
        f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12,
        shift, ctrl, alt,
        character, ///< a letter, digit or symbol: the char given with it (letters upper case)
        menu,      ///< the toolkit's own: Alt pressed and released alone, or F10 (opens the menu bar)
    };

    struct modifiers {
        bool shift{false};
        bool ctrl{false};
        bool alt{false};
        friend bool operator==(const modifiers&, const modifiers&) = default;
    };

    /// How long a widget's state is kept (docs/design/toolkit.md §4.3)
    enum class lifetime : std::uint8_t {
        window, ///< as long as the window it was created in (a hidden tab's or a collapsed section's state stays)
        frame,  ///< dropped at the first frame it isn't used (per-row state of long, changing lists)
    };

    namespace detail {
        /// A name's identity: FNV-1a over its bytes (the toolkit's identities are built on it)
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
     * tree node): an integer of the application's (`nkx::ui::id{row.key}`, kept as it is: a tree's selection is it)
     * or a name (`.identity = "ok"`: the same as the name would be). Within the identity scopes open, as names are
     * (nkx_ui_id_scope). 0: none (docs/design/toolkit.md §25.7)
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

    /**
     * @brief The toolkit's context: one per nk_context, as long-lived as it. Toolkit functions take it as
     * `nkx::ui::context&`; it converts to context_ref, so every core function and macro takes it too.
     *
     * @code
     * nkx::ui::context ui(ctx);
     * // every frame, after nk_input_end and before rendering:
     * nkx_ui_frame(ui) {
     *     nkx_window(ui, "Editor", bounds, flags) {
     *         auto& tab = ui.state<int>("tab");   // kept while the window lives
     *     }
     * }
     * @endcode
     */
    class NKX_UI_EXPORT context {
        public:
            explicit context(context_ref ctx);
            ~context();

            context(const context&) = delete;
            context& operator=(const context&) = delete;
            context(context&&) = delete;
            context& operator=(context&&) = delete;

            [[nodiscard]] context_ref ref() const noexcept { return m_ctx; }
            [[nodiscard]] nk_context* native() const noexcept { return m_ctx.native(); }
            operator context_ref() const noexcept { return m_ctx; } // NOLINT(google-explicit-constructor): by design
            /// Nuklear's fields, as through the pointer
            [[nodiscard]] nk_context* operator->() const noexcept { return m_ctx.native(); }

            // ------------------------------------------------------------------------------------------- frames

            /// Starts a frame: after nk_input_end, before the first window (see nkx_ui_frame)
            void begin_frame();
            /// Ends a frame: after the last window, before rendering
            void end_frame();
            [[nodiscard]] bool in_frame() const noexcept { return m_in_frame; }
            /// Frames begun so far
            [[nodiscard]] std::uint64_t frame_number() const noexcept { return m_frame; }

            // -------------------------------------------------------------------------------------------- state

            /**
             * The state `T` named `ident` (a name, or an application's key: nkx::ui::id) in the current window
             * (value-initialized when new). Kept for `life`; the reference stays valid while the entry lives. The same
             * identity with another type is a mistake (asserted in debug builds; the entry is replaced otherwise).
             */
            template<typename T>
            [[nodiscard]] T& state(id ident, lifetime life = lifetime::window) {
                return slot<T>(current_window(), scoped(ident.value), life);
            }

            /// `key` within the identity scopes open (nkx_ui_id_scope: docs/design/toolkit.md §19.4); itself outside
            /// any. Focus identities and kept state's names go through it
            [[nodiscard]] std::uint64_t scoped(std::uint64_t key) const noexcept;
            /// nkx_ui_id_scope's work: identities made until the matching pop are within `part` too
            void push_id_scope(std::uint64_t part);
            /// A scope that is `scope` itself, not within the open ones (an MDI child's, made from its area's identity,
            /// which has them: its body and child_scope agree wherever they are: §28.19); popped by pop_id_scope
            void push_whole_id_scope(std::uint64_t scope);
            void pop_id_scope() noexcept;

            /// Pinned state: kept, whatever window asks, until forget(name); for what outlives a window (a file
            /// selector's last directory, a dialog's last values)
            template<typename T>
            [[nodiscard]] T& keep(std::string_view name) {
                return slot<T>(pinned_window, hash(name), lifetime::window);
            }

            /// Drops pinned state
            void forget(std::string_view name);

            /// How many states are kept (for tests and diagnostics)
            [[nodiscard]] std::size_t state_count() const noexcept { return m_states.size(); }

            // -------------------------------------------------------------------------------------------- theme

            /// The application's theme overrides (replacing earlier ones)
            void set_theme_overrides(const theme& overrides);
            /// The overrides in effect: the application's, then any nkx_ui_theme_override scopes
            [[nodiscard]] const theme& theme_overrides() const noexcept;
            /// The theme resolved against the current style: what the default painter draws with
            [[nodiscard]] resolved_theme current_theme() const;

            /// nkx_ui_theme_override's work: `over` on top of the current overrides until pop_theme
            void push_theme(const theme& over);
            void pop_theme();

            // ----------------------------------------------------------------------------------------- viewport

            /// The screen area popups stay in (UI units); unset, they aren't moved
            void set_viewport(nkx::rect r) noexcept { m_viewport = r; }
            [[nodiscard]] nkx::rect viewport() const noexcept { return m_viewport; }

            // ------------------------------------------------------------------------------------------ painters

            /// The menu painter (null: the default); an engine sets the painters (docs/design/toolkit.md §6.3). Each
            /// must outlive its use
            void set_menu_painter(const menu_painter* painter) noexcept { m_menu_painter = painter; }
            [[nodiscard]] const menu_painter& current_menu_painter() const noexcept;

            /// The message box painter (null: the default)
            void set_message_box_painter(const message_box_painter* painter) noexcept { m_message_box_painter = painter; }
            [[nodiscard]] const message_box_painter& current_message_box_painter() const noexcept;

            /// The focusable controls' painter (null: the default)
            void set_control_painter(const control_painter* painter) noexcept { m_control_painter = painter; }
            [[nodiscard]] const control_painter& current_control_painter() const noexcept;

            /// The framed windows' painter (null: the default)
            void set_window_painter(const window_painter* painter) noexcept { m_window_painter = painter; }
            [[nodiscard]] const window_painter& current_window_painter() const noexcept;

            /// The containers' and lists' painter (null: the default)
            void set_widget_painter(const widget_painter* painter) noexcept { m_widget_painter = painter; }
            [[nodiscard]] const widget_painter& current_widget_painter() const noexcept;

            /// The scroll bars' painter (null: the default)
            void set_scrollbar_painter(const scrollbar_painter* painter) noexcept { m_scrollbar_painter = painter; }
            [[nodiscard]] const scrollbar_painter& current_scrollbar_painter() const noexcept;

            /// The containers being built (internal)
            [[nodiscard]] building_scopes& building() noexcept { return m_building; }
            [[nodiscard]] const building_scopes& building() const noexcept { return m_building; }

            // ---------------------------------------------------------------------------------------------- keys

            /**
             * An Escape press, from the backend or the application (Nuklear has no Escape key). The next frame
             * closes the innermost thing open: a menu, else the last application popup, else the top modal (a
             * dialog takes it as its cancel button).
             */
            void key_escape() noexcept;

            /**
             * A key going down or up, from the backend or the application; `ch` is key::character's character as the
             * keyboard layout gives it (a letter of any script, a digit, a symbol; the toolkit upper-cases letters).
             * `latin`: on a layout of another script, the Latin letter of the same key (shortcuts such as Ctrl+O
             * match it too; mnemonics match `ch` only). Modifier keys are reported too (key::shift, ...), and `mods`
             * is the state with the key. Used from the next frame on.
             */
            void key_event(key k, bool down, modifiers mods = {}, char32_t ch = 0, char32_t latin = 0);
            /// A key combination pressed and let go (`ui.key_event("Ctrl+S")`, or a nkx::ui::keys parsed at run time):
            /// scripted input and tests (§26.4)
            void key_event(const nkx::ui::keys& combination);

            /// The keyboard (internal: the toolkit's widgets use it)
            [[nodiscard]] keyboard& keys() noexcept { return *m_keys; }
            [[nodiscard]] const keyboard& keys() const noexcept { return *m_keys; }
            /// Something Escape would close is open (an application that quits on Escape asks first)
            [[nodiscard]] bool wants_escape() const noexcept;

            /// The framed windows' tracker (internal)
            [[nodiscard]] window_tracker& windows() noexcept { return *m_windows; }
            [[nodiscard]] const window_tracker& windows() const noexcept { return *m_windows; }

            /// The popup layer (internal: the toolkit's widgets use it)
            [[nodiscard]] popup_layer& layer() noexcept { return *m_layer; }
            [[nodiscard]] const popup_layer& layer() const noexcept { return *m_layer; }

        private:
            /// Pinned entries' window: no Nuklear window hashes to it in practice, and the sweep skips it
            static constexpr nk_hash pinned_window = 0xFFFFFFFFu;
            /// State created outside any window
            static constexpr nk_hash no_window = 0;

            struct holder_base {
                virtual ~holder_base() = default;
            };
            template<typename T>
            struct holder final : holder_base {
                T value{};
            };

            struct state_key {
                nk_hash window;
                std::uint64_t name;
                friend bool operator==(const state_key&, const state_key&) = default;
            };
            struct key_hash {
                std::size_t operator()(const state_key& k) const noexcept {
                    return static_cast<std::size_t>(k.name ^ (static_cast<std::uint64_t>(k.window) * 0x9E3779B97F4A7C15ull));
                }
            };
            struct entry {
                std::unique_ptr<holder_base> value;
                std::type_index type{typeid(void)};
                lifetime life{lifetime::window};
                std::uint64_t used{0}; ///< the frame it was last asked for
            };

            [[nodiscard]] static std::uint64_t hash(std::string_view name) noexcept;
            friend class id_scope;
            /// The window state is created in: the current window, or the window a popup belongs to
            [[nodiscard]] nk_hash current_window() const noexcept;
            entry& find_or_add(nk_hash window, std::uint64_t name, lifetime life);

            template<typename T>
            T& slot(nk_hash window, std::uint64_t name, lifetime life) {
                entry& e = find_or_add(window, name, life);
                const std::type_index type(typeid(T));
                if (!e.value || e.type != type) {
                    DEBUG_ENFORCE((!e.value || e.type == type) && "nkx::ui::context::state: a name reused with another type");
                    e.value = std::make_unique<holder<T>>();
                    e.type = type;
                }
                return static_cast<holder<T>&>(*e.value).value;
            }

            /// Drops the state of windows Nuklear has freed
            void sweep_windows();
            /// Drops frame-lifetime state not used this frame
            void sweep_frame();

            context_ref m_ctx;
            std::uint64_t m_frame{0};
            bool m_in_frame{false};
            std::unordered_map<state_key, entry, key_hash> m_states;
            std::vector<theme> m_themes; ///< [0]: the application's; then one per open override scope
            struct nk_rect m_viewport{0, 0, 1.0e6f, 1.0e6f};
            const menu_painter* m_menu_painter{nullptr};
            const message_box_painter* m_message_box_painter{nullptr};
            const widget_painter* m_widget_painter{nullptr};
            const scrollbar_painter* m_scrollbar_painter{nullptr};
            const control_painter* m_control_painter{nullptr};
            const window_painter* m_window_painter{nullptr};
            building_scopes m_building;
            std::vector<std::uint64_t> m_id_scopes; ///< the identity scopes open: each the mix of all up to it
            std::unique_ptr<popup_layer> m_layer;
            std::unique_ptr<keyboard> m_keys;
            std::unique_ptr<window_tracker> m_windows;
    };

    /// nkx_ui_frame's scope: begin_frame now, end_frame at the scope's end
    class [[nodiscard]] frame_scope {
        public:
            explicit frame_scope(context& ui)
                : m_ui(ui) {
                m_ui.begin_frame();
            }
            ~frame_scope() { m_ui.end_frame(); }
            frame_scope(const frame_scope&) = delete;
            frame_scope& operator=(const frame_scope&) = delete;

        private:
            context& m_ui;
    };

    /**
     * nkx_ui_id_scope's scope: identities made inside it (focus identities, kept state's names: a list's, a tree's, a
     * splitter's…, a context menu's) are within `part` too, so equal labels or names in two scopes are two things.
     * Scopes nest. Names that are application-wide aren't scoped: windows', popups', modals' and menu titles'.
     */
    class [[nodiscard]] id_scope {
        public:
            /// `part`: a name, or an application's key (nkx::ui::id)
            id_scope(context& ui, id part)
                : m_ui(ui) {
                m_ui.push_id_scope(part.value);
            }
            ~id_scope() { m_ui.pop_id_scope(); }
            id_scope(const id_scope&) = delete;
            id_scope& operator=(const id_scope&) = delete;

        private:
            context& m_ui;
    };

    /// nkx_ui_theme_override's scope
    class [[nodiscard]] theme_override {
        public:
            theme_override(context& ui, const theme& over)
                : m_ui(ui) {
                m_ui.push_theme(over);
            }
            ~theme_override() { m_ui.pop_theme(); }
            theme_override(const theme_override&) = delete;
            theme_override& operator=(const theme_override&) = delete;

        private:
            context& m_ui;
    };
}

/**
 * @brief One toolkit frame: `ui.begin_frame()` at the start, `ui.end_frame()` at the end. Put it around all of a
 * frame's windows, after nk_input_end and before rendering.
 *
 * Form: `nkx_ui_frame(ui) { ...windows... }`
 */
#define nkx_ui_frame(toolkit) \
    NKX_SCOPE_ALWAYS(::nkx::ui::frame_scope, nkx_ui_frame_, toolkit)

/**
 * @brief Toolkit theme overrides for the scope, on top of those in effect (docs/design/toolkit.md §6.2).
 *
 * Form: `nkx_ui_theme_override(ui, {.menu_highlight = nk_rgb(0, 0, 128)}) { ... }`
 */
#define nkx_ui_theme_override(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::theme_override, nkx_ui_theme_override_, toolkit, __VA_ARGS__)

/**
 * @brief An identity scope: equal labels and names inside two scopes are two things (focus, kept state, the
 * Nuklear groups behind lists, trees, panes and grids). Identities are made where they are used: reach a scoped
 * control's focus or state from inside the same scope (docs/design/toolkit.md §19.4).
 *
 * Form: `nkx_ui_id_scope(ui, "font") { nkx::ui::checkbox(ui, "&Bold", bold); }` (or an `nkx::ui::id`)
 */
#define nkx_ui_id_scope(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::id_scope, nkx_ui_id_scope_, toolkit, __VA_ARGS__)
