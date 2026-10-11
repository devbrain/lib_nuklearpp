#pragma once

/**
 * @file dialog.hh
 * @brief Modal windows, dialogs and message boxes.
 *
 * A modal window gets the mouse and keyboard while it is open: windows under it see no clicks, no wheel and no
 * hover (the toolkit masks their input rather than marking them read-only). Toolkit popups opened from it (menus,
 * application popups) stay live above it; application popups opened before it close when it opens. The modals shown
 * in a frame form a stack in the order they are built, the last on top, and come forward at the frame's end. A
 * modal opened in a frame doesn't get that frame's clicks, so the click that opened it can't press one of its
 * buttons.
 *
 * Modals are framed windows of frame_kind::dialog (the window painter draws them), centered in the work area when
 * they open unless given a position, then where the user moves them. They belong at the frame's top level, after
 * the windows. Escape reaches the top modal through context::key_escape(); Enter presses a dialog's default button
 * or a message box's first, in the top modal only.
 *
 * @code
 * nkx_ui_dialog(ui, "Properties", properties_open, {.size = {360, 220}}) {
 *     // ...widgets...
 *     if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"})) {
 *         if (*b == 0) apply();
 *         properties_open = false;
 *     }
 * }
 * @endcode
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

    /// A modal's or a dialog's options. A modal is a framed window of frame_kind::dialog: the window painter draws
    /// its frame.
    struct modal_options {
        nkx::size size{320, 160}; ///< The outer size when it opens (pixels).
        /// The client area's size instead of `size`: the painter's frame is added around it (outer_size()).
        nkx::optional<nkx::size> client_size{};
        std::string_view title{};  ///< The caption's text; empty: the name.
        /**
         * A close button, Alt+F4 and Escape close it (they set `open` to false). A dialog's Escape is its cancel
         * button (dialog_buttons(), dialog_escape()), closable or not; when nothing in the dialog answers Escape, it
         * closes a closable dialog. A modal that isn't closable ignores Escape.
         */
        bool closable{true};
        bool movable{true};        ///< The caption drags it.
        bool system_box{false};    ///< A system menu box (Move, Close).
        move_mode move{move_mode::live}; ///< How a move follows the mouse.
        nkx::optional<nkx::point> position{}; ///< The top left when it opens (screen coordinates); default: centered.
        /// The control focused when it opens, as set_focus() takes it (see window_options::initial_focus).
        id initial_focus{};
    };

    /**
     * @brief nkx_ui_modal's scope (and the base of nkx_ui_dialog's): the modal window is begun when made, if it is
     * open, and ended when destroyed; it tests true while its content is to be built.
     *
     * Use it at the frame's top level (a debug check fails otherwise, and in release builds nothing is built). Its
     * window state is kept by the toolkit under the name (modal_state_of()). Closing it (its close button, Alt+F4,
     * the system menu's Close, or Escape on a closable modal) sets its open flag to false; the content isn't built
     * in that frame.
     */
    class NKX_UI_EXPORT [[nodiscard]] modal {
        public:
            /// Selects the dialog behavior in modal's constructors (Escape is the dialog's cancel button).
            struct dialog_tag {};

            /**
             * @brief A modal shown while the caller's flag is true.
             * @param ui The toolkit context.
             * @param name The modal's name: its identity (application-wide), and its title by default.
             * @param[in,out] open Whether it is open; set to false when it closes.
             * @param options Its options.
             */
            modal(context& ui, std::string_view name, bool& open, const modal_options& options = {});
            /**
             * @brief A modal shown while the toolkit's flag for `name` is set (open_modal(), close_modal()).
             * @param ui The toolkit context.
             * @param name The modal's name.
             * @param options Its options.
             */
            modal(context& ui, std::string_view name, const modal_options& options = {});
            /**
             * @brief As modal(context&, std::string_view, bool&, const modal_options&), with a dialog's behavior
             * (selected by the dialog_tag argument).
             * @param ui The toolkit context.
             * @param name The dialog's name.
             * @param[in,out] open Whether it is open.
             * @param options Its options.
             */
            modal(dialog_tag, context& ui, std::string_view name, bool& open, const modal_options& options = {});
            /**
             * @brief As modal(context&, std::string_view, const modal_options&), with a dialog's behavior (selected
             * by the dialog_tag argument).
             * @param ui The toolkit context.
             * @param name The dialog's name.
             * @param options Its options.
             */
            modal(dialog_tag, context& ui, std::string_view name, const modal_options& options = {});
            /// Ends the modal; a closable dialog whose Escape nothing answered closes here.
            ~modal();
            modal(const modal&) = delete;
            modal& operator=(const modal&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the modal's content is to be built: it is open and shown.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            void begin(std::string_view name, bool& open, const modal_options& options, bool dialog);

            context& m_ui;
            bool m_begun{false};
            bool m_pushed{false};
            bool m_shown{false};
            std::uint64_t m_id{0};
            bool* m_closes_on_escape{nullptr}; ///< A closable dialog's flag: Escape that nothing answered closes it.
            /// Opened this frame: the frame's clicks (the one that opened it) are hidden from its content.
            bool m_hushed{false};
            std::array<struct nk_mouse_button, NK_BUTTON_MAX> m_saved_buttons{};
    };

    /// nkx_ui_dialog's scope: a modal whose dialog_buttons() take Enter (the default button) and Escape (the cancel
    /// button).
    class [[nodiscard]] dialog : public modal {
        public:
            /**
             * @brief A dialog shown while the caller's flag is true.
             * @param ui The toolkit context.
             * @param name The dialog's name: its identity (application-wide), and its title by default.
             * @param[in,out] open Whether it is open; set to false when it closes.
             * @param options Its options.
             */
            dialog(context& ui, std::string_view name, bool& open, const modal_options& options = {})
                : modal(dialog_tag{}, ui, name, open, options) {
            }
            /**
             * @brief A dialog shown while the toolkit's flag for `name` is set (open_modal(), close_modal()).
             * @param ui The toolkit context.
             * @param name The dialog's name.
             * @param options Its options.
             */
            dialog(context& ui, std::string_view name, const modal_options& options = {})
                : modal(dialog_tag{}, ui, name, options) {
            }
    };

    /**
     * @brief Opens a modal or dialog built in the name form (nkx_ui_modal or nkx_ui_dialog without a bool).
     *
     * It shows from the next time it is built and stays open until it is closed, whether it is built or not, as
     * popups do (open_popup()). The name form and the bool form keep separate flags: build a name one way only.
     *
     * @param ui The toolkit context.
     * @param name The modal's name.
     */
    NKX_UI_EXPORT void open_modal(context& ui, std::string_view name);
    /**
     * @brief Closes a modal or dialog of the name form; its close button and a closable modal's Escape do too.
     * @param ui The toolkit context.
     * @param name The modal's name.
     */
    NKX_UI_EXPORT void close_modal(context& ui, std::string_view name);
    /**
     * @brief Whether a modal or dialog of the name form is open.
     * @param ui The toolkit context.
     * @param name The modal's name.
     * @return True between open_modal() and its closing.
     */
    [[nodiscard]] NKX_UI_EXPORT bool is_modal_open(const context& ui, std::string_view name);

    /**
     * @brief The window state of the modal or dialog named `name` (either form), pinned in the context.
     *
     * While it is open, `bounds` is where it is: read it to save it, set it to move it. Each time it opens, it is
     * placed afresh at its options' position, else centered in the work area.
     *
     * @param ui The toolkit context.
     * @param name The modal's name.
     * @return The state; the reference stays valid while the context lives.
     */
    [[nodiscard]] NKX_UI_EXPORT window_state& modal_state_of(context& ui, std::string_view name);

    /**
     * @brief In a dialog that lays out its own buttons: whether Enter was pressed this frame (and takes it).
     * @param ui The toolkit context.
     * @return True if the dialog being built is the top modal and Enter wasn't taken (by a focused button, an open
     * combo).
     */
    [[nodiscard]] NKX_UI_EXPORT bool dialog_enter(context& ui);
    /**
     * @brief In a dialog that lays out its own buttons: whether Escape was pressed for it this frame (its cancel).
     *
     * Escape is then used up, as dialog_enter() uses Enter up, so the dialog doesn't also close by it.
     *
     * @param ui The toolkit context.
     * @return True if Escape reached the dialog being built.
     */
    [[nodiscard]] NKX_UI_EXPORT bool dialog_escape(context& ui);

    /// For dialog_buttons_options' indexes: no button (no default button, or no cancel button).
    inline constexpr int no_button = -1;
    /// For dialog_buttons_options' indexes: the last button.
    inline constexpr int last_button = -2;

    /// dialog_buttons()' options.
    struct dialog_buttons_options {
        /// The default button, which Enter presses and which is drawn as the default (no_button: none).
        int default_index{0};
        /// The cancel button, which Escape presses (no_button: none; Escape then closes a closable dialog).
        int cancel_index{last_button};
        float button_width{0};     ///< Each button's width (pixels); 0: the widest label's, at least 80.
        float button_height{0};    ///< Each button's height (pixels); 0: from the font and the button style.
    };

    /**
     * @brief A row of buttons centered in the dialog being built.
     *
     * A click presses a button, and so do its mnemonic and Space or Enter when it has the focus. Enter presses the
     * default button and Escape the cancel button, in the top modal only, unless that button is disabled (or the row
     * is inside nkx_disabled). Escape for a disabled cancel button is used up and does nothing: the dialog doesn't
     * close.
     *
     * @param ui The toolkit context.
     * @param labels The buttons' labels, with `&` mnemonics.
     * @param options Which buttons Enter and Escape press, and the buttons' size.
     * @return The index of the button pressed this frame, if any.
     * @pre Inside nkx_ui_dialog (a debug check fails outside any window); an index in `options` is a button's,
     * last_button or no_button (a debug check; in release builds an index past the buttons means no button).
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui, string_list labels,
                                                   const dialog_buttons_options& options = {});

    /// A dialog button with its own state: `{"OK", !valid}` is grayed until the input is valid.
    struct dialog_button {
        std::string_view label; ///< The label, with its `&` mnemonic.
        bool disabled{false};   ///< Grayed: it can't be pressed, and Enter and Escape don't answer for it.
    };

    /**
     * @brief As dialog_buttons(context&, string_list, const dialog_buttons_options&), with buttons that may be
     * disabled: `dialog_buttons(ui, {{"OK", !valid}, {"Cancel"}})`.
     * @param ui The toolkit context.
     * @param buttons The buttons.
     * @param options Which buttons Enter and Escape press, and the buttons' size.
     * @return The index of the button pressed this frame, if any.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui, std::span<const dialog_button> buttons,
                                                   const dialog_buttons_options& options = {});
    /**
     * @brief As above, for a braced list of buttons.
     * @param ui The toolkit context.
     * @param buttons The buttons.
     * @param options Which buttons Enter and Escape press, and the buttons' size.
     * @return The index of the button pressed this frame, if any.
     */
    [[nodiscard]] NKX_UI_EXPORT std::optional<int> dialog_buttons(context& ui,
                                                   std::initializer_list<dialog_button> buttons,
                                                   const dialog_buttons_options& options = {});

    // ===========================================================================================================
    // Message boxes
    // ===========================================================================================================

    /// A message box's icon, drawn by the message_box_painter: `none`, `info`, `question`, `warning` or `error`.
    enum class message_icon : std::uint8_t { none, info, question, warning, error };
    /**
     * @brief A message box's buttons: `ok` (OK), `ok_cancel` (OK, Cancel), `yes_no` (Yes, No), `yes_no_cancel` (Yes,
     * No, Cancel) or `retry_cancel` (Retry, Cancel). Yes, No and Retry have mnemonics, as in Windows; OK and Cancel
     * have none.
     */
    enum class message_buttons : std::uint8_t { ok, ok_cancel, yes_no, yes_no_cancel, retry_cancel };
    /// The button a message box was answered with: `ok`, `cancel`, `yes`, `no` or `retry`.
    enum class message_answer : std::uint8_t { ok, cancel, yes, no, retry };

    /// message_box()'s options.
    struct message_box_options {
        std::string_view title{};                     ///< The caption's text; default: empty.
        message_icon icon{message_icon::none};        ///< The icon left of the text.
        message_buttons buttons{message_buttons::ok}; ///< The buttons.
    };

    /**
     * @brief A message box, shown while the application keeps calling: an icon, the text wrapped beside it, and a
     * centered row of buttons, the window sized to fit.
     *
     * Call it every frame while asking. Enter presses the first button (drawn as the default); Escape presses
     * Cancel, else No, else a lone OK. It has no close button. Use it at the frame's top level, as other modals.
     *
     * @param ui The toolkit context.
     * @param name The box's name (its identity, apart from the modals' names).
     * @param text The message; it wraps at message_box_metrics::max_text_width.
     * @param options Its title, icon and buttons.
     * @return Empty while it is open; the answer in the frame a button is pressed (then stop calling).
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

    /// What a message box's layout needs from its look (pixels).
    struct message_box_metrics {
        float icon_size{32};       ///< The icon's width and height.
        float margin{12};          ///< Around the icon, the text and the buttons.
        float max_text_width{360}; ///< The text wraps at this width.
        float button_width{80};    ///< The buttons' smallest width (never under 80).
        float button_height{0};    ///< 0: from the font and the button style.
        float line_height{0};      ///< 0: the font's height plus 2.
    };

    /**
     * @brief How message boxes look beyond core widgets (their text and buttons are labels and buttons).
     *
     * Each method has the default look, so a painter overrides only what it changes. Install one with
     * context::set_message_box_painter().
     */
    class NKX_UI_EXPORT message_box_painter {
        public:
            virtual ~message_box_painter();
            /**
             * @brief The sizes, for the theme and the font in effect. By default: derived from the font's height.
             * @param theme The resolved theme.
             * @param font The message box's font.
             * @return The metrics.
             */
            [[nodiscard]] virtual message_box_metrics metrics(const resolved_theme& theme, font_ref font) const;
            /**
             * @brief Draws the icon. By default: vector icons in the theme's info, warning and error colors.
             * @param c The canvas to draw on.
             * @param bounds The icon's square (screen coordinates).
             * @param symbol Which icon; never message_icon::none.
             * @param theme The resolved theme.
             */
            virtual void icon(const nkx::canvas& c, nkx::rect bounds, message_icon symbol,
                              const resolved_theme& theme) const;
    };

    /// Returns the default painter (message_box_painter's own methods); it lives as long as the program.
    [[nodiscard]] NKX_UI_EXPORT const message_box_painter& default_message_box_painter();


}

