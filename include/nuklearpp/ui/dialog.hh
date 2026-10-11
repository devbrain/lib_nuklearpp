#pragma once

/**
 * @file dialog.hh
 * @brief Modal windows, dialogs and message boxes (docs/design/toolkit.md §5.3)
 *
 * A modal window gets the mouse and keyboard while it is open: windows under it see no clicks, no wheel and no
 * hover (the toolkit masks the input for them; no read-only flags). Toolkit popups opened from it (menus,
 * application popups) stay live above it. Modals belong at the frame's top level, after the windows. Escape
 * reaches the top modal through nkx::ui::context::key_escape.
 */

#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/theme.hh>
#include <nuklearpp/ui/window.hh>

#include <nuklearpp_ui_export.h>

#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace nkx::ui {
    // ===========================================================================================================
    // Modal windows and dialogs
    // ===========================================================================================================

    /// A modal is a framed window of kind dialog (window.hh): the window painter draws its frame
    struct modal_options {
        nkx::size size{320, 160}; ///< the outer size, when it opens
        /// The client area's size instead, the painter's frame added around it (outer_size: §29.5)
        nkx::optional<nkx::size> client_size{};
        std::string_view title{};  ///< default: the name
        bool closable{true};       ///< a close button, Alt+F4 and Escape (they set `open` to false). A dialog's Escape
                                   ///< is its cancel button (dialog_buttons, dialog_escape), closable or not; when
                                   ///< nothing answers it, it closes a closable dialog (§31.8)
        bool movable{true};
        bool system_box{false};    ///< a system menu box (Move, Close)
        move_mode move{move_mode::live};
        nkx::optional<nkx::point> position{}; ///< the top-left when it opens (else centered)
    };

    /// nkx_ui_modal and nkx_ui_dialog's scope
    class NKX_UI_EXPORT [[nodiscard]] modal {
        public:
            struct dialog_tag {};

            /// While `open` (the caller's flag)
            modal(context& ui, std::string_view name, bool& open, const modal_options& options = {});
            /// While open_modal(ui, name) has it open (the toolkit's flag)
            modal(context& ui, std::string_view name, const modal_options& options = {});
            modal(dialog_tag, context& ui, std::string_view name, bool& open, const modal_options& options = {});
            modal(dialog_tag, context& ui, std::string_view name, const modal_options& options = {});
            ~modal();
            modal(const modal&) = delete;
            modal& operator=(const modal&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            void begin(std::string_view name, bool& open, const modal_options& options, bool dialog);

            context& m_ui;
            bool m_begun{false};
            bool m_pushed{false};
            bool m_shown{false};
            std::uint64_t m_id{0};
            bool* m_closes_on_escape{nullptr}; ///< a closable dialog's flag: Escape nothing answered closes it
            /// Opened this frame: the frame's clicks (the one that opened it) are hidden from its content
            bool m_hushed{false};
            std::array<struct nk_mouse_button, NK_BUTTON_MAX> m_saved_buttons{};
    };

    /// nkx_ui_dialog's scope: a modal whose dialog_buttons take Enter and Escape (the form without a tag)
    class [[nodiscard]] dialog : public modal {
        public:
            dialog(context& ui, std::string_view name, bool& open, const modal_options& options = {})
                : modal(dialog_tag{}, ui, name, open, options) {
            }
            dialog(context& ui, std::string_view name, const modal_options& options = {})
                : modal(dialog_tag{}, ui, name, options) {
            }
    };

    /// Opens modal or dialog `name` built in the name form (nkx_ui_modal or nkx_ui_dialog without a bool); it shows
    /// from the next time it is built, and stays open until it is closed, built or not. Popups open the same way
    /// (open_popup). The name form and the bool form are separate: build a name one way
    NKX_UI_EXPORT void open_modal(context& ui, std::string_view name);
    /// Closes modal or dialog `name` (the name form); its close button and Escape (a modal's) do too
    NKX_UI_EXPORT void close_modal(context& ui, std::string_view name);
    /// Modal or dialog `name` (the name form) is open
    [[nodiscard]] NKX_UI_EXPORT bool is_modal_open(const context& ui, std::string_view name);

    /// The window state of the modal or dialog named `name` in nkx_ui_modal or nkx_ui_dialog: where it is while open
    /// (read it to save it; set it while open to move it). It opens at its options' position, else centered
    [[nodiscard]] NKX_UI_EXPORT window_state& modal_state_of(context& ui, std::string_view name);

    /// In a dialog: Enter this frame, unless a focused button took it (for dialogs that lay out their own buttons)
    [[nodiscard]] NKX_UI_EXPORT bool dialog_enter(context& ui);
    /// In a dialog: Escape this frame (its cancel), then used up, as dialog_enter uses Enter up
    [[nodiscard]] NKX_UI_EXPORT bool dialog_escape(context& ui);

    /// dialog_buttons_options: no button (no default, no cancel button)
    inline constexpr int no_button = -1;
    /// dialog_buttons_options: the last button
    inline constexpr int last_button = -2;

    struct dialog_buttons_options {
        int default_index{0};             ///< Enter presses it (no_button: none)
        int cancel_index{last_button};    ///< Escape presses it (no_button: none, §31.8)
        float button_width{0};     ///< 0: the widest label's, at least 80
        float button_height{0};    ///< 0: from the font and the button style
    };

    /**
     * A row of buttons centered in the dialog: the index of the one pressed this frame (by a click, Enter for the
     * default, Escape for the cancel button), if any. Inside nkx_ui_dialog.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui, string_list labels,
                                                   const dialog_buttons_options& options = {});

    /// A dialog button with its own state: `{"OK", !valid}` is grayed until the input is valid (§32.6)
    struct dialog_button {
        std::string_view label;
        bool disabled{false};
    };

    /// The same with buttons that may be disabled: `dialog_buttons(ui, {{"OK", !valid}, {"Cancel"}})`. Enter and
    /// Escape don't answer for a disabled button
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui, std::span<const dialog_button> buttons,
                                                   const dialog_buttons_options& options = {});
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui,
                                                   std::initializer_list<dialog_button> buttons,
                                                   const dialog_buttons_options& options = {});

    // ===========================================================================================================
    // Message boxes
    // ===========================================================================================================

    enum class message_icon : std::uint8_t { none, info, question, warning, error };
    enum class message_buttons : std::uint8_t { ok, ok_cancel, yes_no, yes_no_cancel, retry_cancel };
    enum class message_answer : std::uint8_t { ok, cancel, yes, no, retry };

    struct message_box_options {
        std::string_view title{};
        message_icon icon{message_icon::none};
        message_buttons buttons{message_buttons::ok};
    };

    /**
     * A message box while the application keeps asking: empty while it is open, the button pressed in the frame
     * it is pressed (then stop calling). Enter presses the first button; Escape presses Cancel, else No, else a
     * lone OK. At the frame's top level.
     *
     * @code
     * if (asking) {
     *     if (auto a = nkx::ui::message_box(ui, "delete", "Delete the group \"Main\"?",
     *                                       {.title = "Delete", .icon = nkx::ui::message_icon::warning,
     *                                        .buttons = nkx::ui::message_buttons::yes_no})) {
     *         if (*a == nkx::ui::message_answer::yes) remove_main();
     *         asking = false;
     *     }
     * }
     * @endcode
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<message_answer> message_box(context& ui, std::string_view name, std::string_view text,
                                                                  const message_box_options& options = {});

    /// What a message box's layout needs from its look
    struct message_box_metrics {
        float icon_size{32};
        float margin{12};          ///< around the icon, the text and the buttons
        float max_text_width{360}; ///< text wraps at it
        float button_width{80};    ///< at least
        float button_height{0};    ///< 0: from the font and the button style
        float line_height{0};      ///< 0: the font's height
    };

    /// How message boxes look beyond core widgets (their text and buttons are labels and buttons). Each method has the
    /// default look, so a painter overrides only what it changes (docs/design/toolkit.md §21.6)
    class NKX_UI_EXPORT message_box_painter {
        public:
            virtual ~message_box_painter();
            /// The sizes, for the theme and the font in effect. By default: from the font's height
            [[nodiscard]] virtual message_box_metrics metrics(const resolved_theme& theme, font_ref font) const;
            /// The icon in `bounds`. By default: vector icons in the theme's info, warning and error colors
            virtual void icon(const nkx::canvas& c, nkx::rect bounds, message_icon symbol,
                              const resolved_theme& theme) const;
    };

    /// The default painter (message_box_painter's own methods)
    [[nodiscard]] NKX_UI_EXPORT const message_box_painter& default_message_box_painter();


}

/**
 * @brief A modal window while `open` (a bool), or, without one, while nkx::ui::open_modal has it open: the top modal
 * gets all input. Escape or its close button sets `open` to false (closes it). At the frame's top level.
 *
 * Forms: `nkx_ui_modal(ui, "Delete", open, {.size = {320, 140}}) { ...widgets... }`;
 * `nkx_ui_modal(ui, "Delete", {.size = {320, 140}}) { ... }` after `nkx::ui::open_modal(ui, "Delete")`
 */
#define nkx_ui_modal(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::modal, nkx_ui_modal_, toolkit, __VA_ARGS__)

/**
 * @brief A dialog: a modal window whose nkx::ui::dialog_buttons take Enter (default) and Escape (cancel); the
 * application closes it (`open = false`, or nkx::ui::close_modal) when it has its answer.
 *
 * Forms: `nkx_ui_dialog(ui, "Properties", open, {.size = {360, 220}}) { ...widgets...; dialog_buttons(...) }`;
 * `nkx_ui_dialog(ui, "Properties", {.size = {360, 220}}) { ... }` after `nkx::ui::open_modal(ui, "Properties")`
 */
#define nkx_ui_dialog(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::dialog, nkx_ui_dialog_, toolkit, __VA_ARGS__)
