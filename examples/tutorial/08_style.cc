/**
 * @file 08_style.cc
 * @brief Tutorial, chapter 8: themes, colors, temporary style changes and disabled widgets
 *
 * See docs/tutorial/08-style.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

class chapter_app : public examples::app {
    public:
        chapter_app()
            : app({.title = "Chapter 8: style", .width = 760, .height = 500}) {
        }

    protected:
        void build(nkx::context_ref ctx) override {
            // A theme rebuilds the whole style, so it is applied first, before any window and any temporary change
            if (m_look_changed) {
                apply_look(ctx);
                m_look_changed = false;
            }

            using nkx::window_flags;
            constexpr auto flags = window_flags::title | window_flags::border | window_flags::movable;

            nkx_window(ctx, "Style", nkx::rect(20, 20, 380, 340), flags) {
                // The look: a theme, then a few changes on top of it
                nkx_row(ctx, 25, nkx::px(70), nkx::fill) {
                    nkx::label(ctx, "Theme:");
                    using nkx::theme_preset;
                    if (nkx::combo(ctx, {.size = {220, 300}}, m_theme, {
                            {theme_preset::standard, "Standard"}, {theme_preset::white, "White"},
                            {theme_preset::red, "Red"}, {theme_preset::blue, "Blue"}, {theme_preset::dark, "Dark"},
                            {theme_preset::dracula, "Dracula"}, {theme_preset::catppuccin_latte, "Catppuccin Latte"},
                            {theme_preset::catppuccin_mocha, "Catppuccin Mocha"},
                        })) {
                        m_look_changed = true; // applied at the start of the next frame
                    }
                }
                nkx_row(ctx, 25, 2) {
                    if (nkx::checkbox(ctx, m_green_buttons, "Green buttons")) {
                        m_look_changed = true;
                    }
                    if (nkx::checkbox(ctx, m_round, "Round corners")) {
                        m_look_changed = true;
                    }
                }

                // Colors: a label's own option, no style change needed
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, {.color = nkx::color::hex(0xE08000)}, "An orange label (label_options::color)");
                }

                // Several fields changed for one widget, restored together at the closing brace
                nkx_row(ctx, 30, 2) {
                    {
                        auto& button = nkx::style(ctx).button;
                        nkx::style_scope danger;
                        danger.set(button.normal, nkx::color{170, 40, 40})
                              .set(button.hover, nkx::color{200, 50, 50})
                              .set(button.active, nkx::color{130, 30, 30})
                              .set(button.text_normal, nkx::color{255, 255, 255})
                              .set(button.text_hover, nkx::color{255, 255, 255});
                        if (nkx::button(ctx, "Delete")) {
                            ++m_deleted;
                        }
                    }
                    (void)nkx::button(ctx, "Cancel"); // the style is back to normal here
                }

                // One field changed for a block
                nkx_row(ctx, 30, 3) {
                    nkx_style_override(nkx::style(ctx).button.rounding, 14.0f) {
                        (void)nkx::button(ctx, "Pill");
                    }
                    nkx_style_override(nkx::style(ctx).button.normal, nkx::item_hide) {
                        (void)nkx::button(ctx, "Flat");
                    }
                    (void)nkx::button(ctx, "Normal");
                }
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, "Deleted ", m_deleted, " times");
                }

                // Disabled widgets: dimmed, and they ignore the mouse
                nkx_row(ctx, 25, 1) {
                    nkx::checkbox(ctx, m_can_save, "Allow saving");
                }
                nkx_disabled(ctx, !m_can_save) {
                    nkx_row(ctx, 30, 2) {
                        if (nkx::button(ctx, "Save")) {
                            ++m_saved;
                        }
                        nkx::slider(ctx, m_quality, 0, 100, 1);
                    }
                }
                nkx_row(ctx, 22, 1) {
                    nkx::label(ctx, "Saved ", m_saved, " times, quality ", m_quality);
                }
            }

            // A window's own style (border, background) is read when the window begins and ends, so the change is
            // made before the window's scope and undone after it
            {
                nkx::style_override border_color(nkx::style(ctx).window.border_color, nkx::color{255, 176, 0});
                nkx::style_override border(nkx::style(ctx).window.border, 3.0f);
                nkx_window(ctx, "Notice", nkx::rect(420, 20, 300, 140), flags) {
                    nkx_row(ctx, 60, 1) {
                        nkx::label_wrap(ctx, "This window has a thick orange border; the other windows don't.");
                    }
                }
            }
            nkx_window(ctx, "Plain", nkx::rect(420, 180, 300, 110), flags) {
                nkx_row(ctx, 30, 1) {
                    nkx::label(ctx, "An ordinary window.");
                }
            }
        }

    private:
        /// The permanent look: a theme's colors, changed a little, then individual fields on top
        void apply_look(nkx::context_ref ctx) const {
            nkx::color_table colors = nkx::theme_colors(m_theme);
            if (m_green_buttons) {
                colors[nkx::style_color::button] = nkx::color{40, 110, 60};
                colors[nkx::style_color::button_hover] = nkx::color{50, 130, 70};
                colors[nkx::style_color::button_active] = nkx::color{30, 90, 50};
            }
            nkx::set_style_colors(ctx, colors); // resets every field, so the changes below come after it

            auto& style = nkx::style(ctx);
            if (m_green_buttons) {
                // The table has one text color for everything; white reads better on green in every theme
                style.button.text_normal = nkx::color{255, 255, 255};
                style.button.text_hover = nkx::color{255, 255, 255};
                style.button.text_active = nkx::color{255, 255, 255};
            }
            if (m_round) {
                style.button.rounding = 8.0f;
                style.combo.rounding = 8.0f;
            }
        }

        nkx::theme_preset m_theme{nkx::theme_preset::standard};
        bool m_look_changed{true}; // the first frame applies the look
        bool m_green_buttons{false};
        bool m_round{false};
        bool m_can_save{false};
        int m_deleted{0};
        int m_saved{0};
        int m_quality{75};
};

SDLPP_MAIN(chapter_app)
