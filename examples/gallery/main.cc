/**
 * @file main.cc
 * @brief Widget gallery: Nuklear's official demos (demo/common, v4.13.3) ported to nuklearpp
 *
 * One window per file (or directory):
 * - "Overview" (overview/, overview.c): every widget Nuklear has, tab by tab.
 * - "Canvas" (canvas.cc, canvas.c): every nkx::canvas shape in one nkx::custom_widget.
 * - "Calculator" (calculator.cc, calculator.c): the four-function calculator.
 * - "Button Demo" and "Basic Demo" (button_demo.cc, basic_demo.cc, example/extended.c): images in menus, buttons,
 *   combos, context menus and a pie menu; the icons come from the fetched Nuklear sources (media.cc).
 * - "File Browser" (file_browser.cc, after file_browser.c): std::filesystem listings, with the same icons, on the
 *   toolkit (a path toolbar, a splitter, a sortable list, a status bar).
 * - "Fonts" (fonts.cc): the backend's fonts, for a sample or the whole UI.
 * - "Node Editor" (node_editor.cc, node_editor.c): nodes in an nkx::space, dragged, linked and panned; its
 *   right-click menu is the toolkit's.
 * - "Toolkit" (toolkit.cc): the toolkit's menus, context menu and popup (docs/design/toolkit.md).
 *
 * Overview's Window tab shows and hides the others, and picks one of style.c's themes for all windows.
 */

#include "calculator.hh"
#include "canvas.hh"
#include "example_app.hh"
#include "extended.hh"
#include "file_browser.hh"
#include "fonts.hh"
#include "media.hh"
#include "node_editor.hh"
#include "overview/overview.hh"
#include "toolkit.hh"
#include "windows.hh"

#include <sdlpp/app/entry_point.hh>

#include <memory>

class gallery_app : public examples::app {
    public:
        gallery_app()
            : app({.title = "nuklearpp gallery", .width = 1600, .height = 900}) {
        }

    protected:
        void setup(nkx::sdlpp::context& ui) override {
            m_cursors = std::make_unique<nkx::sdlpp::system_cursors>(ui.ref());
            m_media.load(ui.renderer());
            if (!m_media.ready()) {
                SDL_Log("%s", m_media.error.c_str());
            }
            m_fonts.scan();
        }

        void build(nkx::context_ref ctx) override {
            // The Fonts window's choice for the whole UI (the built-in font otherwise)
            const nkx::sdlpp::font* chosen = m_fonts.whole_ui_font(ui());
            nkx::set_font(ctx, chosen != nullptr ? nkx::font_ref(*chosen) : ui().default_font());

            m_overview.draw(ctx, m_shown);
            gallery::canvas_window(ctx, m_shown.canvas);
            m_calculator.draw(ctx, m_shown.calculator);
            m_button_demo.draw(ctx, m_shown.button_demo, m_media);
            m_basic_demo.draw(ctx, m_shown.basic_demo, m_media);
            m_file_browser.draw(toolkit(), m_shown.file_browser, m_media);
            m_fonts.draw(ctx, m_shown.fonts, ui());
            m_node_editor.draw(toolkit(), m_shown.node_editor);
            m_toolkit.draw(toolkit(), m_shown.toolkit);
            m_toolkit.top_level(toolkit()); // popups and modals come after every window
        }

        void before_render(nkx::context_ref ctx) override {
            m_cursors->apply(ctx); // I-beam, move and resize cursors where Nuklear asks for them
        }

        void teardown() noexcept override {
            // Everything that belongs to the context or the renderer goes before them
            m_cursors.reset();
            m_fonts.release();
            m_media = gallery::media{};
        }

    private:
        gallery::shown_windows m_shown;
        gallery::media m_media;
        std::unique_ptr<nkx::sdlpp::system_cursors> m_cursors;

        gallery::toolkit_window m_toolkit;
        gallery::overview_window m_overview;
        gallery::calculator_window m_calculator;
        gallery::button_demo_window m_button_demo;
        gallery::basic_demo_window m_basic_demo;
        gallery::file_browser_window m_file_browser;
        gallery::fonts_window m_fonts;
        gallery::node_editor_window m_node_editor;
};

SDLPP_MAIN(gallery_app)
