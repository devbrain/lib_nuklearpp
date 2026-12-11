#pragma once

/**
 * @file context.hh
 * @brief nkx::ui::context: the toolkit's context, its frame, its state store, and the scopes around it.
 *
 * The toolkit keeps state that belongs to no single widget (the open menu, the modal stack, the popup layer, the
 * keyboard focus, the framed windows) and state that belongs to a widget but would burden the application (a list's
 * selection, a tab bar's current tab, a file selector's directory). Both live in one nkx::ui::context per
 * nk_context, passed explicitly to every toolkit function. It converts to nkx::context_ref, so every core function
 * and macro takes it too.
 *
 * Each frame is bracketed by nkx_ui_frame (begin_frame() after nk_input_end, end_frame() before rendering): the
 * frame's start runs the trackers on last frame's layout and takes the input that belongs to the toolkit (a press
 * that closes a menu, presses outside a modal); its end raises the windows kept on top, the modals and the popups,
 * and draws the toolkit's popups.
 *
 * Widget state is kept per Nuklear window under a name (context::state()), dropped when Nuklear frees the window;
 * frame-lifetime state is dropped at the first frame it isn't used; pinned state (context::keep()) lives until
 * context::forget().
 */

#include <nuklearpp/context.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/ui/theme.hh>

#include <nuklearpp/id.hh>
#include <nuklearpp_ui_export.h>

