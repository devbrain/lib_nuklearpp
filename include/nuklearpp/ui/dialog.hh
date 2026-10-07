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

#include <nuklearpp/canvas.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/theme.hh>
#include <nuklearpp/ui/window.hh>

#include <nuklearpp_ui_export.h>

#include <array>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

namespace nkx::ui {
    // ===========================================================================================================
    // Modal windows and dialogs
    // ===========================================================================================================

    /// A modal is a framed window of kind dialog (window.hh): the window painter draws its frame
    struct modal_options {
        struct nk_vec2 size{320, 160}; ///< the outer size, when it opens
        std::string_view title{};  ///< default: the name
        bool closable{true};       ///< a close button, and Alt+F4 (they set `open` to false)
        bool movable{true};
        bool system_box{false};    ///< a system menu box (Move, Close)
        move_mode move{move_mode::live};
        std::optional<struct nk_vec2> position{}; ///< the top-left when it opens (else centered)
    };

    /// nkx_ui_modal and nkx_ui_dialog's scope
    class NKX_UI_EXPORT [[nodiscard]] modal {
        public:
            struct dialog_tag {};

            modal(context& ui, std::string_view name, bool& open, const modal_options& options = {});
            modal(dialog_tag, context& ui, std::string_view name, bool& open, const modal_options& options = {});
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
    };

    /// The window state of the modal or dialog named `name` in nkx_ui_modal or nkx_ui_dialog: where it is while open
    /// (read it to save it; set it while open to move it). It opens at its options' position, else centered
    [[nodiscard]] NKX_UI_EXPORT window_state& modal_state_of(context& ui, std::string_view name);

    /// In a dialog: Enter this frame, unless a focused button took it (for dialogs that lay out their own buttons)
    [[nodiscard]] NKX_UI_EXPORT bool dialog_enter(context& ui);
    /// In a dialog: Escape this frame (its cancel)
    [[nodiscard]] NKX_UI_EXPORT bool dialog_escape(const context& ui);

    struct dialog_buttons_options {
        int default_index{0};      ///< Enter presses it (-1: none)
        int cancel_index{-1};      ///< Escape presses it (-1: none)
        float button_width{0};     ///< 0: the widest label's, at least 80
        float button_height{0};    ///< 0: from the font and the button style
        /// Disabled buttons, a bit each (bit i: button i): `1u << 0` disables OK until the input is valid, leaving
        /// Cancel and Escape. Enter and Escape don't answer for a disabled button
        std::uint32_t disabled{0};
    };

    /**
     * A row of buttons centered in the dialog: the index of the one pressed this frame (by a click, Enter for the
     * default, Escape for the cancel button), or -1. Inside nkx_ui_dialog.
     */
    [[nodiscard]] NKX_UI_EXPORT int dialog_buttons(context& ui, string_list labels,
                                                   const dialog_buttons_options& options = {});

    // ===========================================================================================================
    // Message boxes
    // ===========================================================================================================

    enum class icon : std::uint8_t { none, info, question, warning, error };
    enum class buttons : std::uint8_t { ok, ok_cancel, yes_no, yes_no_cancel, retry_cancel };
    enum class answer : std::uint8_t { ok, cancel, yes, no, retry };

    struct message_box_options {
        std::string_view title{};
        icon symbol{icon::none};
        buttons choice{buttons::ok};
    };

    /**
     * A message box while the application keeps asking: empty while it is open, the button pressed in the frame
     * it is pressed (then stop calling). Enter presses the first button; Escape presses Cancel, else No, else a
     * lone OK. At the frame's top level.
     *
     * @code
     * if (asking) {
     *     if (auto a = nkx::ui::message_box(ui, "delete", "Delete the group \"Main\"?",
     *                                       {.title = "Delete", .symbol = nkx::ui::icon::warning,
     *                                        .choice = nkx::ui::buttons::yes_no})) {
     *         if (*a == nkx::ui::answer::yes) remove_main();
     *         asking = false;
     *     }
     * }
     * @endcode
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<answer> message_box(context& ui, std::string_view id, std::string_view text,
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

    /// How message boxes look beyond core widgets (their text and buttons are labels and buttons)
    class NKX_UI_EXPORT message_box_painter {
        public:
            virtual ~message_box_painter();
            [[nodiscard]] virtual message_box_metrics metrics(const resolved_theme& theme,
                                                              const struct nk_user_font* font) const = 0;
            virtual void icon(const nkx::canvas& c, struct nk_rect bounds, ui::icon symbol,
                              const resolved_theme& theme) const = 0;
    };

    /// The default: vector icons in the theme's info, warning and error colors
    [[nodiscard]] NKX_UI_EXPORT const message_box_painter& default_message_box_painter();

    /// The painter message boxes use (null: the default); it must outlive its use
    NKX_UI_EXPORT void set_message_box_painter(context& ui, const message_box_painter* painter);

    /// The lines `text` wraps to at `max_width` (at spaces; '\n' breaks a line)
    [[nodiscard]] NKX_UI_EXPORT std::vector<std::string_view> wrap_text(const struct nk_user_font* font,
                                                                      std::string_view text, float max_width);
}

/**
 * @brief A modal window while `open` (a bool): the top modal gets all input. Escape or its close button sets
 * `open` to false. At the frame's top level.
 *
 * Form: `nkx_ui_modal(ui, "Delete", open, {.size = {320, 140}}) { ...widgets... }`
 */
#define nkx_ui_modal(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::modal, nkx_ui_modal_, toolkit, __VA_ARGS__)

/**
 * @brief A dialog: a modal window whose nkx::ui::dialog_buttons take Enter (default) and Escape (cancel); the
 * application closes it (`open = false`) when it has its answer.
 *
 * Form: `nkx_ui_dialog(ui, "Properties", open, {.size = {360, 220}}) { ...widgets...; dialog_buttons(...) }`
 */
#define nkx_ui_dialog(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::dialog, nkx_ui_dialog_, toolkit, __VA_ARGS__)
