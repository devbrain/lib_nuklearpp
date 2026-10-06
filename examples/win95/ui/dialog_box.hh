#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, as Windows 95 shows it: dialog units become pixels by MS Sans Serif 8's base
 * units, the frame and caption are look::window_look's, the controls the toolkit's focusable ones drawn by
 * look::control_look, at their template rectangles, in Tab order
 *
 * The toolkit makes it modal, focuses its first control, and gives it Enter (the default button) and Escape
 * (Cancel); the caption drags an outline and the close button cancels.
 */

#include "look/paint.hh"
#include "look/theme.hh"
#include "res/installation.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace win95::ui {
    using look::irect;

    inline constexpr std::uint16_t id_ok = 1;
    inline constexpr std::uint16_t id_cancel = 2;

    class dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs)
            dialog_box(wincommon::res::dialog_template tmpl, std::string name);

            /// Shows it: centered on the screen (DS_CENTER, or a template at 0, 0), else at the template's position
            /// from `owner` (a screen point: the owner's client area), kept on the screen
            void open(const look::theme& t, std::optional<look::irect> owner = std::nullopt);
            void close() noexcept { m_open = false; }
            [[nodiscard]] bool is_open() const noexcept { return m_open; }
            /// Its outer rectangle, once open
            [[nodiscard]] irect bounds() const noexcept { return m_bounds; }
            /// Moves it (its outer top-left), before it is built
            void move_to(int x, int y) noexcept;

            void set_caption(std::string caption) { m_caption = std::move(caption); }
            [[nodiscard]] const std::string& caption() const noexcept { return m_caption; }
            /// A control's text (statics, buttons, text fields, an editable combo box's field): the first with `id`
            [[nodiscard]] std::string& text(std::uint16_t id);
            /// Sets the text of every control with `id`
            void set_text(std::uint16_t id, const std::string& text);
            [[nodiscard]] bool& checked(std::uint16_t id);
            /// A combo box's items (an editable one's history), and a list's chosen one (-1: none)
            void set_items(std::uint16_t id, std::vector<std::string> items);
            [[nodiscard]] int& selected(std::uint16_t id);
            /// The radio button on (its ID; one group of radio buttons), or -1
            void set_radio(int id) noexcept { m_radio = id; }
            [[nodiscard]] int radio() const noexcept { return m_radio; }
            /// The picture of icon controls (SS_ICON) with `id`; it must outlive the dialog's frames
            void set_icon(std::uint16_t id, const nkx::sdlpp::texture* icon);

            /**
             * Builds the dialog for this frame (at the frame's top level, after the windows): the ID of the button
             * pressed (IDOK on Enter with no other default, IDCANCEL on Escape or Close), or nullopt
             */
            std::optional<std::uint16_t> run(nkx::ui::context& ui, const look::theme& t);

            /// A dialog-unit rectangle in pixels (relative to the client area), as Windows rounds them (MulDiv)
            [[nodiscard]] irect to_pixels(int x, int y, int w, int h) const;

        private:
            struct control_state {
                std::string text;
                bool checked{false};
                const nkx::sdlpp::texture* icon{nullptr};
                std::vector<std::string> items;
                int selected{-1};
            };
            /// An editable combo box: its text field, and its button opening the history
            void editable_combo(nkx::ui::context& ui, const look::theme& t, std::uint16_t id, irect r,
                                control_state& state);

            wincommon::res::dialog_template m_template;
            std::string m_name;
            std::string m_caption;
            bool m_open{false};
            int m_base_x{6};
            int m_base_y{13};
            irect m_bounds;
            int m_client_w{0};
            int m_client_h{0};
            std::vector<control_state> m_controls;
            int m_radio{-1};
    };

    /// The base units of `font`: its 52 letters' average width (rounded) and its height, as USER computes them
    [[nodiscard]] std::pair<int, int> base_units(const nkx::sdlpp::font& font);
}