#include <failsafe/enforce.hh>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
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
    struct internal_access;

    /**
     * @brief The toolkit text field with the keyboard (context::text_focus()): where an input method's window goes,
     * and which keys the field takes.
     */
    struct text_focus {
        /// The insertion point, Nuklear's line caret (inside the text Nuklear highlights the next glyph; with a
        /// selection it draws none), as much of it as the field shows, in the context's coordinates: map it as the
        /// host maps the context to the window (its scale, a logical presentation) before giving it as the
        /// text-input area. None while the caret is scrolled or clipped out of view.
        std::optional<nkx::rect> caret{};
        /// The field's flags: which keys it takes besides text and the editing keys (edit_flags::clipboard: Ctrl+C,
        /// X and V; edit_flags::allow_tab: Tab).
        nkx::flags<nkx::edit_flags> flags{};
    };
    struct tree_row_view;

    /// Internal: the containers being built, innermost; their parts find them here. Not for applications.
    struct building_scopes {
        splitter* split{nullptr};          ///< The splitter being built.
        status_bar* status{nullptr};       ///< The status bar being built.
        toolbar* tools{nullptr};           ///< The toolbar being built.
        list* rows{nullptr};               ///< The list being built.
        tree_view* tree{nullptr};          ///< The tree view being built.
        property_grid* grid{nullptr};      ///< The property grid being built.
        mdi_area* mdi{nullptr};            ///< The MDI area being built.
        /// The MDI child window being built: the keyboard's (logical) window there, where Nuklear's is its top-level
        /// window; 0 outside a child.
        nk_hash child_window{0};
        /// A child_scope's area state (a widget focused in the scope activates its child); null outside one.
        mdi_state* scoped_state{nullptr};
        std::uint64_t scoped_child{0};     ///< A child_scope's child, with `scoped_state`.
        /// The framed window being built: its menu bar row (window_options::menu_bar), if it has one.
        nkx::optional<nkx::rect> frame_menu_bar{};
        std::string frame_menu_group;      ///< The group of `frame_menu_bar`'s titles.
        /// The framed window being built: its name, whole (Nuklear keeps its first NK_WINDOW_MAX_NAME - 1 bytes).
        std::string frame_name;
    };

    /**
     * @brief The keys the toolkit understands (Nuklear's own key list has no Alt, Space, letters or function keys).
     *
     * The backend or the application reports them with context::key_event(). Besides the named keys: `none` (no
     * key); `escape` through `del`, `insert`, the arrows, Home, End, Page Up and Page Down, F1 to F12, and the
     * modifier keys `shift`, `ctrl` and `alt` themselves.
     */
    enum class key : std::uint8_t {
        none, escape, tab, enter, space, backspace, del, insert,
        up, down, left, right, home, end, page_up, page_down,
        f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12,
        shift, ctrl, alt,
        character, ///< A letter, digit or symbol: the character given with it (letters upper-cased by the toolkit).
        menu,      ///< The toolkit's own: Alt pressed and released alone, or F10 (opens the menu bar).
    };

    /// The modifier keys held with a key.
    struct modifiers {
        bool shift{false}; ///< Shift is held.
        bool ctrl{false};  ///< Ctrl is held.
        bool alt{false};   ///< Alt is held.
        /// Compares every modifier.
        friend bool operator==(const modifiers&, const modifiers&) = default;
    };

    /**
     * @brief How long a widget's state is kept (context::state()).
     *
     * Counting unused frames would be wrong for most state: an inactive tab's page, a collapsed section or a
     * minimized window's body isn't built for as long as the user likes, and its state must survive that.
     */
    enum class lifetime : std::uint8_t {
        /// As long as the Nuklear window it was created in: dropped at the frame's start once Nuklear has freed the
        /// window (one not begun for a frame). A hidden tab's or a collapsed section's state stays.
        window,
        /// Dropped at the end of the first frame it isn't used in: per-row state of long, changing lists.
        frame,
    };

    /**
     * @brief The toolkit's context: one per nk_context, as long-lived as it. Toolkit functions take it as
     * `nkx::ui::context&`; it converts to context_ref, so every core function and macro takes it too.
     *
     * It is neither copyable nor movable, and not a context_ref: a function asking for a toolkit context can't be
     * given a plain one by mistake. Nuklear's user data stays the application's.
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
            /**
             * @brief Makes the toolkit's context for a Nuklear context.
             * @param ctx The Nuklear context; it must outlive this object.
             */
            explicit context(context_ref ctx);
            /// Destroys the context and every state it keeps.
            ~context();

            context(const context&) = delete;
            context& operator=(const context&) = delete;
            context(context&&) = delete;
            context& operator=(context&&) = delete;

            /// Returns the core wrapper's reference to the Nuklear context.
            [[nodiscard]] context_ref ref() const noexcept { return m_ctx; }
            /// Returns the Nuklear context.
            [[nodiscard]] nk_context* native() const noexcept { return m_ctx.native(); }
            /// Converts to the core wrapper's reference, so core functions and macros take the toolkit's context.
            operator context_ref() const noexcept { return m_ctx; } // NOLINT(google-explicit-constructor): by design
            /// Reaches Nuklear's fields, as through the nk_context pointer (`ui->style`).
            [[nodiscard]] nk_context* operator->() const noexcept { return m_ctx.native(); }

            // ------------------------------------------------------------------------------------------- frames

            /**
             * @brief Starts a frame: call it after nk_input_end and before the first window (nkx_ui_frame does).
             *
             * Drops the state of windows Nuklear has freed, runs the keyboard, menus and window frames on this
             * frame's input against last frame's layout, and takes the input that belongs to the toolkit (a press
             * that closes a menu, presses outside the top modal) from Nuklear's input.
             *
             * @pre No frame is begun and no window is being built (debug checks).
             */
            void begin_frame();
            /**
             * @brief Ends a frame: call it after the last window and before rendering (nkx_ui_frame does).
             *
             * Raises the windows kept on top, then the modals, then the application's popups; draws the move
             * outline and the toolkit's popups (menus, drop-down lists); drops frame-lifetime state not used this
             * frame.
             *
             * @pre A frame is begun, no window is being built, and every theme override and identity scope is
             * closed (debug checks).
             */
            void end_frame();
            /// Whether a frame is begun and not yet ended.
            [[nodiscard]] bool in_frame() const noexcept { return m_in_frame; }
            /// Returns how many frames have been begun so far.
            [[nodiscard]] std::uint64_t frame_number() const noexcept { return m_frame; }

            // -------------------------------------------------------------------------------------------- state

            /**
             * @brief The state of type `T` named `ident` in the current window, value-initialized when new.
             *
             * The current window is the Nuklear window being built (inside a Nuklear popup, the window the popup
             * belongs to; an application popup's block is a window of its own). Outside any window the state belongs
             * to no window and isn't swept. The name is taken within the identity scopes open (nkx_ui_id_scope).
             *
             * @tparam T The state's type (default-constructible).
             * @param ident A name, or an application's key (nkx::id).
             * @param life How long it is kept.
             * @return The state; the reference stays valid while the entry lives.
             * @pre The same identity isn't used with another type: a debug check fails, and in release builds the
             * entry is replaced by a new `T`.
             */
            template<typename T>
            [[nodiscard]] T& state(id ident, lifetime life = lifetime::window) {
                return slot<T>(current_window(), scoped(ident.value), life);
            }

            /**
             * @brief A key made within the identity scopes open (nkx_ui_id_scope). Focus identities and kept
             * state's names go through it.
             * @param key The key.
             * @return `key` mixed with the innermost open scope; `key` itself outside any scope.
             */
            [[nodiscard]] std::uint64_t scoped(std::uint64_t key) const noexcept;
            /**
             * @brief nkx_ui_id_scope's work: identities made until the matching pop_id_scope() are within `part`
             * too (nested in the scopes already open).
             * @param part The scope's key.
             */
            void push_id_scope(std::uint64_t part);
            /**
             * @brief Opens a scope that is `scope` itself, not nested in the scopes open; popped by pop_id_scope().
             *
             * An MDI child's scope is made this way from its area's identity (which already has the window and the
             * scopes the area was built in), so its body and a child_scope agree wherever they are.
             *
             * @param scope The scope's whole key.
             */
            void push_whole_id_scope(std::uint64_t scope);
            /// Closes the innermost identity scope; popping more than was pushed fails a debug check (else nothing).
            void pop_id_scope() noexcept;

            /**
             * @brief Pinned state: kept, whatever window asks, until forget(); for what outlives a window (a file
             * selector's last directory, a dialog's last values).
             *
             * Its name isn't taken within the identity scopes: it is context-wide.
             *
             * @tparam T The state's type (default-constructible).
             * @param name The state's name.
             * @return The state, value-initialized when new; the reference stays valid until forget(name).
             * @pre As for state(): one type per name.
             */
            template<typename T>
            [[nodiscard]] T& keep(id name) {
                return slot<T>(pinned_window, name.value, lifetime::window);
            }

            /// Drops pinned state `name` (made by keep()); nothing if there is none.
            void forget(id name);

            /// Returns how many states are kept, all lifetimes together (for tests and diagnostics).
            [[nodiscard]] std::size_t state_count() const noexcept { return m_states.size(); }

            // -------------------------------------------------------------------------------------------- theme

            /// Sets the application's theme overrides, replacing earlier ones (the scopes' overrides stay on top).
            void set_theme_overrides(const theme& overrides);
            /// Returns the overrides in effect: the application's, merged with those of any open nkx_ui_theme_override.
            [[nodiscard]] const theme& theme_overrides() const noexcept;
            /// Returns the theme resolved against the current Nuklear style: what the default painters draw with.
            [[nodiscard]] resolved_theme current_theme() const;

            /// nkx_ui_theme_override's work: `over` merged on top of the overrides in effect until pop_theme().
            void push_theme(const theme& over);
            /// Closes the innermost theme override; popping more than was pushed fails a debug check (else nothing).
            void pop_theme();

            // ----------------------------------------------------------------------------------------- viewport

            /**
             * @brief Sets the screen area (UI units): popups and menus are kept inside it, and framed windows keep
             * their caption reachable in it. The work area defaults to it.
             *
             * Unset, it is effectively unlimited: popups aren't moved to fit.
             *
             * @param r The viewport (screen coordinates).
             */
            void set_viewport(nkx::rect r) noexcept { m_viewport = r; }
            /// Returns the viewport (set_viewport()).
            [[nodiscard]] nkx::rect viewport() const noexcept { return m_viewport; }
            /**
             * @brief Sets the part of the viewport windows live in (the desktop less a taskbar).
             *
             * It is what a maximized window fills (unless it has its own window_options::maximize_area), where
             * next_cascade_position() starts, where desktop icons go (their slots, and where one can be moved), and
             * where modals are centered.
             *
             * @param r The work area (screen coordinates); empty: the viewport.
             */
            void set_work_area(nkx::optional<nkx::rect> r) noexcept { m_work_area = r; }
            /// Returns the work area: the one set, else the viewport.
            [[nodiscard]] nkx::rect work_area() const noexcept { return m_work_area ? *m_work_area : viewport(); }

            // ------------------------------------------------------------------------------------------ painters

            /**
             * @brief Sets the menu painter. A look (Windows 3.1, Windows 95, a game's) sets all the painters
             * together.
             * @param painter The painter, or null for the default; the context keeps the pointer, so the painter must
             * outlive its use.
             */
            void set_menu_painter(const menu_painter* painter) noexcept { m_menu_painter = painter; }
            /// Returns the menu painter in effect: the one set, else the default.
            [[nodiscard]] const menu_painter& current_menu_painter() const noexcept;

            /// Sets the message box painter (null: the default); it must outlive its use.
            void set_message_box_painter(const message_box_painter* painter) noexcept { m_message_box_painter = painter; }
            /// Returns the message box painter in effect: the one set, else the default.
            [[nodiscard]] const message_box_painter& current_message_box_painter() const noexcept;

            /// Sets the focusable controls' painter (null: the default); it must outlive its use.
            void set_control_painter(const control_painter* painter) noexcept { m_control_painter = painter; }
            /// Returns the controls' painter in effect: the one set, else the default.
            [[nodiscard]] const control_painter& current_control_painter() const noexcept;

            /// Sets the framed windows' painter (null: the default); it must outlive its use.
            void set_window_painter(const window_painter* painter) noexcept { m_window_painter = painter; }
            /// Returns the window painter in effect: the one set, else default_window_painter().
            [[nodiscard]] const window_painter& current_window_painter() const noexcept;

            /// Sets the containers' and lists' painter (null: the default); it must outlive its use.
            void set_widget_painter(const widget_painter* painter) noexcept { m_widget_painter = painter; }
            /// Returns the widget painter in effect: the one set, else the default.
            [[nodiscard]] const widget_painter& current_widget_painter() const noexcept;

            /// Sets the scroll bars' painter (null: the default); it must outlive its use.
            void set_scrollbar_painter(const scrollbar_painter* painter) noexcept { m_scrollbar_painter = painter; }
            /// Returns the scroll bar painter in effect: the one set, else the default.
            [[nodiscard]] const scrollbar_painter& current_scrollbar_painter() const noexcept;


            // ---------------------------------------------------------------------------------------------- keys

            /**
             * @brief Reports an Escape press and release, from the backend or the application (Nuklear has no Escape
             * key).
             *
             * The next frame closes the innermost thing open: a menu, else the last application popup, else the top
             * modal when it is closable (a dialog takes Escape as its cancel button, a message box as Cancel, else
             * No, else a lone OK). With nothing open, Escape stays an ordinary key the application can take.
             */
            void key_escape() noexcept;

            /**
             * @brief Reports a key going down or up, from the backend or the application. Used from the next frame on.
             *
             * Modifier keys are reported too (key::shift, key::ctrl, key::alt).
             *
             * @param k The key.
             * @param down True for a press, false for a release.
             * @param mods The modifier keys held with it.
             * @param ch For key::character: the character as the keyboard layout gives it (a letter of any script, a
             * digit, a symbol); the toolkit upper-cases letters. 0 otherwise.
             * @param latin On a layout of another script, the Latin letter of the same key: shortcuts such as Ctrl+O
             * match it too; mnemonics match `ch` only. 0 when there is none.
             */
            void key_event(key k, bool down, modifiers mods = {}, char32_t ch = 0, char32_t latin = 0);
            /**
             * @brief Reports a key combination pressed and let go, for scripted input and tests:
             * `ui.key_event("Ctrl+S")`, or an nkx::ui::keys parsed at run time.
             * @param combination The key, its modifiers and its character.
             */
            void key_event(const nkx::ui::keys& combination);

            /// Whether something Escape would close is open: an application that quits on Escape asks first.
            [[nodiscard]] bool wants_escape() const noexcept;

            /**
             * @brief The toolkit text field with the keyboard (an edit(), an edit_combo's field), as the frame being
             * built, or the frame last built, left it: its caret, where an input method's candidate window goes (a
             * backend's text-input area), and its flags, which say what keys it takes.
             *
             * Set as the field is built, also for a field in its window's open core popup; the next begin_frame()
             * clears it. A read-only field takes no text: it reports none, and so does a disabled one, which Nuklear
             * makes read-only. Number property rows (property_row's
             * numbers) take digits typed, not composed text: they report none. Core fields (nkx::edit) report their
             * caret in their own result (nkx::edit_result::caret).
             *
             * @return The field; none when no toolkit text field takes text from the keyboard.
             */
            [[nodiscard]] std::optional<nkx::ui::text_focus> text_focus() const noexcept;

        private:
            friend struct internal_access; // the toolkit's sources reach its parts (internals.hh)

            // Its parts (internal: the containers being built, the keyboard, the framed windows' tracker, the popup
            // layer)
            [[nodiscard]] building_scopes& building() noexcept { return m_building; }
            [[nodiscard]] const building_scopes& building() const noexcept { return m_building; }
            [[nodiscard]] keyboard& keys() noexcept { return *m_keys; }
            [[nodiscard]] const keyboard& keys() const noexcept { return *m_keys; }
            [[nodiscard]] window_tracker& windows() noexcept { return *m_windows; }
            [[nodiscard]] const window_tracker& windows() const noexcept { return *m_windows; }
            [[nodiscard]] popup_layer& layer() noexcept { return *m_layer; }
            [[nodiscard]] const popup_layer& layer() const noexcept { return *m_layer; }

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
            nkx::optional<nkx::rect> m_work_area{};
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

    /// nkx_ui_frame's scope: context::begin_frame() when made, context::end_frame() when destroyed.
    class [[nodiscard]] frame_scope {
        public:
            /// Begins the frame; `ui` must outlive the scope.
            explicit frame_scope(context& ui)
                : m_ui(ui) {
                m_ui.begin_frame();
            }
            /// Ends the frame.
            ~frame_scope() { m_ui.end_frame(); }
            frame_scope(const frame_scope&) = delete;
            frame_scope& operator=(const frame_scope&) = delete;

        private:
            context& m_ui;
    };

    /**
     * @brief nkx_ui_id_scope's scope: identities made inside it are within `part` too, so equal labels or names in
     * two scopes are two things.
     *
     * Scoped: focus identities, kept state's names (a list's, a tree's, a splitter's, a context menu's), and the
     * Nuklear groups behind lists, trees, panes and grids. Scopes nest. Application-wide names aren't scoped:
     * windows', popups', modals' and menu titles', and pinned state (context::keep()). Identities are made where
     * they are used, so a scoped control's focus or state is reached from inside the same scope only.
     */
    class [[nodiscard]] id_scope {
        public:
            /**
             * @brief Opens the scope.
             * @param ui The toolkit context; it must outlive the scope.
             * @param part The scope's name, or an application's key (nkx::id).
             */
            id_scope(context& ui, id part)
                : m_ui(ui) {
                m_ui.push_id_scope(part.value);
            }
            /// Closes the scope.
            ~id_scope() { m_ui.pop_id_scope(); }
            id_scope(const id_scope&) = delete;
            id_scope& operator=(const id_scope&) = delete;

        private:
            context& m_ui;
    };

    /// nkx_ui_theme_override's scope: theme overrides on top of those in effect, while it lives.
    class [[nodiscard]] theme_override {
        public:
            /**
             * @brief Opens the scope.
             * @param ui The toolkit context; it must outlive the scope.
             * @param over The overrides, merged on top of those in effect (copied).
             */
            theme_override(context& ui, const theme& over)
                : m_ui(ui) {
                m_ui.push_theme(over);
            }
            /// Closes the scope: the overrides before it are in effect again.
            ~theme_override() { m_ui.pop_theme(); }
            theme_override(const theme_override&) = delete;
            theme_override& operator=(const theme_override&) = delete;

        private:
            context& m_ui;
    };
}

