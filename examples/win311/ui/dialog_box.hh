#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, as Windows 3.1 shows it: dialog units become pixels by the dialog font's base
 * units, the frame and caption are painted (wm::paint_dialog_frame), the controls are the toolkit's focusable ones
 * drawn by look::control_look, at their template rectangles, in Tab order (docs/design/win311_progman.md §12)
 *
 * The toolkit makes it modal (the windows under it get no input), focuses its first control, and gives it Enter and
 * Escape: Enter presses the focused button, else the default one; Escape is Cancel (IDCANCEL). It runs the frame too
 * (a framed window of kind dialog, painted by wm::window_look): the caption drags a halftone outline, the system
 * menu has Move and Close, Alt+F4 closes.
 */

#include "look/theme.hh"
#include "res/ne_module.hh"
#include "wm/frame.hh"
#include "wm/scrollbar.hh"
#include "wm/window.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <cstdint>
#include <vector>
#include <optional>
#include <string>

namespace win311::ui {
    using look::irect;

    inline constexpr std::uint16_t id_ok = 1;
    inline constexpr std::uint16_t id_cancel = 2;

    /// A list box's row
    struct list_row {
        std::string text;
        const nkx::sdlpp::texture* icon{nullptr}; ///< 16 x 16, before the text (a directory's folder)
        int indent{0};                            ///< pixels, before the icon
    };

    class dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs). `in_pixels`: the
            /// template's rectangles are pixels already (a layout made in code: message boxes)
            dialog_box(res::dialog_template tmpl, std::string name, bool in_pixels = false);

            /// Shows it: where its template puts it, relative to `owner_client` (the owner's client area's top-left on
            /// the screen), kept on the screen; a template at 0, 0, or no owner: centered on the screen
            void open(const look::theme& t, std::optional<wm::ipoint> owner_client = std::nullopt);
            void close() noexcept { m_open = false; }
            [[nodiscard]] bool is_open() const noexcept { return m_open; }

            void set_caption(std::string caption) { m_caption = std::move(caption); }
            /// A control's text (statics, buttons, text fields): the first control with `id`
            [[nodiscard]] std::string& text(std::uint16_t id);
            /// Sets the text of every control with `id` (templates repeat IDs: statics are often all 99 or -1)
            void set_text(std::uint16_t id, const std::string& text);
            [[nodiscard]] bool& checked(std::uint16_t id);
            /// A multicolumn owner-drawn list box's icons (Change Icon's): they must outlive their use
            void set_icons(std::uint16_t id, std::vector<const nkx::sdlpp::texture*> icons);
            /// A list box's rows (its selection: selected(id)); `run` returns the list box's ID when one is
            /// double-clicked or Enter is pressed on it
            void set_rows(std::uint16_t id, std::vector<list_row> rows);
            /// A combo box's items, and its chosen one (-1: none)
            void set_items(std::uint16_t id, std::vector<std::string> items);
            [[nodiscard]] int& selected(std::uint16_t id);
            /// The radio button on (its ID; one group of radio buttons), or -1
            void set_radio(int id) noexcept { m_radio = id; }
            [[nodiscard]] int radio() const noexcept { return m_radio; }
            /// The picture of icon controls (SS_ICON) with `id`; it must outlive the dialog's frames
            void set_icon(std::uint16_t id, const nkx::sdlpp::texture* icon);
            void set_hidden(std::uint16_t id, bool hidden);

            /**
             * Builds the dialog for this frame (at the frame's top level, after the windows): the ID of the button
             * pressed (IDOK on Enter with no other default, IDCANCEL on Escape or Close), or nullopt
             */
            std::optional<std::uint16_t> run(nkx::ui::context& ui, const look::theme& t);

            /// A dialog-unit rectangle in pixels (relative to the client area), as Windows rounds them (MulDiv)
            [[nodiscard]] irect to_pixels(int x, int y, int w, int h) const;

        private:
            struct control_state;
            /// Program Manager's shortcut key field (the template's "pmhotkey" control)
            void hotkey(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, std::string& text);
            /// A list box: rows (an icon, an indent), the vertical scroll bar; true on a double click or Enter
            /// `integral`: shrunk to whole rows (no LBS_NOINTEGRALHEIGHT), as Windows does
            bool list_box(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, control_state& state,
                          bool integral);
            /// A multicolumn owner-drawn list box of icons, one row, a horizontal scroll bar; true on a double click
            bool icon_list(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, control_state& state);

            res::dialog_template m_template;
            std::string m_name;
            std::string m_caption;
            bool m_open{false};
            bool m_in_pixels{false};
            int m_base_x{7};
            int m_base_y{13};
            wm::ipoint m_at;            ///< the frame's top-left on the screen
            int m_client_w{0};
            int m_client_h{0};
            /// Each control's state, in template order
            struct control_state {
                std::string text;
                bool checked{false};
                bool hidden{false};
                const nkx::sdlpp::texture* icon{nullptr};
                std::vector<std::string> items; ///< a combo box's
                int selected{0};                ///< a combo box's or an icon list's
                std::vector<const nkx::sdlpp::texture*> icons; ///< an icon list's
                nkx::ui::scrollbar_state bar{nkx::ui::scroll_axis::horizontal};
                std::vector<list_row> rows;     ///< a list box's
                nkx::ui::scrollbar_state vbar{nkx::ui::scroll_axis::vertical};
            };
            std::vector<control_state> m_controls;
            int m_radio{-1};            ///< the checked radio button's ID in its group (one group so far)
    };
}
