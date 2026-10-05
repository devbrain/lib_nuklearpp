/**
 * @file main.cc
 * @brief Tour of the nuklearpp layout API: rows, widths, column lists, spacing, minimum row height,
 *        groups (plain, titled, scrolled) and layout space, each in its own window; plus styling:
 *        skins, temporary overrides and disabled widgets
 *
 * Each window is in its own file: rows.cc, groups.cc (with the cards), space.cc and style.cc.
 */

#include "example_app.hh"
#include "windows.hh"

#include <sdlpp/app/entry_point.hh>

class layout_demo_app : public examples::app {
    public:
        layout_demo_app()
            : app({.title = "nuklearpp layout demo", .width = 1280, .height = 800}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            m_rows.draw(ctx, m_accent);
            m_groups.draw(ctx, m_accent);
            m_cards.draw(ctx, m_accent);
            m_space.draw(ctx, m_accent);
            m_style.draw(ctx, m_accent);
        }

    private:
        struct nk_color m_accent{255, 200, 90, 255}; ///< the heading color, chosen by the Style window's skin

        layout_demo::rows_window m_rows;
        layout_demo::groups_window m_groups;
        layout_demo::cards_window m_cards;
        layout_demo::space_window m_space;
        layout_demo::style_window m_style;
};

SDLPP_MAIN(layout_demo_app)
