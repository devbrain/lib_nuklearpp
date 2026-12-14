#pragma once

/**
 * @file keyboard.hh
 * @brief The toolkit's keyboard: keys, the focus and Tab order, focusable controls, mnemonics, shortcuts and the
 * control painter.
 *
 * Nuklear's own key list has no Alt, Space, letters or function keys, so the backend (or the application) also
 * reports every key to the toolkit with `ui.key_event(...)` (examples::app does it for SDL). Presses are queued and
 * handed out during the next frame; whoever takes a press first uses it up.
 *
 * **Focus.** The focused widget is an identity: its window and the widget's ID. Focusable widgets register while
 * they are built (focusable(), or the toolkit's controls), so Tab order is build order. At the frame's start, Tab
 * and Shift+Tab move the focus along the previous frame's order within the window that has the keyboard: the top
 * modal if one is open, else the active window. A click focuses the control it hits; each window remembers its
 * focus; a modal takes the focus when it opens (where it was last, else its first Tab stop). A core widget that takes
 * the keys in a window (a click on a core text field or property, the application's edit_options::focus) takes the
 * focus from the window's controls: none has it while the core widget has the keys, not even when the window gets
 * the keyboard back (activated again, a modal or a popup over it closed, shown again; once the core widget has let
 * them go, the control it had before comes back), until a click, Tab, a mnemonic or set_focus() focuses one, which
 * takes the keys back (a property typed into ends, its text committed). set_focus() while another window has the
 * keyboard does so once this one has it, unless a core widget took the window's keys since. While the core widget
 * has the keys, its typed keys are its own: take_key(), take_char() and next_key() leave them alone, and a modal's
 * plain letters are no mnemonics (nor those typed as a click goes on: it may give the keys to a core widget). A
 * multi-line core field with the keys (nkx::edit, a text_editor field) uses Enter, as the toolkit's own does: Enter
 * presses no default button and answers no dialog. A field placed with Nuklear's own calls can't tell it: Enter
 * presses the default button too.
 *
 * **Mnemonics.** An `&` in a label marks its mnemonic letter (`&&` is a literal `&`). Alt+letter presses the control
 * whose label marks that letter (a label's letter focuses the next Tab stop after it). In a modal a plain letter
 * works too, unless a text field has the focus. Letters of any script compare upper-cased by upper_case().
 *
 * **Keys for the application.** take_key() takes a shortcut, take_char() a typed character, next_key() the presses
 * one by one. While a modal is open, a window under it takes no keys; keys taken at the frame's top level (outside
 * every window) are application-wide.
 *
 * **Controls.** Core widgets know nothing of the toolkit, so this header has focusable versions of the dialog
 * controls: button(), checkbox(), radio(), edit(), label(), combo_box() and edit_combo(). Each takes a row cell, as
 * core's widgets do.
 *
 * @code
 * constexpr nkx::ui::keys save_keys = "Ctrl+S";
 * nkx_window(ui, "Editor", bounds, flags) {
 *     nkx::ui::label(ui, "&Name:");
 *     nkx::ui::edit(ui, "name", app.name);
 *     if (nkx::ui::button(ui, "&Save") || nkx::ui::take_key(ui, save_keys)) save();
 * }
 * @endcode
 */

#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/widget.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>

#include <nuklearpp_ui_export.h>

