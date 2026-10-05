#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, as Windows 3.1 shows it: dialog units become pixels by the dialog font's base
 * units, the frame and caption are painted (wm::paint_dialog_frame), the controls are the toolkit's focusable ones
 * drawn by look::control_look, at their template rectangles, in Tab order (docs/design/win311_progman.md §12)
 *
 * The toolkit makes it modal (the windows under it get no input), focuses its first control, and gives it Enter and
 * Escape: Enter presses the focused button, else the default one; Escape is Cancel (IDCANCEL). The caption drags it
 * (with the halftone outline); its system menu has Move and Close.
 */

#include "look/theme.hh"
#include "res/ne_module.hh"
#include "wm/frame.hh"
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

    class dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs). `in_pixels`: the
            /// template's rectangles are pixels already (a layout made in code: message boxes)
            dialog_box(res::dialog_template tmpl, std::string name, bool in_pixels = false);

            /// Shows it, centered on the screen
            void open(const look::theme& t);
            void close() noexcept { m_open = false; }
            [[nodiscard]] bool is_open() const noexcept { return m_open; }

            void set_caption(std::string caption) { m_caption = std::move(caption); }
            /// A control's text (statics, buttons, text fields): the first control with `id`
            [[nodiscard]] std::string& text(std::uint16_t id);
            /// Sets the text of every control with `id` (templates repeat IDs: statics are often all 99 or -1)
            void set_text(std::uint16_t id, const std::string& text);
            [[nodiscard]] bool& checked(std::uint16_t id);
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
            };
            std::vector<control_state> m_controls;
            int m_radio{-1};            ///< the checked radio button's ID in its group (one group so far)
            // Dragging by the caption: the outline follows, the dialog moves on release
            bool m_dragging{false};
            struct nk_vec2 m_press{};
            wm::ipoint m_drag_start;
            wm::ipoint m_outline;
    };
}