/**
 * @brief A modal window, shown while `open` (the caller's bool) is true or, in the form without one, while
 * nkx::ui::open_modal() has it open. The top modal gets all input; its body builds the content.
 *
 * Escape (when closable), its close button or Alt+F4 sets `open` to false (closes it). Use it at the frame's top
 * level, after the windows. The arguments after the context are those of nkx::ui::modal's constructors without the
 * tag.
 *
 * @code
 * nkx_ui_modal(ui, "Delete", delete_open, {.size = {320, 140}}) { ...widgets... }
 *
 * nkx::ui::open_modal(ui, "About");                                    // somewhere, once
 * nkx_ui_modal(ui, "About", {.size = {320, 140}}) { ... }              // every frame
 * @endcode
 */
#define nkx_ui_modal(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::modal, nkx_ui_modal_, toolkit, __VA_ARGS__)

/**
 * @brief A dialog: a modal window whose nkx::ui::dialog_buttons() take Enter (the default button) and Escape (the
 * cancel button); the application closes it (`open = false`, or nkx::ui::close_modal()) when it has its answer.
 *
 * Escape that no button answers closes a closable dialog. The forms are nkx_ui_modal's.
 *
 * @code
 * nkx_ui_dialog(ui, "Properties", properties_open, {.size = {360, 220}, .initial_focus = "name"}) {
 *     // ...widgets...
 *     if (const auto b = nkx::ui::dialog_buttons(ui, {{"OK", !valid}, {"Cancel"}})) {
 *         if (*b == 0) apply();
 *         properties_open = false;
 *     }
 * }
 * nkx_ui_dialog(ui, "Find", {.client_size = {300, 90}}) { ... } // after nkx::ui::open_modal(ui, "Find")
 * @endcode
 */
#define nkx_ui_dialog(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::dialog, nkx_ui_dialog_, toolkit, __VA_ARGS__)
