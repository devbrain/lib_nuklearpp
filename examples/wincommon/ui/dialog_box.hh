#pragma once

/**
 * @file dialog_box.hh
 * @brief A dialog from its template, for both Windows looks: dialog units become pixels by the dialog font's base
 * units, the controls are the toolkit's focusable ones (drawn by the look's control painter) at their template
 * rectangles, in Tab order; the frame is a toolkit dialog (drawn by the look's window painter)
 * (docs/design/engines.md §5)
 *
 * The toolkit makes it modal (the windows under it get no input), focuses its first control, and gives it Enter and
 * Escape: Enter presses the focused button, else the default one; Escape is Cancel (IDCANCEL). The caption drags an
 * outline; the close button (or the system menu's Close, Alt+F4) cancels.
 *
 * What differs between the looks is a dialog_look: the font, the frame's size, how statics, etched lines and group
 * boxes are drawn, and the controls only one look has (Windows 3.1's list boxes, Windows 95's editable combo box).
 */

#include "wincommon/look/paint.hh"
#include "wincommon/res/exe_module.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wincommon::ui {
    using look::irect;

    inline constexpr std::uint16_t id_ok = 1;
    inline constexpr std::uint16_t id_cancel = 2;

    /// A list box's row
    struct list_row {
        std::string text;
        const nkx::sdlpp::texture* icon{nullptr}; ///< 16 x 16, before the text (a directory's folder)
        int indent{0};                            ///< pixels, before the icon
    };

    /// A control's state, kept by the dialog in template order
    struct control_state {
        std::string text;                             ///< also an editable combo box's
        bool checked{false};
        bool hidden{false};
        const nkx::sdlpp::texture* icon{nullptr};     ///< an SS_ICON static's picture
        std::vector<std::string> items;               ///< a combo box's list (an editable one's history)
        int selected{-1};                             ///< a combo box's or a list's chosen item
        std::vector<const nkx::sdlpp::texture*> icons; ///< an icon list's
        std::vector<list_row> rows;                   ///< a list box's
        nkx::ui::scrollbar_state hbar{nkx::ui::scroll_axis::horizontal};
        nkx::ui::scrollbar_state vbar{nkx::ui::scroll_axis::vertical};
    };

    /// What a look's own control did (dialog_look::control)
    struct control_outcome {
        bool handled{false};                  ///< it built the control (the runner doesn't)
        std::optional<std::uint16_t> result{}; ///< it ends the dialog with this ID
    };

    /**
     * @brief How a look shows template dialogs: what the toolkit's painters don't already say
     */
    class dialog_look {
        public:
            virtual ~dialog_look();

            /// The font of `tmpl`'s controls (its base units are the dialog units')
            [[nodiscard]] virtual const nkx::sdlpp::font& font(const res::dialog_template& tmpl) const = 0;
            /// How much the frame adds to the client area's width and height
            [[nodiscard]] virtual struct nk_vec2 frame_size() const = 0;
            /// The screen a dialog is kept on
            [[nodiscard]] virtual irect screen() const = 0;
            /// The caption has a system menu box
            [[nodiscard]] virtual bool system_box() const = 0;
            /// The color of SS_BLACKRECT / SS_GRAYRECT / SS_WHITERECT (and their frames): `shade` 0, 1, 2
            [[nodiscard]] virtual struct nk_color static_color(int shade) const = 0;
            /// An etched line or frame (SS_ETCHEDHORZ, SS_ETCHEDVERT, SS_ETCHEDFRAME) at `r`
            virtual void etched(const nkx::canvas& c, irect r) const = 0;
            /// A group box at `r`, titled `text` (in `font`; `base_x`: the dialog's horizontal base unit)
            virtual void group_box(const nkx::canvas& c, irect r, std::string_view text, const nkx::sdlpp::font& font,
                                   int base_x) const = 0;
            /// A control the runner doesn't build (a list box, a custom control) at `r`
            virtual void placeholder(const nkx::canvas& c, irect r) const = 0;
            /**
             * A control of the look's own, before the runner's: `ctl` at `r` (laid out relative to the client area;
             * the look pushes its layout space slots itself) in dialog `name`. The default handles none.
             */
            virtual control_outcome control(nkx::ui::context& ui, std::string_view name,
                                            const res::dialog_control& ctl, control_state& state, irect r) const;
    };

    struct dialog_options {
        bool in_pixels{false};      ///< the template's rectangles are pixels already (a layout made in code)
        int initial_selection{-1};  ///< combo boxes' and lists' chosen item until set
    };

    class dialog_box {
        public:
            /// The dialog of `tmpl`, named `name` (its window's name: unique among dialogs)
            dialog_box(res::dialog_template tmpl, std::string name, const dialog_options& options = {});

            /// Shows it: centered on the screen (DS_CENTER, a template at 0, 0, no owner, or one in pixels), else at
            /// the template's position from `owner` (the owner's client area's top-left on the screen), kept on the
            /// screen
            void open(const dialog_look& look, std::optional<irect> owner = std::nullopt);
            void close() noexcept { m_open = false; }
            [[nodiscard]] bool is_open() const noexcept { return m_open; }
            /// Its outer rectangle, once open
            [[nodiscard]] irect bounds() const noexcept { return m_bounds; }
            /// Moves it (its outer top-left), before it is built
            void move_to(int x, int y) noexcept;

            void set_caption(std::string caption) { m_caption = std::move(caption); }
            [[nodiscard]] const std::string& caption() const noexcept { return m_caption; }
            /// A control's text (statics, buttons, text fields): the first control with `id`
            [[nodiscard]] std::string& text(std::uint16_t id);
            /// Sets the text of every control with `id` (templates repeat IDs: statics are often all 99 or -1)
            void set_text(std::uint16_t id, const std::string& text);
            [[nodiscard]] bool& checked(std::uint16_t id);
            /// A combo box's items, and a list's chosen one
            void set_items(std::uint16_t id, std::vector<std::string> items);
            [[nodiscard]] int& selected(std::uint16_t id);
            /// A list box's rows (scrolled back to the top)
            void set_rows(std::uint16_t id, std::vector<list_row> rows);
            /// An icon list's icons (scrolled back to the start); they must outlive their use
            void set_icons(std::uint16_t id, std::vector<const nkx::sdlpp::texture*> icons);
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
            std::optional<std::uint16_t> run(nkx::ui::context& ui, const dialog_look& look);

            /// A dialog-unit rectangle in pixels (relative to the client area), as Windows rounds them (MulDiv)
            [[nodiscard]] irect to_pixels(int x, int y, int w, int h) const;
            [[nodiscard]] int base_x() const noexcept { return m_base_x; }

        private:
            [[nodiscard]] control_state* find(std::uint16_t id);

            res::dialog_template m_template;
            std::string m_name;
            std::string m_caption;
            dialog_options m_options;
            bool m_open{false};
            int m_base_x{6};
            int m_base_y{13};
            irect m_bounds;
            int m_client_w{0};
            int m_client_h{0};
            std::vector<control_state> m_controls;
            int m_radio{-1};
    };
}