/**
 * @brief One toolkit frame: `ui.begin_frame()` at the start, `ui.end_frame()` at the end. Put it around all of a
 * frame's windows, after nk_input_end and before rendering. Its body always runs.
 *
 * @code
 * nk_input_end(ctx);
 * nkx_ui_frame(ui) {
 *     nkx_ui_window(ui, "Editor", editor, {.sizable = true}) { ... }
 *     nkx_ui_dialog(ui, "Properties", properties_open) { ... }
 * }
 * render(ctx);
 * @endcode
 */
#define nkx_ui_frame(toolkit) \
    NKX_SCOPE_ALWAYS(::nkx::ui::frame_scope, nkx_ui_frame_, toolkit)

/**
 * @brief Toolkit theme overrides for the scope, merged on top of those in effect. Its body always runs; scopes nest,
 * and each must be closed before the frame ends.
 *
 * @code
 * nkx_ui_theme_override(ui, {.menu_highlight = nkx::color::rgb(0, 0, 128)}) { ... }
 * @endcode
 */
#define nkx_ui_theme_override(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::theme_override, nkx_ui_theme_override_, toolkit, __VA_ARGS__)

/**
 * @brief An identity scope: equal labels and names inside two scopes are two things (focus, kept state, the
 * Nuklear groups behind lists, trees, panes and grids). Its body always runs; scopes nest.
 *
 * Identities are made where they are used: reach a scoped control's focus or state from inside the same scope (a
 * toolbar outside it reading `list_state_of(ui, "files")` gets another, empty state). See nkx::ui::id_scope.
 *
 * @code
 * nkx_ui_id_scope(ui, "font") { nkx::ui::checkbox(ui, "&Bold", font_bold); }
 * nkx_ui_id_scope(ui, "title") { nkx::ui::checkbox(ui, "&Bold", title_bold); } // another "&Bold"
 * nkx_ui_id_scope(ui, nkx::id{row.key}) { ... }
 * @endcode
 */
#define nkx_ui_id_scope(toolkit, ...) \
    NKX_SCOPE_ALWAYS(::nkx::ui::id_scope, nkx_ui_id_scope_, toolkit, __VA_ARGS__)
