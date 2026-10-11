#pragma once

/**
 * @file keyboard.hh
 * @brief The toolkit's keyboard: keys from the backend, focus and Tab order, focusable controls, mnemonics and
 * shortcuts (docs/design/toolkit.md §8)
 *
 * Nuklear's keys have no Alt, Space, letters or function keys, so the backend (or the application) reports keys to
 * the toolkit too: `ui.key_event(...)` (examples::app does it for SDL). The focused widget is an identity (the
 * window and the widget's ID); focusable widgets register while they are built, in Tab order. Tab and Shift+Tab move
 * the focus within the top modal, else the active window. Core widgets can't take part (they know nothing of the
 * toolkit): the toolkit has focusable versions of the dialog controls.
 */

#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/canvas.hh>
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

    /// What a mnemonic letter does to a focusable widget
    enum class mnemonic_action : std::uint8_t {
        none,
        press,      ///< activate it (a button, a checkbox, a radio button) and focus it
        focus,      ///< focus it (a text field, a list)
        focus_next, ///< focus the next focusable widget (a label: `&Name:` before its field)
    };

    struct focus_options {
        char32_t mnemonic{0};                     ///< the letter (upper case, any script), 0: none
        mnemonic_action action{mnemonic_action::none};
        bool takes_text{false};                   ///< a text field: plain letters type, they aren't mnemonics
        bool tab_stop{true};                      ///< false: Tab and Shift+Tab pass it by
        bool push_button{false};                  ///< a push button (focused, it is the dialog's default)
        bool focus_on_click{true};                ///< a click focuses it (false: labels; docs/design/toolkit.md §17.3)
    };

    struct focus_result {
        bool focused{false};
        bool gained{false};          ///< focused this frame
        bool mnemonic{false};        ///< its mnemonic was pressed this frame
    };

    /**
     * Registers the widget `ident` (a name or a key, unique in its window within the identity scopes open:
     * nkx_ui_id_scope, toolkit.md §19.4) at `bounds` (screen) as focusable, in Tab order, and tells whether it has the
     * focus. A click in `bounds` focuses it, unless `options.focus_on_click` is false (a label). For custom widgets.
     */
    NKX_UI_EXPORT focus_result focusable(context& ui, id ident, nkx::rect bounds, const focus_options& options = {});

    /// Gives the control `ident` in the current window the focus (from the next frame on): its name or key as it was
    /// given (a control's default identity is its label as written, `&` marks included: `set_focus(ui, "&OK")`; a
    /// row's `.identity = row`: `set_focus(ui, row)`). The window gets the keyboard, so Tab moves on within it, as
    /// after a click on the control
    NKX_UI_EXPORT void set_focus(context& ui, id ident);

    /// The letter a `&` marks in `text` (UTF-8): its code point, upper case; or 0
    [[nodiscard]] NKX_UI_EXPORT char32_t mnemonic_of(std::string_view text) noexcept;

    /// A letter's upper case, as keys and mnemonics compare them: Latin (Basic, Latin-1, Extended-A), Greek and
    /// Cyrillic; other characters as they are
    [[nodiscard]] NKX_UI_EXPORT char32_t upper_case(char32_t c) noexcept;

    /// Text with its `&` marks removed (`&&` stays one `&`)
    [[nodiscard]] NKX_UI_EXPORT std::string without_mnemonic(std::string_view text);

    // ===========================================================================================================
    // Keys
    // ===========================================================================================================

    namespace detail {
        template<typename C>
        [[nodiscard]] constexpr unsigned char byte_of(C c) noexcept {
            return static_cast<unsigned char>(c);
        }

        [[nodiscard]] constexpr unsigned char ascii_lower(unsigned char c) noexcept {
            return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
        }

        /// `a` (UTF-8 in any character type) is the ASCII word `b`, in any case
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
        /// at most U+10FFFF), else 0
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

        struct parsed_keys {
            key k{key::none};
            modifiers mods{};
            char32_t ch{0};
            bool ok{false};
        };

        /// "Ctrl+Shift+Z": modifiers (each once), then exactly one key; names in any case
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

        /// Called only when a shortcut literal doesn't parse: not constexpr, so the program doesn't compile there
        inline void nkx_ui_shortcut_is_misspelt() {}
    }

    /**
     * Keys for take_key(): "Ctrl+O", "Shift+F5", "Alt+Enter", "Del", "F1", "Ctrl+Shift+Z", "Ctrl+Space" (or
     * "Ctrl+ "), u8"Ctrl+Ж", or a key and its modifiers (`key::enter`, `{key::tab, {.ctrl = true}}`). A string
     * literal is checked when compiled: a misspelt key or modifier doesn't compile. A string known at run time goes
     * through keys::parse (docs/design/toolkit.md §19.5, §29.3).
     */
    class keys {
        public:
            /// A key with exactly these modifiers; for key::character, `ch` is the letter (either case, any script),
            /// digit or symbol
            constexpr keys(key k_, modifiers mods_ = {}, char32_t ch_ = 0) noexcept // NOLINT(google-explicit-constructor)
                : k(k_),
                  mods(mods_),
                  ch(ch_) {
            }
            consteval keys(const char* text) // NOLINT(google-explicit-constructor)
                : keys(checked(detail::parse_keys(std::string_view(text)))) {
            }
            /// A UTF-8 literal (u8"Ctrl+Ж"), whatever the compiler's execution character set
            consteval keys(const char8_t* text) // NOLINT(google-explicit-constructor)
                : keys(checked(detail::parse_keys(std::u8string_view(text)))) {
            }

            /// `text` (UTF-8) parsed, or nothing when it isn't keys
            [[nodiscard]] static constexpr std::optional<keys> parse(std::string_view text) noexcept {
                const detail::parsed_keys p = detail::parse_keys(text);
                if (!p.ok) {
                    return std::nullopt;
                }
                return keys(p);
            }

            key k{key::none};
            modifiers mods{};
            /// key::character's: as written, ASCII letters upper case (matching is case-blind in any script)
            char32_t ch{0};

            /// As a menu shows it: "Ctrl+Shift+N", "Del", "F5", "Alt+Enter" (§30.2)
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

    /// The window being built has the keyboard: it is the one keys go to (not a modal's, a popup's or a menu's
    /// above it), and no menu is open (§26.4). A guard for keys a window takes for itself
    [[nodiscard]] NKX_UI_EXPORT bool has_keyboard(context& ui);
    /// The window `name` has the keyboard (it, or a child of its MDI area: not a modal's, a popup's or another
    /// window's), it isn't an icon on the desktop, and no menu is open: for a window's keys taken at the frame's top
    /// level (§30.7)
    [[nodiscard]] NKX_UI_EXPORT bool has_keyboard(context& ui, std::string_view name);
    /// A modal (a dialog, a message box) is open, as the frame goes: one shown so far this frame, else the last
    /// frame's; between frames, the last frame's (§32.5)
    [[nodiscard]] NKX_UI_EXPORT bool any_modal_open(const context& ui);
    /// The control `ident` of the window being built has the keyboard's focus (§30.7)
    [[nodiscard]] NKX_UI_EXPORT bool has_focus(context& ui, id ident);

    // The application's keys and a focused text field (§28.10): while a field taking text has the focus (a toolkit
    // edit, a focusable with `.takes_text`), the keys it edits with are its own: take_key, next_key and take_char
    // don't take them. Those are typed characters and Space, Backspace, Del, the arrows, Home and End, and the
    // backend's Ctrl+letter text shortcuts (nkx::text_shortcut: A, B, C, E, R, V, X, Z; with Shift too), none with
    // Alt (nkx::text_edit_mods: the backend gives a field no keys with Alt either). A multiline field's Enter, Tab and
    // Page keys, and core edits (not focusable), aren't known to the rule. A control taking text reads its own keys
    // with take_own_key and take_own_char.

    /// True in the frame `keys` is pressed, with exactly its modifiers (then it is used up): a shortcut
    /// (`take_key(ui, "Ctrl+S")`), or a widget's own key (`take_key(ui, key::enter)`), not one a focused text field
    /// edits with (above). A character matches either case, any script: the layout's, or the key's Latin letter
    [[nodiscard]] NKX_UI_EXPORT bool take_key(context& ui, const keys& keys);

    /// take_key and take_char for the focused control itself, a text field's keys included: a control taking text
    /// (`.takes_text`) reads its editing keys so (a modal's rule stays: §21.5)
    [[nodiscard]] NKX_UI_EXPORT bool take_own_key(context& ui, const keys& keys);
    [[nodiscard]] NKX_UI_EXPORT bool take_own_char(context& ui, char32_t ch);

    /// A key press of this frame
    struct key_press {
        key k{key::none};
        modifiers mods{};
        char32_t ch{0};    ///< key::character's: the layout's character (a letter upper case)
        char32_t latin{0}; ///< on a layout of another script, the key's Latin letter (upper case), else 0

        /// This press is `keys`, as take_key matches it (`if (p->matches("Ctrl+S"))`)
        [[nodiscard]] NKX_UI_EXPORT bool matches(const keys& keys) const noexcept;
    };

    /// The next key press of this frame not used yet, in the order pressed (then used up; a focused text field's
    /// editing keys skipped: above): for widgets that take all typing, like a calculator's keypad
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_key(context& ui);
    /// The next press `accept` takes, in the order pressed (then used up); the others stay for whoever asks
    /// (§30.7): `next_key(ui, [](const key_press& p) { return p.mods.ctrl && p.mods.alt; })`
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_key(context& ui,
                                                                  const std::function<bool(const key_press&)>& accept);
    /// The same for the focused control itself, a text field's keys included (as take_own_key)
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_own_key(
        context& ui, const std::function<bool(const key_press&)>& accept);

    /// True in the frame the character `ch` is typed (Shift as it takes; not with Ctrl or Alt), then used up: a
    /// letter (either case, any script), a digit or a symbol ('+', '*', '%', ...)
    [[nodiscard]] NKX_UI_EXPORT bool take_char(context& ui, char32_t ch);

    // ===========================================================================================================
    // Focusable controls (a row cell each, as core's)
    // ===========================================================================================================

    struct button_options {
        bool is_default{false}; ///< the dialog's default button (drawn so while no other button has the focus)
        bool disabled{false};
        bool tab_stop{true};    ///< false: Tab passes it by (its mnemonic still focuses it, and a click unless
                                ///< focus_on_click is false)
        id identity{};               ///< its identity in the window when the label is empty or repeats (a name or a key:
                                     ///< `.identity = "ok"`, `.identity = row`); default: the label
        bool focus_on_click{true};   ///< false: a click doesn't focus it (a toolbar's button: docs/design/toolkit.md §17.3)
    };

    /// A check box's or a radio button's options: a push button's, without the default button's mark (§21.3)
    struct toggle_options {
        bool disabled{false};
        bool tab_stop{true};         ///< false: Tab passes it by (its mnemonic still focuses it, and a click unless
                                     ///< focus_on_click is false)
        id identity{};               ///< its identity in the window when the label is empty or repeats (a name or a key:
                                     ///< `.identity = "ok"`, `.identity = row`); default: the label
        bool focus_on_click{true};   ///< false: a click doesn't focus it
    };

    /// A push button: true when clicked, or pressed with Space / Enter while focused, or by its mnemonic
    [[nodiscard]] NKX_UI_EXPORT nkx::button_result button(context& ui, std::string_view label,
                                                           const button_options& options = {});

    namespace detail {
        /// What the formatted forms of label and button take: text, a number (not bool, not a wide character), or
        /// nkx::fixed(...); not an options struct
        template<typename T>
        concept text_part =
            nkx::detail::text_like<T> || std::same_as<T, nkx::fixed_value> ||
            ((std::integral<T> || std::floating_point<T>) && !std::same_as<T, bool> && !std::same_as<T, wchar_t> &&
             !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>);

        /// A part of a formatted label or button joined with others: a string literal's `&` marks its mnemonic; any
        /// other part's `&` is a literal one (doubled), so joined data never makes a mnemonic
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
        /// it (docs/design/toolkit.md §15.2): the view lives as long as the argument. Anything else is joined into a
        /// per-thread buffer of the toolkit's, valid until the next formatted label or button (not core's: a
        /// painter formatting text of its own doesn't overwrite it)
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
     * A push button whose label is its parts joined, as core's buttons format theirs: `button(ui, "&Open ", name)`.
     * Of joined parts, a string literal's `&` marks the mnemonic and other parts' `&` show as such. The focus identity
     * is the label: for a label that changes while focused (a counter), give `button_options::identity` in the form
     * with options.
     */
    template<typename A, typename B, typename... Rest>
        requires(detail::text_part<A> && detail::text_part<B> && (detail::text_part<Rest> && ...))
    [[nodiscard]] nkx::button_result button(context& ui, const A& a, const B& b, const Rest&... rest) {
        return button(ui, detail::text_of(a, b, rest...));
    }

    /// A formatted button with options first, as core's take them: `button(ui, {.is_default = true}, "Save ", n)`.
    /// One part is the label as given (its `&` marks included), as in `button(ui, label, options)`
    template<typename A, typename... Rest>
        requires(detail::text_part<A> && (detail::text_part<Rest> && ...))
    [[nodiscard]] nkx::button_result button(context& ui, const button_options& options, const A& a,
                                            const Rest&... rest) {
        return button(ui, detail::text_of(a, rest...), options);
    }

    struct label_options {
        bool wrap{false};   ///< word-wrap within the cell (else one line)
        nkx::flags<nkx::align> align{}; ///< as core's (an axis left out: left, middle): `.align = nkx::align::right`
        /// Its identity as a focus target (a label with an `&` letter is one), when its text repeats in the window;
        /// default: the text (§32.2)
        id identity{};
    };

    /// A check box: true when it changed
    NKX_UI_EXPORT nkx::widget_result checkbox(context& ui, std::string_view label, bool& value,
                                              const toggle_options& options = {});

    /// A radio button of a group sharing `selected`: true when it became the selected one
    NKX_UI_EXPORT nkx::widget_result radio(context& ui, std::string_view label, int& selected, int value,
                                           const toggle_options& options = {});

    /**
     * A radio button over any enum or integral type: `radio(ui, "&Easy", app.difficulty, difficulty::easy)`. The value
     * isn't deduced, so `radio(ui, "x", a_short, 3)` works.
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

    /// A text field's options: the controls' shared ones first (§25.3), then core's (nkx::edit_options) and its own
    struct edit_options {
        bool disabled = false;
        bool tab_stop = true;                     ///< false: Tab passes it by (a click still focuses it)
        nkx::flags<edit_flags> flags = edit_field;
        nk_plugin_filter filter = nullptr;        ///< default: any character
        std::optional<std::size_t> max_length{}; ///< in bytes (UTF-8); default: unlimited; stops growth only (§31.12)
        bool password = false;                    ///< show one '*' per character (single line)
    };

    /// A text field, focusable by Tab (`name`: its identity in the window, as a focus target: not the text of the label
    /// before it when that label has an `&` letter, which is one too, §32.2)
    NKX_UI_EXPORT nkx::edit_result edit(context& ui, id name, std::string& text,
                                        const edit_options& options = {});

    /// A label whose `&` letter focuses the next focusable widget (`&Name:` before its text field)
    NKX_UI_EXPORT nkx::display_result label(context& ui, std::string_view text, const label_options& options = {});

    /**
     * A label of its parts joined, as core's labels format theirs: `label(ui, "Volume: ", nkx::fixed(v, 1), " dB")`.
     * Of joined parts, a string literal's `&` marks the mnemonic (the next field's); other parts' `&` show as such.
     */
    template<typename A, typename B, typename... Rest>
        requires(detail::text_part<A> && detail::text_part<B> && (detail::text_part<Rest> && ...))
    nkx::display_result label(context& ui, const A& a, const B& b, const Rest&... rest) {
        return label(ui, detail::text_of(a, b, rest...));
    }

    /// A formatted label with options first, as core's take them: `label(ui, {.wrap = true}, "Path: ", path)`.
    /// One part is the text as given (its `&` marks included), as in `label(ui, text, options)`
    template<typename A, typename... Rest>
        requires(detail::text_part<A> && (detail::text_part<Rest> && ...))
    nkx::display_result label(context& ui, const label_options& options, const A& a, const Rest&... rest) {
        return label(ui, detail::text_of(a, rest...), options);
    }

    /// A combo box's options: the controls' shared ones first (§25.3), then its own
    struct combo_options {
        bool disabled{false};
        bool tab_stop{true}; ///< false: Tab passes it by (a click or its mnemonic still focuses it)
        int visible_rows{8}; ///< the drop-down list's height, in rows (it scrolls past them)
    };

    /**
     * A drop-down list (a combo box that only chooses): the chosen item in a box with a button; a click, Alt+Down
     * or F4 drops the list down, above every window (the popup layer draws it). Up and Down choose in the box
     * too. True when `selected` changed. The box is as tall as the painter says; the cell can be taller (a dialog
     * template's combo box counts its list).
     */
    NKX_UI_EXPORT nkx::widget_result combo_box(context& ui, id name, int& selected, string_list items,
                                               const combo_options& options = {});

    /**
     * An editable combo box (Windows' CBS_DROPDOWN): a text field (focusable as `name`) with a button dropping a
     * list of `items` down. Choosing an item puts it in the text; the button, Alt+Down or F4 drop the list (the item
     * the text matches highlighted); Up and Down step through the items into the text. True when `text` changed
     * (typed or chosen). The box is as tall as the painter's combo_height; the cell can be taller.
     */
    NKX_UI_EXPORT nkx::widget_result edit_combo(context& ui, id name, std::string& text,
                                                string_list items, const combo_options& options = {});

    // ===========================================================================================================
    // Control painter: how the focusable controls look
    // ===========================================================================================================

    /// What a control painter is told
    struct control_view {
        nkx::rect bounds{};
        /// With `&` marks. It may view a per-thread buffer (a formatted label): use it before formatting text of
        /// your own (core's multi-argument text, a formatted toolkit label)
        std::string_view text;
        bool hovered{false};
        bool pressed{false};    ///< held down over it
        bool focused{false};
        bool disabled{false};
        bool is_default{false}; ///< a button drawn as the default one
        bool checked{false};    ///< a check box or radio button that is on
        font_ref font{}; ///< the font in effect (the style's)
        nkx::flags<nkx::align> align{}; ///< a label's (both axes said)
        bool wrap{false};               ///< a label's: word-wrapped within its bounds
        const struct nk_style* style{nullptr}; ///< the style in effect (a combo box's: its combo colors)
    };

    /// What a control painter is told to draw a drop-down list
    struct drop_list_view {
        nkx::rect bounds{};              ///< the list, its border included
        string_list items;
        int first{0};                          ///< the first item shown
        int rows{0};                           ///< how many show
        int highlighted{-1};
        float row_height{0};
        font_ref font{};
        const struct nk_style* style{nullptr}; ///< the style in effect (the default draws with its menu colors)
    };

    /// A text field's look (control_painter::edit_field): what is set replaces the style's
    struct edit_look {
        std::optional<nkx::color> background{};     ///< inside the field
        std::optional<nkx::color> border{};
        std::optional<float> border_width{};
        std::optional<float> rounding{};
        std::optional<nkx::size> padding{};         ///< from the field's edge to the text (no row padding then)
        std::optional<nkx::color> text{};
        std::optional<nkx::color> cursor{};
        std::optional<nkx::color> cursor_text{};    ///< the character under a block cursor
        std::optional<nkx::color> selection{};
        std::optional<nkx::color> selection_text{};
        std::optional<float> cursor_width{};
    };

    /**
     * @brief How the toolkit's focusable controls look. The default draws nothing itself: Nuklear draws the
     * controls with its style (and the toolkit its focus ring). A painter that draws_controls() takes over: Nuklear
     * then only does the behavior, invisibly (its style hidden for the call), and the painter draws everything,
     * focus included. The context holds one (an engine sets it: docs/design/toolkit.md §6.3).
     */
    class NKX_UI_EXPORT control_painter {
        public:
            virtual ~control_painter();
            [[nodiscard]] virtual bool draws_controls() const { return false; }
            virtual void button(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            virtual void checkbox(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            virtual void radio(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// A label (v.align, v.wrap: how it is set)
            virtual void label(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// How text fields look (Nuklear draws them: their text, cursor and selection); unset parts keep the
            /// style's (§32.1)
            [[nodiscard]] virtual edit_look edit_field(const resolved_theme& theme) const;
            /// Drawn over a text field, after it (a frame, a focus mark)
            virtual void edit_frame(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// A combo box's height for its font, and its rows' in the list
            [[nodiscard]] virtual float combo_height(font_ref font) const;
            [[nodiscard]] virtual float drop_row_height(font_ref font) const;
            /// A drop-down list's box (v.text: the chosen item; v.pressed: its list is down; the default draws with
            /// v.style's combo and selectable colors)
            virtual void combo_box(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
            /// Its list
            virtual void drop_list(const nkx::canvas& c, const drop_list_view& v, const resolved_theme& theme) const;
            /// Where an editable combo box's text field goes in its `box` (the default: all but a square button at
            /// the right)
            [[nodiscard]] virtual nkx::rect edit_combo_field(nkx::rect box) const;
            /// An editable combo box, drawn over its text field (v.bounds: the box; v.pressed: its list is down): the
            /// default draws a frame and the button's arrow
            virtual void edit_combo(const nkx::canvas& c, const control_view& v, const resolved_theme& theme) const;
    };

    [[nodiscard]] NKX_UI_EXPORT const control_painter& default_control_painter();
}
