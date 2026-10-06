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
        bool click{true};                         ///< a click focuses it (false: labels; docs/design/toolkit.md §17.3)
    };

    struct focus_result {
        bool focused{false};
        bool gained{false};          ///< focused this frame
        bool mnemonic{false};        ///< its mnemonic was pressed this frame
    };

    /**
     * Registers the widget `id` (unique in its window) at `bounds` (screen) as focusable, in Tab order, and tells
     * whether it has the focus. A click in `bounds` focuses it, unless `options.click` is false (a label). For custom
     * widgets; the toolkit's controls call it.
     */
    NKX_UI_EXPORT focus_result focusable(context& ui, std::uint64_t id, any_rect bounds,
                                         const focus_options& options = {});

    /// The ID focusable() wants for a name
    [[nodiscard]] NKX_UI_EXPORT std::uint64_t focus_id(std::string_view name) noexcept;

    /// Gives `id` in the current window the focus (from the next frame on); the window gets the keyboard, so Tab
    /// moves on within it, as after a click on the widget
    NKX_UI_EXPORT void set_focus(context& ui, std::uint64_t id);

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

    /// True in the frame `keys` is pressed: "Ctrl+O", "Shift+F5", "Alt+Enter", "Del", "F1", "Ctrl+Shift+Z" (then
    /// it is used up). Modifiers must match exactly.
    [[nodiscard]] NKX_UI_EXPORT bool shortcut(context& ui, std::string_view keys);

    /// True in the frame `k` is pressed with exactly `mods` (then it is used up); for widgets with keys of their own.
    /// For key::character, `ch` is the letter (either case, any script: the layout's, or the key's Latin letter),
    /// digit or symbol.
    [[nodiscard]] NKX_UI_EXPORT bool take_key(context& ui, key k, modifiers mods = {}, char32_t ch = 0);

    /// A key press of this frame
    struct key_press {
        key k{key::none};
        modifiers mods{};
        char32_t ch{0};    ///< key::character's: the layout's character (a letter upper case)
        char32_t latin{0}; ///< on a layout of another script, the key's Latin letter (upper case), else 0
    };

    /// The next key press of this frame not used yet, in the order pressed (then used up): for widgets that take
    /// all typing, like a calculator's keypad
    [[nodiscard]] NKX_UI_EXPORT std::optional<key_press> next_key(context& ui);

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
        std::string_view identity{}; ///< its identity in the window when the label is empty or repeats; default: the label
        bool focus_on_click{true};   ///< false: a click doesn't focus it (a toolbar's button: docs/design/toolkit.md §17.3)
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

    /**
     * @brief A label's alignment: Nuklear's `NK_TEXT_*` values (kept as given), or core's `nkx::align` flags (an
     * axis left out is filled in: left, middle). Painters read it as `nk_flags`
     * (`options.align & NK_TEXT_ALIGN_RIGHT`).
     */
    struct text_align {
        nk_flags value{NK_TEXT_LEFT};

        constexpr text_align() noexcept = default;
        constexpr text_align(nk_flags f) noexcept // NOLINT(google-explicit-constructor)
            : value(f) {
        }
        constexpr text_align(nkx::align a) noexcept // NOLINT(google-explicit-constructor)
            : value(nkx::detail::resolve_align(a)) {
        }
        constexpr text_align(nkx::flags<nkx::align> a) noexcept // NOLINT(google-explicit-constructor)
            : value(nkx::detail::resolve_align(a)) {
        }
        constexpr operator nk_flags() const noexcept { return value; } // NOLINT(google-explicit-constructor)
        /// As core's alignment flags (for nkx::label)
        [[nodiscard]] constexpr nkx::flags<nkx::align> as_align() const noexcept {
            return nkx::flags<nkx::align>(value & (nkx::detail::horizontal_align_mask | nkx::detail::vertical_align_mask));
        }
    };

    struct label_options {
        bool wrap{false};   ///< word-wrap within the cell (else one line)
        text_align align{}; ///< NK_TEXT_LEFT, NK_TEXT_CENTERED, NK_TEXT_RIGHT, or nkx::align::right and the like
    };

    /// A check box: true when it changed (`options`: tab_stop and disabled; is_default doesn't apply)
    NKX_UI_EXPORT nkx::widget_result checkbox(context& ui, std::string_view label, bool& value,
                                              const button_options& options = {});

    /// A radio button of a group sharing `selected`: true when it became the selected one
    NKX_UI_EXPORT nkx::widget_result radio(context& ui, std::string_view label, int& selected, int value,
                                           const button_options& options = {});

    /**
     * A radio button over any enum or integral type: `radio(ui, "&Easy", app.difficulty, difficulty::easy)`. The value
     * isn't deduced, so `radio(ui, "x", a_short, 3)` works.
     */
    template<typename T>
        requires(std::is_enum_v<T> ||
                 (std::integral<T> && !std::same_as<T, int> && !std::same_as<T, bool>))
    nkx::widget_result radio(context& ui, std::string_view label, T& selected, std::type_identity_t<T> value,
                             const button_options& options = {}) {
        int on = selected == value ? 1 : 0; // the int form over one bit: this button's
        nkx::widget_result r = radio(ui, label, on, 1, options);
        if (r.changed) {
            selected = value;
        }
        return r;
    }

    /// A text field, focusable by Tab (`name`: its identity in the window, e.g. its label)
    NKX_UI_EXPORT nkx::edit_result edit(context& ui, std::string_view name, std::string& text,
                                        const nkx::edit_options& options = {});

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

    struct combo_options {
        int visible_rows{8};   ///< the drop-down list's height, in rows (it scrolls past them)
        bool tab_stop{true}; ///< false: Tab passes it by (a click or its mnemonic still focuses it)
    };

    /**
     * A drop-down list (a combo box that only chooses): the chosen item in a box with a button; a click, Alt+Down
     * or F4 drops the list down, above every window (the popup layer draws it). Up and Down choose in the box
     * too. True when `selected` changed. The box is as tall as the painter says; the cell can be taller (a dialog
     * template's combo box counts its list).
     */
    NKX_UI_EXPORT nkx::widget_result combo_box(context& ui, std::string_view name, string_list items,
                                               int& selected, const combo_options& options = {});

    /**
     * An editable combo box (Windows' CBS_DROPDOWN): a text field (focusable as `name`) with a button dropping a
     * list of `items` down. Choosing an item puts it in the text; the button, Alt+Down or F4 drop the list (the item
     * the text matches highlighted); Up and Down step through the items into the text. True when `text` changed
     * (typed or chosen). The box is as tall as the painter's combo_height; the cell can be taller.
     */
    NKX_UI_EXPORT nkx::widget_result edit_combo(context& ui, std::string_view name, string_list items,
                                                std::string& text, const combo_options& options = {});

    /// The former order (docs/design/toolkit.md §15.7: the items before the value, as combo_box takes them)
    [[deprecated("use edit_combo(ui, name, items, text, options)")]]
    inline nkx::widget_result edit_combo(context& ui, std::string_view name, std::string& text, string_list items,
                                         const combo_options& options = {}) {
        return edit_combo(ui, name, items, text, options);
    }

    // ===========================================================================================================
    // Control painter: how the focusable controls look
    // ===========================================================================================================

    /// What a control painter is told
    struct control_view {
        struct nk_rect bounds{};
        /// With `&` marks. It may view a per-thread buffer (a formatted label): use it before formatting text of
        /// your own (core's multi-argument text, a formatted toolkit label)
        std::string_view text;
        bool hovered{false};
        bool pressed{false};    ///< held down over it
        bool focused{false};
        bool disabled{false};
        bool is_default{false}; ///< a button drawn as the default one
        bool checked{false};    ///< a check box or radio button that is on
        const struct nk_user_font* font{nullptr}; ///< the font in effect (the style's)
    };

    /// What a control painter is told to draw a drop-down list
    struct drop_list_view {
        struct nk_rect bounds{};              ///< the list, its border included
        std::span<const std::string> items;
        int first{0};                          ///< the first item shown
        int rows{0};                           ///< how many show
        int highlighted{-1};
        float row_height{0};
        const struct nk_user_font* font{nullptr};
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
            virtual void button(const nkx::canvas& c, const control_view& v) const;
            virtual void check_box(const nkx::canvas& c, const control_view& v) const;
            virtual void radio_button(const nkx::canvas& c, const control_view& v) const;
            virtual void label(const nkx::canvas& c, const control_view& v, const label_options& options) const;
            /// The style text fields get (Nuklear draws them: their text, cursor and selection)
            virtual void edit_style(struct nk_style_edit& style) const;
            /// Drawn over a text field, after it (a frame, a focus mark)
            virtual void edit_frame(const nkx::canvas& c, const control_view& v) const;
            /// A combo box's height for its font, and its rows' in the list
            [[nodiscard]] virtual float combo_height(const struct nk_user_font* font) const;
            [[nodiscard]] virtual float drop_row_height(const struct nk_user_font* font) const;
            /// A drop-down list's box (v.text: the chosen item; v.pressed: its list is down); `style`: the style in
            /// effect (the default draws with its combo and selectable colors)
            virtual void combo_box(const nkx::canvas& c, const control_view& v, const struct nk_style& style) const;
            /// Its list
            virtual void drop_list(const nkx::canvas& c, const drop_list_view& v, const struct nk_style& style) const;
            /// Where an editable combo box's text field goes in its `box` (the default: all but a square button at
            /// the right)
            [[nodiscard]] virtual struct nk_rect edit_combo_field(struct nk_rect box) const;
            /// An editable combo box, drawn over its text field (v.bounds: the box; v.pressed: its list is down): the
            /// default draws a frame and the button's arrow
            virtual void edit_combo(const nkx::canvas& c, const control_view& v, const struct nk_style& style) const;
    };

    [[nodiscard]] NKX_UI_EXPORT const control_painter& default_control_painter();
    /// The painter the focusable controls use (null: the default); it must outlive its use
    NKX_UI_EXPORT void set_control_painter(context& ui, const control_painter* painter);
}