#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace nkx::ui {
    // ===========================================================================================================
    // Focus
    // ===========================================================================================================

    /// What a focusable widget's mnemonic letter does when it is pressed.
    enum class mnemonic_action : std::uint8_t {
        none,       ///< Nothing.
        press,      ///< Activates the widget (a button, a check box, a radio button) and focuses it.
        focus,      ///< Focuses the widget (a text field, a list).
        focus_next, ///< Focuses the next Tab stop after it in the window (a label: `&Name:` before its field).
    };

    /// How a widget registered with focusable() takes part in the keyboard.
    struct focus_options {
        char32_t mnemonic{0};                     ///< The mnemonic letter (upper case, any script); 0: none.
        mnemonic_action action{mnemonic_action::none}; ///< What the mnemonic letter does.
        /// The widget takes typed text (a text field): while it has the focus, plain letters type instead of acting
        /// as mnemonics in a modal, and take_key(), take_char() and next_key() leave the keys it edits with alone.
        bool takes_text{false};
        bool tab_stop{true};                      ///< False: Tab and Shift+Tab pass it by.
        bool push_button{false};                  ///< A push button: while it has the focus, it is the default button.
        /// A left click on the widget focuses it. False for labels, and for buttons that must leave the focus where
        /// it is (a toolbar-like button). Independent of `tab_stop`.
        bool focus_on_click{true};
        /// The widget uses Enter itself while it has the focus (a multi-line text field: a new line), so Enter
        /// doesn't press the window's default button or answer a dialog.
        bool takes_enter{false};
    };

    /// What focusable() reports for the current frame.
    struct focus_result {
        /// The widget has the keyboard's focus (false while its window's own Nuklear popup is open, or when the
        /// widget is disabled).
        bool focused{false};
        bool gained{false};          ///< It has the focus this frame and didn't have it when the frame began.
        /// Its mnemonic was pressed this frame (only for mnemonic_action::press; the widget then acts as if clicked).
        bool mnemonic{false};
    };

    /**
     * @brief Registers a custom widget as focusable, in Tab order, and tells whether it has the focus.
     *
     * Call it every frame while building the widget, inside its window. A left click inside `bounds` (by the
     * toolkit's hit test: the visible part of the window, nothing above it) focuses the widget unless
     * `options.focus_on_click` is false. Inside a disabled scope the widget still registers, in order, but takes no
     * Tab stop, mnemonic or click, and reports no focus.
     *
     * @param ui The toolkit context.
     * @param ident The widget's identity: a name or a key, unique among the focus targets of its window within the
     *              identity scopes open (nkx_ui_id_scope). Two registrations of one identity in one window in a frame
     *              are a mistake, trapped in debug builds.
     * @param bounds Where the widget is, in screen coordinates.
     * @param options How the widget takes part (mnemonic, Tab stop, click focus).
     * @return Whether the widget has the focus, gained it this frame, or had its mnemonic pressed.
     */
    NKX_UI_EXPORT focus_result focusable(context& ui, id ident, nkx::rect bounds, const focus_options& options = {});

    /**
     * @brief Gives a control of the window being built the focus, from the next frame on.
     *
     * The window also gets the keyboard and is activated, as after a click on the control, so Tab moves on within
     * it. While a modal or an application popup has the keyboard, a control of another window only becomes the
     * focus its window returns to.
     *
     * @param ui The toolkit context.
     * @param ident The control's identity as it was given: a control's default identity is its label as written,
     *              `&` marks included (`set_focus(ui, "&OK")`); with `.identity = row` it is that key
     *              (`set_focus(ui, row)`).
     * @pre Called inside a window (debug builds trap; release builds do nothing).
     */
    NKX_UI_EXPORT void set_focus(context& ui, id ident);

    /// Returns the letter an `&` marks in `text` (UTF-8), upper case, or 0 when there is none (`&&` marks nothing).
    [[nodiscard]] NKX_UI_EXPORT char32_t mnemonic_of(std::string_view text) noexcept;

    /// Returns a letter's upper case as keys and mnemonics compare them: Latin (Basic, Latin-1, Extended-A), Greek
    /// and Cyrillic letters are converted, without a locale; other characters are returned as they are.
    [[nodiscard]] NKX_UI_EXPORT char32_t upper_case(char32_t c) noexcept;

    /// Returns `text` with its `&` marks removed (`&&` becomes one `&`).
    [[nodiscard]] NKX_UI_EXPORT std::string without_mnemonic(std::string_view text);

    // ===========================================================================================================
    // Keys
    // ===========================================================================================================

    namespace detail {
        /// A character as an unsigned byte.
        template<typename C>
        [[nodiscard]] constexpr unsigned char byte_of(C c) noexcept {
            return static_cast<unsigned char>(c);
        }

        /// An ASCII letter in lower case; other bytes as they are.
        [[nodiscard]] constexpr unsigned char ascii_lower(unsigned char c) noexcept {
            return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
        }

        /// True when `a` (UTF-8 in any character type) is the ASCII word `b`, in any case.
        template<typename C>
        [[nodiscard]] constexpr bool same_word(std::basic_string_view<C> a, std::string_view b) noexcept {
            if (a.size() != b.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (ascii_lower(byte_of(a[i])) != ascii_lower(byte_of(b[i]))) {
                    return false;
                }
            }
            return true;
        }

        /// The code point of `s` when it is exactly one well-formed UTF-8 character (no overlong form, no surrogate,
        /// at most U+10FFFF), else 0.
        template<typename C>
        [[nodiscard]] constexpr char32_t one_character(std::basic_string_view<C> s) noexcept {
            if (s.empty()) {
                return 0;
            }
            const auto b = [&](std::size_t i) { return static_cast<char32_t>(byte_of(s[i])); };
            const char32_t lead = b(0);
            const std::size_t n = lead < 0x80 ? 1 : lead >= 0xC2 && lead <= 0xDF ? 2 : lead >= 0xE0 && lead <= 0xEF ? 3
                                : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
            if (n == 0 || s.size() != n) {
                return 0;
            }
            char32_t c = n == 1 ? lead : lead & (0xFFu >> (n + 1));
            for (std::size_t i = 1; i < n; ++i) {
                if ((b(i) & 0xC0) != 0x80) {
                    return 0;
                }
                c = (c << 6) | (b(i) & 0x3F);
            }
            const char32_t least = n == 2 ? 0x80 : n == 3 ? 0x800 : n == 4 ? 0x10000 : 0;
            if (c < least || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
                return 0;
            }
            return c;
        }

        /// A key combination parsed from text; `ok` is false when the text isn't one.
        struct parsed_keys {
            key k{key::none};
            modifiers mods{};
            char32_t ch{0};
            bool ok{false};
        };

        /// Parses "Ctrl+Shift+Z": modifiers (each at most once), then exactly one key; names in any case.
        template<typename C>
        [[nodiscard]] constexpr parsed_keys parse_keys(std::basic_string_view<C> text) noexcept {
            struct named {
                std::string_view name;
                key k;
            };
            constexpr named names[] = {
                {"enter", key::enter}, {"return", key::enter}, {"esc", key::escape}, {"escape", key::escape},
                {"tab", key::tab}, {"space", key::space}, {" ", key::space}, {"del", key::del},
                {"delete", key::del}, {"ins", key::insert}, {"insert", key::insert}, {"backspace", key::backspace},
                {"up", key::up}, {"down", key::down}, {"left", key::left}, {"right", key::right},
                {"home", key::home}, {"end", key::end}, {"pgup", key::page_up}, {"pageup", key::page_up},
                {"pgdn", key::page_down}, {"pagedown", key::page_down}};
            parsed_keys out;
            while (!text.empty()) {
                const std::size_t plus = text.find(C('+'), 1); // ("+" alone is the plus key)
                const std::basic_string_view<C> part = text.substr(0, plus);
                text = plus == std::basic_string_view<C>::npos ? std::basic_string_view<C>{} : text.substr(plus + 1);
                if (plus != std::basic_string_view<C>::npos && text.empty()) {
                    return {}; // a trailing '+'
                }
                bool* modifier = same_word(part, "ctrl")    ? &out.mods.ctrl
                                 : same_word(part, "shift") ? &out.mods.shift
                                 : same_word(part, "alt")   ? &out.mods.alt
                                                            : nullptr;
                if (modifier != nullptr) {
                    if (*modifier || out.k != key::none) {
                        return {}; // twice, or after the key
                    }
                    *modifier = true;
                    continue;
                }
                if (out.k != key::none) {
                    return {}; // a second key
                }
                for (const named& n : names) {
                    if (same_word(part, n.name)) {
                        out.k = n.k;
                    }
                }
                if (out.k == key::none && part.size() >= 2 && ascii_lower(byte_of(part[0])) == 'f') {
                    int n = 0;
                    for (std::size_t i = 1; i < part.size(); ++i) {
                        const unsigned char d = byte_of(part[i]);
                        if (d < '0' || d > '9') {
                            return {};
                        }
                        n = n * 10 + (d - '0');
                        if (n > 12) {
                            return {}; // (and no overflow on a long one)
                        }
                    }
                    if (n < 1 || byte_of(part[1]) == '0') {
                        return {};
                    }
                    out.k = static_cast<key>(static_cast<int>(key::f1) + n - 1);
                } else if (out.k == key::none) {
                    const char32_t c = one_character(part);
                    if (c <= U' ' || (c >= 0x7F && c < 0xA0)) {
                        return {}; // not a key's name, nor a printable character
                    }
                    out.k = key::character; // one character, in any script
                    out.ch = c >= U'a' && c <= U'z' ? c - (U'a' - U'A') : c;
                }
            }
            out.ok = out.k != key::none;
            return out;
        }

        /// Called only when a shortcut literal doesn't parse: it isn't constexpr, so the program doesn't compile there.
        inline void nkx_ui_shortcut_is_misspelt() {}
    }

    /**
     * @brief A key combination: one key and the exact modifiers held with it.
     *
     * Built from a string literal ("Ctrl+O", "Shift+F5", "Alt+Enter", "Del", "F1", "Ctrl+Shift+Z", "Ctrl+Space" or
     * "Ctrl+ ", `u8"Ctrl+Ж"`) or from a key and its modifiers (`key::enter`, `{key::tab, {.ctrl = true}}`). A string
     * literal is checked at compile time: a misspelt key or modifier, a modifier given twice or after the key, a
     * second key, F0 or a key past F12, or a trailing '+' doesn't compile. Text known only at run time goes through
     * keys::parse(), which returns nothing for such text.
     *
     * Key names are case-insensitive: Enter/Return, Esc/Escape, Tab, Space (or " "), Del/Delete, Ins/Insert,
     * Backspace, Up, Down, Left, Right, Home, End, PgUp/PageUp, PgDn/PageDown, F1 to F12. Any other single printable
     * character, of any script, is a character key.
     *
     * @code
     * constexpr nkx::ui::keys new_keys = "Ctrl+N";
     * if (nkx::ui::take_key(ui, new_keys)) new_file();
     * nkx_ui_menu(ui, "&File") { if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) new_file(); }
     * @endcode
     */
    class keys {
        public:
            /**
             * @brief A key with exactly these modifiers.
             * @param k_ The key.
             * @param mods_ The modifiers that must be held (and no others).
             * @param ch_ For key::character, the letter (either case, any script), digit or symbol; else 0.
             */
            constexpr keys(key k_, modifiers mods_ = {}, char32_t ch_ = 0) noexcept // NOLINT(google-explicit-constructor)
                : k(k_),
                  mods(mods_),
                  ch(ch_) {
            }
            /// Parses a string literal at compile time (see the class); a misspelt one doesn't compile.
            consteval keys(const char* text) // NOLINT(google-explicit-constructor)
                : keys(checked(detail::parse_keys(std::string_view(text)))) {
            }
            /// Parses a UTF-8 literal (`u8"Ctrl+Ж"`) at compile time, whatever the compiler's execution character set.
            consteval keys(const char8_t* text) // NOLINT(google-explicit-constructor)
                : keys(checked(detail::parse_keys(std::u8string_view(text)))) {
            }

            /// Parses `text` (UTF-8) at run time, with the rules of the literal form; returns nothing when it isn't
            /// a key combination.
            [[nodiscard]] static constexpr std::optional<keys> parse(std::string_view text) noexcept {
                const detail::parsed_keys p = detail::parse_keys(text);
                if (!p.ok) {
                    return std::nullopt;
                }
                return keys(p);
            }

            key k{key::none}; ///< The key.
            modifiers mods{}; ///< The modifiers held with it, exactly.
            /// For key::character, the character as written, ASCII letters in upper case (matching is case-blind in
            /// any script); else 0.
            char32_t ch{0};

            /// Returns the combination as a menu shows it: "Ctrl+Shift+N", "Del", "F5", "Alt+Enter", "Esc", "PgUp".
            [[nodiscard]] NKX_UI_EXPORT std::string text() const;

        private:
            constexpr explicit keys(const detail::parsed_keys& p) noexcept
                : k(p.k),
                  mods(p.mods),
                  ch(p.ch) {
            }
            static consteval detail::parsed_keys checked(const detail::parsed_keys& p) {
                if (!p.ok) {
                    detail::nkx_ui_shortcut_is_misspelt();
                }
                return p;
            }
    };

    /**
     * @brief True when the window being built has the keyboard and no menu is open.
     *
     * The window has the keyboard when keys go to it: no modal, application popup or menu above it has them. A guard
     * for keys a window takes for itself (a calculator's keypad). In a window with an MDI area it is the window's own
     * controls' (a toolbar's field), not its child windows'; built inside a child window, it is that child's. For a
     * frame's shortcuts, which hold while any of its children has the keyboard, use has_keyboard(ui, name) at the
     * frame's top level.
     */
    [[nodiscard]] NKX_UI_EXPORT bool has_keyboard(context& ui);

    /**
     * @brief True when the window `name` has the keyboard, isn't minimized to an icon on the desktop, and no menu is
     * open: for a window's keys taken at the frame's top level, outside the window.
     *
     * The window has the keyboard when it, or a child window of its MDI area, has it; not when a modal, an
     * application popup or another window does.
     *
     * @param ui The toolkit context.
     * @param name The window's name, as given to nkx_window or the framed window.
     */
    [[nodiscard]] NKX_UI_EXPORT bool has_keyboard(context& ui, std::string_view name);

    /// True while a modal (a dialog, a message box) is open. During a frame it counts the modals shown so far this
    /// frame, else (before they are built) the previous frame's; between frames, the previous frame's.
    [[nodiscard]] NKX_UI_EXPORT bool any_modal_open(const context& ui);

    /// True when the control `ident` of the window being built has the keyboard's focus. `ident` is the control's
    /// identity as given to it (see set_focus()).
    [[nodiscard]] NKX_UI_EXPORT bool has_focus(context& ui, id ident);

    // The application's keys and a focused text field: see take_key()'s note.

    /**
     * @brief Takes a key combination pressed this frame: true in the frame `keys` is pressed with exactly its
     * modifiers, and the press is then used up.
     *
     * For a shortcut (`take_key(ui, "Ctrl+S")`) or a widget's own key (`take_key(ui, key::enter)`). A character key
     * matches either case, in any script: the character the keyboard layout gives, or the same key's Latin letter
     * (so Ctrl+O works on a Russian layout).
     *
     * Called while building a window that a modal blocks, it takes nothing. Called at the frame's top level, outside
     * every window, it takes keys application-wide.
     *
     * @note While a control that takes text has the focus in the window with the keyboard (a toolkit edit(), a
     * focusable() with `.takes_text`), take_key(), next_key() and take_char() leave alone the keys it edits with:
     * typed characters and Space without Ctrl or Alt, Backspace, Del, the arrows, Home and End, and the backend's
     * Ctrl+letter text shortcuts (nkx::text_shortcut: A, B, C, E, R, V, X, Z; with Shift too). No key with Alt is held
     * back (nkx::text_edit_mods: the backend gives a field no keys with Alt either). A multiline field's Enter, Tab and
     * page keys, and core edits (which aren't focusable), aren't covered. A control that takes text reads its own keys
     * with take_own_key() and take_own_char().
     *
     * @param ui The toolkit context.
     * @param keys The combination to take.
     * @return True if it was pressed this frame and not used yet.
     */
    [[nodiscard]] NKX_UI_EXPORT bool take_key(context& ui, const keys& keys);

    /**
     * @brief take_key() for the focused control itself: also takes the keys a focused text field edits with.
     *
     * A control that takes text (`.takes_text`) reads its editing keys this way. Called while building a window that
     * a modal blocks, it still takes nothing.
     *
     * @param ui The toolkit context.
     * @param keys The combination to take.
     * @return True if it was pressed this frame and not used yet (then it is used up).
     */
    [[nodiscard]] NKX_UI_EXPORT bool take_own_key(context& ui, const keys& keys);

    /**
     * @brief take_char() for the focused control itself: also takes characters while a text field has the focus.
     *
     * @param ui The toolkit context.
     * @param ch The character (a letter in either case, any script; a digit; a symbol).
     * @return True if it was typed this frame without Ctrl or Alt and not used yet (then it is used up).
     */
    [[nodiscard]] NKX_UI_EXPORT bool take_own_char(context& ui, char32_t ch);

    /// A key press of this frame, as next_key() hands it out.
    struct key_press {
        key k{key::none};  ///< The key.
        modifiers mods{};  ///< The modifiers held with it.
        char32_t ch{0};    ///< For key::character, the keyboard layout's character (a letter in upper case); else 0.
        char32_t latin{0}; ///< On a layout of another script, the same key's Latin letter (upper case); else 0.

        /// True when this press is `keys`, as take_key() matches them (`if (p->matches("Ctrl+S"))`).
        [[nodiscard]] NKX_UI_EXPORT bool matches(const keys& keys) const noexcept;
    };

    /**
     * @brief Takes the next key press of this frame not used yet, in the order pressed (it is then used up).
     *
     * For widgets that take all typing, like a calculator's keypad. Presses of Shift, Ctrl and Alt alone are skipped,
     * and so are a focused text field's editing keys (see take_key()). Nothing is returned while building a window
     * that a modal blocks.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_key(context& ui);

    /**
     * @brief Takes the next press of this frame that `accept` accepts, in the order pressed; the others stay for
     * whoever asks next.
     *
     * @code
     * const auto ctrl_alt = [](const nkx::ui::key_press& p) { return p.mods.ctrl && p.mods.alt; };
     * while (auto p = nkx::ui::next_key(ui, ctrl_alt)) { ... }
     * @endcode
     *
     * @param ui The toolkit context.
     * @param accept Called on each press not used yet (skipping the ones next_key(ui) skips); true takes it.
     * @return The press taken (then used up), or nothing.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_key(context& ui,
                                                                  const std::function<bool(const key_press&)>& accept);

    /**
     * @brief next_key() with `accept` for the focused control itself: a text field's editing keys are included, as
     * take_own_key() includes them.
     *
     * @param ui The toolkit context.
     * @param accept Called on each press not used yet; true takes it.
     * @return The press taken (then used up), or nothing.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_own_key(
        context& ui, const std::function<bool(const key_press&)>& accept);

    /**
     * @brief Takes a typed character: true in the frame `ch` is typed, and the press is then used up.
     *
     * `ch` is a letter (either case, any script), a digit or a symbol ('+', '*', '%', ...), matched against the
     * character the keyboard layout gives. Shift counts as it changes the character; a press with Ctrl or Alt never
     * matches. Takes nothing while a text field has the focus (see take_key()) or while building a window that a
     * modal blocks.
     */
    [[nodiscard]] NKX_UI_EXPORT bool take_char(context& ui, char32_t ch);

    // ===========================================================================================================
    // Focusable controls (a row cell each, as core's)
    // ===========================================================================================================

    /// A push button's options. The fields shared with the other controls come first, in one order.
    struct button_options {
        /// The window's default button: Enter presses it while no push button has the focus (a focused push button
        /// takes Enter itself) and the focused control doesn't take Enter (a multi-line text field); it is drawn as
        /// the default (a heavier frame) meanwhile.
        bool is_default{false};
        bool disabled{false};   ///< Grayed: it takes no click, key, mnemonic or focus.
        /// False: Tab passes it by. Its mnemonic still presses and focuses it, and a click still focuses it unless
        /// `focus_on_click` is false.
        bool tab_stop{true};
        /// Its focus identity in the window, when the label is empty, repeats or changes (a name or a key:
        /// `.identity = "ok"`, `.identity = row`). Default: the label as written.
        id identity{};
        /// False: a click presses it without focusing it, leaving the focus (and the default button) where they were,
        /// as a toolbar's button does.
        bool focus_on_click{true};
    };

    /// A check box's or a radio button's options: a push button's, without the default button's mark.
    struct toggle_options {
        bool disabled{false};        ///< Grayed: it takes no click, key, mnemonic or focus.
        /// False: Tab passes it by. Its mnemonic still toggles and focuses it, and a click still focuses it unless
        /// `focus_on_click` is false.
        bool tab_stop{true};
        /// Its focus identity in the window, when the label is empty, repeats or changes (a name or a key:
        /// `.identity = "bold"`, `.identity = row`). Default: the label as written.
        id identity{};
        bool focus_on_click{true};   ///< False: a click toggles it without focusing it.
    };

    /**
     * @brief A focusable push button.
     *
     * It is pressed by a click, by Space or Enter while it has the focus, or by its mnemonic (Alt+letter; a plain
     * letter in a modal). A disabled button is never pressed.
     *
     * @param ui The toolkit context.
     * @param label The text, with an optional `&` before the mnemonic letter. Unless `options.identity` is set, the
     *              label as written is the button's focus identity.
     * @param options Default button, disabled, Tab stop, identity, click focus.
     * @return Core's button result: tests true when the button was pressed this frame.
     */
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result button(context& ui, std::string_view label,
                                                           const button_options& options = {});

    namespace detail {
        /// What the formatted forms of label and button take: text, a number (not bool, not a wide character), or
        /// nkx::fixed(...); not an options struct.
        template<typename T>
        concept text_part =
            nkx::detail::text_like<T> || std::same_as<T, nkx::fixed_value> ||
            ((std::integral<T> || std::floating_point<T>) && !std::same_as<T, bool> && !std::same_as<T, wchar_t> &&
             !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>);

        /// Appends a part of a formatted label or button: a string literal's `&` marks its mnemonic; any other part's
        /// `&` is a literal one (doubled), so joined data never makes a mnemonic.
        template<typename T>
        void append_text_part(std::string& out, const T& part) {
            const std::string_view text = nkx::detail::to_text(part);
            if constexpr (std::is_array_v<T>) {
                out += text;
            } else {
                for (const char ch : text) {
                    out += ch;
                    if (ch == '&') {
                        out += '&';
                    }
                }
            }
        }

        /// The parts joined. One text part is passed as given, its `&` marks included, as the one-text forms take
        /// it: the view lives as long as the argument. Anything else is joined into a per-thread buffer of the
        /// toolkit's, valid until the next formatted label or button (not core's buffer: a painter formatting text
        /// of its own doesn't overwrite it).
        template<typename... Parts>
        [[nodiscard]] std::string_view text_of(const Parts&... parts) {
            if constexpr (sizeof...(Parts) == 1 && (nkx::detail::text_like<Parts> && ...)) {
                return nkx::detail::to_text(parts...);
            } else {
                thread_local std::string buffer;
                buffer.clear();
                if constexpr (sizeof...(Parts) == 1) {
                    buffer += nkx::detail::to_text(parts...); // a number: no & to read
                } else {
                    (append_text_part(buffer, parts), ...);
                }
                return buffer;
            }
        }
    }

    /**
     * @brief A push button whose label is its parts joined, as core's buttons format theirs:
     * `button(ui, "&Open ", name)`.
     *
     * Of the joined parts, a string literal's `&` marks the mnemonic and other parts' `&` show as such. The focus
     * identity is the joined label: for a label that changes while focused (a counter), give
     * button_options::identity in the form with options.
     *
     * @tparam A, B, Rest Text, numbers (not bool or wide characters) or nkx::fixed(...).
     * @param ui The toolkit context.
     * @param a, b, rest The parts, joined in order.
     * @return As button(context&, std::string_view, const button_options&).
     */
    template<typename A, typename B, typename... Rest>
        requires(detail::text_part<A> && detail::text_part<B> && (detail::text_part<Rest> && ...))
    [[nodiscard]] nkx::button_result button(context& ui, const A& a, const B& b, const Rest&... rest) {
        return button(ui, detail::text_of(a, b, rest...));
    }

    /**
     * @brief A formatted push button with its options first, as core's take them:
     * `button(ui, {.is_default = true}, "Save ", n)`.
     *
     * One part is the label as given (its `&` marks included), as in `button(ui, label, options)`; several are joined
     * as in the form without options.
     *
     * @tparam A, Rest Text, numbers (not bool or wide characters) or nkx::fixed(...).
     * @param ui The toolkit context.
     * @param options As button_options.
     * @param a, rest The parts, joined in order.
     * @return As button(context&, std::string_view, const button_options&).
     */
    template<typename A, typename... Rest>
        requires(detail::text_part<A> && (detail::text_part<Rest> && ...))
    [[nodiscard]] nkx::button_result button(context& ui, const button_options& options, const A& a,
                                            const Rest&... rest) {
        return button(ui, detail::text_of(a, rest...), options);
    }

    /// A toolkit label's options.
    struct label_options {
        bool wrap{false};   ///< Word-wrap within the cell; false: one line. A wrapped label is left-aligned.
        /// The alignment, as core's (an axis left out: left, middle): `.align = nkx::align::right`. Ignored when
        /// `wrap` is set, unless the control painter draws the label.
        nkx::flags<nkx::align> align{};
        /// Its identity as a focus target when its text repeats in the window. A label is a focus target only when
        /// its text marks an `&` letter. Default: the text as written.
        id identity{};
    };

    /**
     * @brief A focusable check box: a click, Space while it has the focus, or its mnemonic flips `value`.
     *
     * @param ui The toolkit context.
     * @param label The text, with an optional `&` mnemonic; its focus identity unless `options.identity` is set.
     * @param[in,out] value The state shown and flipped.
     * @param options Disabled, Tab stop, identity, click focus.
     * @return Core's widget result: `changed` when `value` changed this frame.
     */
    NKX_UI_EXPORT nkx::widget_result checkbox(context& ui, std::string_view label, bool& value,
                                              const toggle_options& options = {});

    /**
     * @brief A focusable radio button of a group sharing `selected`: a click, Space while it has the focus, or its
     * mnemonic sets `selected` to `value`.
     *
     * @param ui The toolkit context.
     * @param label The text, with an optional `&` mnemonic; its focus identity unless `options.identity` is set.
     * @param[in,out] selected The group's selected value.
     * @param value This button's value.
     * @param options Disabled, Tab stop, identity, click focus.
     * @return Core's widget result: `changed` when this button became the selected one this frame.
     */
    NKX_UI_EXPORT nkx::widget_result radio(context& ui, std::string_view label, int& selected, int value,
                                           const toggle_options& options = {});

    /**
     * @brief A radio button over any enum or integral type: `radio(ui, "&Easy", app.difficulty, difficulty::easy)`.
     *
     * The value's type isn't deduced from `value`, so `radio(ui, "x", a_short, 3)` works.
     *
     * @tparam T An enum or an integral type other than int and bool.
     * @param ui The toolkit context.
     * @param label The text, with an optional `&` mnemonic.
     * @param[in,out] selected The group's selected value.
     * @param value This button's value.
     * @param options As toggle_options.
     * @return As radio(context&, std::string_view, int&, int, const toggle_options&).
     */
    template<typename T>
        requires(std::is_enum_v<T> ||
                 (std::integral<T> && !std::same_as<T, int> && !std::same_as<T, bool>))
    nkx::widget_result radio(context& ui, std::string_view label, T& selected, std::type_identity_t<T> value,
                             const toggle_options& options = {}) {
        int on = selected == value ? 1 : 0; // the int form over one bit: this button's
        nkx::widget_result r = radio(ui, label, on, 1, options);
        if (r.changed) {
            selected = value;
        }
        return r;
    }

    /// A toolkit text field's options: the controls' shared fields first, then core's (as in nkx::edit_options).
    struct edit_options {
        bool disabled = false;                    ///< Grayed and read-only; it takes no focus.
        bool tab_stop = true;                     ///< False: Tab passes it by (a click still focuses it).
        nkx::flags<edit_flags> flags = edit_field; ///< Core's text field behavior.
        /// Which characters it accepts (see nkx::filter: it must not throw); null: any.
        nk_plugin_filter filter = nullptr;
        /// The most bytes (UTF-8) typing can make the text; default: unlimited. It only stops the text growing: a
        /// longer text stays as it is.
        std::optional<std::size_t> max_length{};
        bool password = false;                    ///< Shows one '*' per character (single-line fields).
    };

    /**
     * @brief A focusable text field.
     *
     * Focused by Tab, a click, set_focus(), or the `&` letter of a label() built just before it. Focused from the
     * keyboard, its text is selected, so typing replaces it, as in a Windows dialog. While it has the focus, the
     * application's take_key(), take_char() and next_key() leave its editing keys alone. A click elsewhere that takes
     * no focus lets Nuklear's field go: it takes the keys back once the click ends, its caret and selection as they
     * were.
     *
     * @param ui The toolkit context.
     * @param name Its identity in the window as a focus target. A label before it with an `&` letter is a focus
     *             target of its own (named by its text), so `name` must differ from that label's text.
     * @param[in,out] text The text edited.
     * @param options Disabled, Tab stop, then core's text field options.
     * @return Core's edit result (`changed` when the text changed this frame).
     * @throws What the context's clipboard callback threw, as core's nkx::edit does: the frame changes nothing,
     *         and the style and the panels are as before the call.
     */
    NKX_UI_EXPORT nkx::edit_result edit(context& ui, id name, std::string& text,
                                        const edit_options& options = {});

    /**
     * @brief A label whose `&` letter focuses the next Tab stop after it (`&Name:` before its text field).
     *
     * A label with an `&` letter registers as a focus target (never a Tab stop, never focused by a click); one
     * without is no focus target. A disabled label still reports the mouse, as core's labels do.
     *
     * @param ui The toolkit context.
     * @param text The text, with an optional `&` mnemonic.
     * @param options Wrapping, alignment, identity.
     * @return Core's display result: the label's bounds and the mouse over it.
     */
    NKX_UI_EXPORT nkx::display_result label(context& ui, std::string_view text, const label_options& options = {});

    /**
     * @brief A label of its parts joined, as core's labels format theirs:
     * `label(ui, "Volume: ", nkx::fixed(v, 1), " dB")`.
     *
     * Of the joined parts, a string literal's `&` marks the mnemonic (focusing the next field); other parts' `&` show
     * as such.
     *
     * @tparam A, B, Rest Text, numbers (not bool or wide characters) or nkx::fixed(...).
     * @param ui The toolkit context.
     * @param a, b, rest The parts, joined in order.
     * @return As label(context&, std::string_view, const label_options&).
     */
    template<typename A, typename B, typename... Rest>
        requires(detail::text_part<A> && detail::text_part<B> && (detail::text_part<Rest> && ...))
    nkx::display_result label(context& ui, const A& a, const B& b, const Rest&... rest) {
        return label(ui, detail::text_of(a, b, rest...));
    }

    /**
     * @brief A formatted label with its options first, as core's take them:
     * `label(ui, {.wrap = true}, "Path: ", path)`.
     *
     * One part is the text as given (its `&` marks included), as in `label(ui, text, options)`.
     *
     * @tparam A, Rest Text, numbers (not bool or wide characters) or nkx::fixed(...).
     * @param ui The toolkit context.
     * @param options As label_options.
     * @param a, rest The parts, joined in order.
     * @return As label(context&, std::string_view, const label_options&).
     */
    template<typename A, typename... Rest>
        requires(detail::text_part<A> && (detail::text_part<Rest> && ...))
    nkx::display_result label(context& ui, const label_options& options, const A& a, const Rest&... rest) {
        return label(ui, detail::text_of(a, rest...), options);
    }

    /// A combo box's options: the controls' shared fields first, then its own.
    struct combo_options {
        bool disabled{false}; ///< Grayed: it takes no click, key or focus, and an open list closes.
        /// False: Tab passes it by. A click still focuses it; a label's `&` letter before it skips it.
        bool tab_stop{true};
        int visible_rows{8}; ///< The drop-down list's height in rows (it scrolls past them); also the page keys' step.
    };

    /**
     * @brief A drop-down list: a combo box that only chooses, showing the chosen item in a box with a button.
     *
     * A click on the box, Alt+Down or F4 drops the list down, above every window (the toolkit's popup layer draws
     * it). In the list, the mouse highlights a row and a click chooses it; Up, Down and the page keys move the
     * highlight; Enter, Alt+Up or F4 choose; Escape closes it. With the list closed and the box focused, Up, Down, Home
     * and End choose in the box.
     *
     * The box is as tall as control_painter::combo_height() says; the cell may be taller (a dialog template's combo
     * box counts its list).
     *
     * @param ui The toolkit context.
     * @param name Its identity in the window as a focus target.
     * @param[in,out] selected The chosen item's index; out of range shows an empty box.
     * @param items The items.
     * @param options Disabled, Tab stop, the list's height.
     * @return Core's widget result: `changed` when `selected` changed this frame.
     */
    NKX_UI_EXPORT nkx::widget_result combo_box(context& ui, id name, int& selected, string_list items,
                                               const combo_options& options = {});

    /**
     * @brief A drop-down list box over an enumeration that declares its choices (nkx::choices_for): it lists their
     * texts in the declared order and sets `selected` to the value of the item chosen.
     *
     * @code
     * nkx::ui::combo_box(ui, "stance", unit.stance);
     * @endcode
     *
     * @param ui The toolkit context.
     * @param name Its identity in the window as a focus target.
     * @param[in,out] selected The chosen value; a value no choice has shows an empty box.
     * @param options Disabled, Tab stop, the list's height.
     * @return Core's widget result: `changed` when `selected` changed this frame.
     * @pre The choices' values are distinct, as the list picks by position (a debug build traps otherwise).
     */
    template<nkx::has_choices E>
    nkx::widget_result combo_box(context& ui, id name, E& selected, const combo_options& options = {}) {
        return nkx::detail::choices_hook::pick_by_index(selected, [&](int& index, const auto& texts) {
            return combo_box(ui, name, index, texts, options);
        });
    }

    /**
     * @brief An editable combo box (Windows' CBS_DROPDOWN): a text field with a button dropping a list of `items`
     * down.
     *
     * The button, Alt+Down or F4 drop the list down, with the item the text matches highlighted; choosing an item
     * puts it in the text, all of it selected, and the field keeps the focus. With the list closed, Up and Down step
     * through the items into the text. The text field is a toolkit edit(): mnemonics and the dialog's Enter work as
     * for any field. The box is as tall as control_painter::combo_height() says; the cell may be taller.
     *
     * @param ui The toolkit context.
     * @param name The text field's identity in the window as a focus target.
     * @param[in,out] text The text, typed or chosen.
     * @param items The items the list offers.
     * @param options Disabled, Tab stop (of the text field), the list's height.
     * @return Core's widget result: `changed` when `text` changed this frame (typed or chosen).
     * @throws What the context's clipboard callback threw in the text field, as edit() does: the field's frame
     *         changes nothing (an item chosen this frame stays chosen), and the style and the panels are as before
     *         the call.
     */
    NKX_UI_EXPORT nkx::widget_result edit_combo(context& ui, id name, std::string& text,
                                                string_list items, const combo_options& options = {});

    // ===========================================================================================================
    // Control painter: how the focusable controls look
    // ===========================================================================================================

    /// What a control painter is told to draw a control.
    struct control_view {
        nkx::rect bounds{}; ///< The control's cell (a combo box's: its box), in screen coordinates.
        /// The label or text, with `&` marks. It may view a per-thread buffer (a formatted label): use it before
        /// formatting text of your own (core's multi-argument text, a formatted toolkit label).
        std::string_view text;
        bool hovered{false};    ///< The mouse is over it.
        bool pressed{false};    ///< Held down with the mouse over it; for a combo box, its list is down.
        bool focused{false};    ///< It has the keyboard's focus.
        bool disabled{false};   ///< Disabled, by its option or an enclosing scope.
        bool is_default{false}; ///< A push button to draw as the default one.
        bool checked{false};    ///< A check box or radio button that is on.
        font_ref font{}; ///< The font in effect (the style's).
        nkx::flags<nkx::align> align{}; ///< A label's alignment, both axes given.
        bool wrap{false};               ///< A label is word-wrapped within its bounds.
        /// The style in effect, for labels, combo boxes and editable combo boxes; null for the others.
        const struct nk_style* style{nullptr};
    };

    /// What a control painter is told to draw a drop-down list.
    struct drop_list_view {
        nkx::rect bounds{};              ///< The list, its border included, in screen coordinates.
        string_list items;                     ///< All of the combo box's items.
        int first{0};                          ///< The index of the first item shown (the list's scroll).
        int rows{0};                           ///< How many rows show.
        int highlighted{-1};                   ///< The highlighted item's index; -1: none.
        float row_height{0};                   ///< A row's height (control_painter::drop_row_height()).
        font_ref font{};                       ///< The font in effect.
        const struct nk_style* style{nullptr}; ///< The style in effect (the default draws with its menu colors).
    };

    /// A text field's look (control_painter::edit_field()): each part set replaces the style's.
    struct edit_look {
        std::optional<nkx::color> background{};     ///< The field's inside.
        std::optional<nkx::color> border{};         ///< The border's color.
        std::optional<float> border_width{};        ///< The border's width, in pixels.
        std::optional<float> rounding{};            ///< The corners' rounding, in pixels.
        /// From the field's edge to the text, in pixels (the row's padding then doesn't apply).
        std::optional<nkx::size> padding{};
        std::optional<nkx::color> text{};           ///< The text.
        std::optional<nkx::color> cursor{};         ///< The cursor.
        std::optional<nkx::color> cursor_text{};    ///< The character under a block cursor.
        std::optional<nkx::color> selection{};      ///< The selection's background.
        std::optional<nkx::color> selection_text{}; ///< The selected text.
        std::optional<float> cursor_width{};        ///< The cursor's width, in pixels.
    };

    /**
     * @brief How the toolkit's focusable controls look.
     *
     * The default draws nothing itself: Nuklear draws the controls with its style, and the toolkit adds the mnemonic
     * underlines and the focus ring. A painter whose draws_controls() is true takes over: Nuklear then only does the
     * behavior, invisibly (its style hidden for the call), and the painter draws the button, check box, radio button,
     * label and the text field's frame, focus included. A text field's text, cursor and selection stay Nuklear's, in
     * the look edit_field() gives. Combo boxes are always drawn by the painter.
     *
     * The context holds one: `ui.set_control_painter(&p)` (null: the default). The painter must outlive its use.
     */
    class NKX_UI_EXPORT control_painter {
        public:
            virtual ~control_painter();
            /// True when the painter draws the controls itself (see the class). By default false.
            [[nodiscard]] virtual bool draws_controls() const { return false; }
            /// Draws a push button (only when draws_controls()). By default nothing.
            virtual void button(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Draws a check box (only when draws_controls()). By default nothing.
            virtual void checkbox(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Draws a radio button (only when draws_controls()). By default nothing.
            virtual void radio(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Draws a label, as `v.align` and `v.wrap` set it (only when draws_controls()). By default nothing.
            virtual void label(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Returns how text fields look (Nuklear draws their text, cursor and selection); unset parts keep the
            /// style's. By default all unset.
            [[nodiscard]] virtual edit_look edit_field(const resolved_theme& theme) const;
            /// Draws over a text field, after it (a frame, a focus mark); called whatever draws_controls() says. By
            /// default nothing.
            virtual void edit_frame(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Returns a combo box's height for `font`. By default the font's height plus 8.
            [[nodiscard]] virtual float combo_height(font_ref font) const;
            /// Returns a drop-down list's row height for `font`. By default the font's height plus 4.
            [[nodiscard]] virtual float drop_row_height(font_ref font) const;
            /// Draws a drop-down list's box (`v.text`: the chosen item; `v.pressed`: its list is down). By default
            /// with `v.style`'s combo colors.
            virtual void combo_box(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Draws a dropped-down list. By default with `v.style`'s menu colors.
            virtual void drop_list(const nkx::canvas& c, const drop_list_view& v, const resolved_theme& theme) const;
            /// Returns where an editable combo box's text field goes in its `box` (the toolkit cuts it to whole
            /// pixels in the box's cell); the rest of the box, on whichever side, is the button. By default all but a
            /// square button at the right.
            [[nodiscard]] virtual nkx::rect edit_combo_field(nkx::rect box) const;
            /// Draws an editable combo box over its text field (`v.bounds`: the box; `v.pressed`: its list is down).
            /// By default a frame and the button's arrow.
            virtual void edit_combo(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
    };

    /// Returns the default control painter (control_painter's own methods).
    [[nodiscard]] NKX_UI_EXPORT const control_painter& default_control_painter();
}
