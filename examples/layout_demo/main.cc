/**
 * @file main.cc
 * @brief Tour of the nuklearpp layout API: rows, widths, column lists, spacing, minimum row height,
 *        groups (plain, titled, scrolled) and layout space, each in its own window; plus styling:
 *        skins, temporary overrides and disabled widgets
 */

#define SDL_MAIN_USE_CALLBACKS 1
#include <nuklearpp/backend/sdl3_main.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/button.hh>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/value.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/backend/sdl3.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
    struct node {
        const char* name;
        struct nk_rect bounds; ///< in layout space coordinates
    };

    struct link {
        int from;
        int to;
    };

    enum class skin { none, retro, standard };

    struct AppState {
        SDL_Window* window{nullptr};
        SDL_Renderer* renderer{nullptr};
        struct nk_context* ctx{nullptr}; // owned by the SDL3 backend (nk_sdl_init / nk_sdl_shutdown)
        struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f};

        // "Rows & widths"
        float volume{40.0f};

        // "Groups"
        std::size_t selected{0};
        nk_scroll log_scroll{};    // a scrolled group's position lives here, so it must outlive the frame
        std::vector<std::string> log_lines{"Started", "Loaded settings", "Ready"};

        // "Cards"
        std::array<std::size_t, 6> progress{10, 25, 40, 55, 70, 85};

        // "Layout space"
        std::array<node, 3> nodes{{
            {"Input", {15, 20, 130, 90}},
            {"Process", {130, 125, 130, 90}},
            {"Output", {245, 235, 130, 90}},
        }};
        std::array<link, 2> links{{{0, 1}, {1, 2}}};
        struct nk_vec2 mouse_in_space{0, 0};

        // "Style"
        bool can_save{true};
        skin skin_request{skin::none}; ///< a skin button was clicked: applied at the start of the next frame
        struct nk_color accent{255, 200, 90, 255}; ///< heading color, chosen to suit the skin
    };

    /// Section heading: one line in the accent color
    void heading(nk::context_ref ctx, const AppState& app, const char* text) {
        nk_row(ctx, 22, 1) {
            nk::label(ctx, {.color = app.accent}, text);
        }
    }

    constexpr auto window_style = nk::window_flags::border | nk::window_flags::movable |
                                  nk::window_flags::scalable | nk::window_flags::minimizable |
                                  nk::window_flags::title;

    constexpr std::array<const char*, 4> sections{"General", "Display", "Audio", "Network"};
    constexpr std::array<const char*, 4> section_texts{
        "Groups are panels inside a panel: each one takes a cell of the parent row.",
        "The header of this group is a titled group: a stable name, a title that changes.",
        "A group's height is the row's height, so give its row an explicit height.",
        "Plain and titled group names must be unique within the whole window.",
    };

    // =========================================================================
    // Rows & widths
    // =========================================================================

    void rows_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Rows & widths", nk_rect(10, 10, 430, 780), window_style); win) {
            heading(ctx, app, "nk_row(ctx, 25, 3): equal columns");
            nk_row(ctx, 25, 3) {
                (void)nk::button(ctx, "One");
                (void)nk::button(ctx, "Two");
                (void)nk::button(ctx, "Three");
            }

            heading(ctx, app, "nk_row(ctx, 2): automatic height");
            nk_row(ctx, 2) {
                nk::label(ctx, "left");
                nk::label(ctx, {.align = nk::align::right}, "right");
            }

            heading(ctx, app, "nk_row(ctx, 25, 3, 80.0f): 80 px columns");
            nk_row(ctx, 25, 3, 80.0f) {
                (void)nk::button(ctx, "A");
                (void)nk::button(ctx, "B");
                (void)nk::button(ctx, "C");
            }

            heading(ctx, app, "nk_width: px, ratio, fill");
            nk_row(ctx, 25, 3) {
                nk_width(ctx, nk::px(80)) (void)nk::button(ctx, "px(80)");
                nk_width(ctx, nk::ratio(0.25f)) (void)nk::button(ctx, "ratio(.25)");
                nk_width(ctx, nk::fill) (void)nk::button(ctx, "fill");
            }

            heading(ctx, app, "Column list: px(70) | fill | px(50)");
            nk_row(ctx, 25, nk::px(70), nk::fill, nk::px(50)) {
                nk::label(ctx, "Volume");
                nk::slider(ctx, app.volume, 0, 100, 1);
                nk::label(ctx, {.align = nk::align::right}, nk::fixed(app.volume, 0));
            }

            heading(ctx, app, "ratio(.3) | ratio(.2) | fill");
            nk_row(ctx, 25, nk::ratio(0.3f), nk::ratio(0.2f), nk::fill) {
                (void)nk::button(ctx, "30%");
                (void)nk::button(ctx, "20%");
                (void)nk::button(ctx, "rest");
            }

            heading(ctx, app, "px(60) | fill | fill(150): resize the window");
            nk_row(ctx, 25, nk::px(60), nk::fill, nk::fill(150)) {
                (void)nk::button(ctx, "60 px");
                (void)nk::button(ctx, "fill");
                (void)nk::button(ctx, "fill(150)");
            }
            nk_row(ctx, 48, 1) {
                nk::label_wrap(ctx, "Fill columns share the rest equally; when the share drops below 150, "
                                    "fill(150) keeps 150 and plain fill gets what is left.");
            }

            heading(ctx, app, "nk::spacing: right-aligned button, a 20 px gap");
            nk_row(ctx, 25, nk::fill, nk::px(90)) {
                nk::spacing(ctx);
                (void)nk::button(ctx, "OK");
            }
            nk_row(ctx, 25, 3) {
                (void)nk::button(ctx, "Before");
                nk_width(ctx, nk::px(20)) nk::spacing(ctx);
                nk_width(ctx, nk::fill) (void)nk::button(ctx, "After the gap");
            }

            heading(ctx, app, "nk_min_row_height(ctx, 40): taller automatic rows");
            nk_min_row_height(ctx, 40) {
                nk_row(ctx, 2) {
                    (void)nk::button(ctx, "40 px");
                    (void)nk::button(ctx, "tall");
                }
                nk_row(ctx, 25, 1) {
                    (void)nk::button(ctx, "An explicit height ignores the minimum");
                }
            }

            heading(ctx, app, "nk::next_widget_bounds: outlined before drawing");
            nk_row(ctx, 30, 1) {
                const struct nk_rect next = nk::next_widget_bounds(ctx);
                nk::canvas(ctx).stroke_rect(next, nk_rgb(255, 200, 90), {.thickness = 1.5f, .rounding = 3.0f});
                nk::label(ctx, {.align = nk::align::center},
                          "x=", next.x, " y=", next.y, " w=", next.w, " h=", next.h);
            }
        }
    }

    // =========================================================================
    // Groups
    // =========================================================================

    void groups_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Groups", nk_rect(450, 10, 400, 450), window_style); win) {
            heading(ctx, app, "Sidebar and content: two groups in one row");
            nk_row(ctx, 150, nk::px(110), nk::fill) {
                nk_group(ctx, "sidebar", nk::group_flags::border) {
                    for (std::size_t i = 0; i < sections.size(); ++i) {
                        nk_row(ctx, 22, 1) {
                            nk::selectable(ctx, app.selected, i, sections[i]);
                        }
                    }
                }
                // Titled group: "content" keeps the scroll state, the title follows the selection
                nk_group(ctx, "content", sections[app.selected], nk::group_flags::border | nk::group_flags::title) {
                    nk_row(ctx, 60, 1) {
                        nk::label_wrap(ctx, section_texts[app.selected]);
                    }
                }
            }

            heading(ctx, app, "Scrolled group: you own the nk_scroll");
            nk_row(ctx, 25, 3) {
                if (nk::button(ctx, "Add line")) {
                    app.log_lines.push_back("Event " + std::to_string(app.log_lines.size() + 1));
                }
                if (nk::button(ctx, nk::symbol::triangle_up, "Top")) {
                    app.log_scroll.y = 0;
                }
                if (nk::button(ctx, nk::symbol::triangle_down, "Bottom")) {
                    // Nuklear clamps the offset when the group ends, so "far enough" is enough
                    // (this frame draws past the end; the next ones are clamped)
                    app.log_scroll.y = 1'000'000;
                }
            }
            nk_row(ctx, 120, 1) {
                nk_group(ctx, app.log_scroll, "Log", nk::group_flags::border | nk::group_flags::title) {
                    for (const std::string& line : app.log_lines) {
                        nk_row(ctx, 18, 1) {
                            nk::label(ctx, line);
                        }
                    }
                }
            }
            nk_row(ctx, 1) {
                nk::label(ctx, "log_scroll.y = ", app.log_scroll.y);
            }
        }
    }

    // =========================================================================
    // Cards: groups in a loop
    // =========================================================================

    void cards_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Cards", nk_rect(450, 470, 400, 320), window_style); win) {
            heading(ctx, app, "A grid of groups: 2 rows of 3 cells");
            for (std::size_t r = 0; r < 2; ++r) {
                nk_row(ctx, 120, 3) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        const std::size_t i = r * 3 + c;
                        // names must be unique within the window: they key each group's scroll state
                        const std::string name = "card " + std::to_string(i + 1);
                        nk_group(ctx, name, nk::group_flags::border | nk::group_flags::title) {
                            nk_row(ctx, 1) {
                                nk::label(ctx, app.progress[i], "%");
                            }
                            nk_row(ctx, 18, 1) {
                                nk::progress(ctx, {.editable = true}, app.progress[i], 100);
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Layout space: a tiny node editor
    // =========================================================================

    void space_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Layout space", nk_rect(860, 10, 410, 470), window_style); win) {
            heading(ctx, app, "Drag the nodes by their title bar");
            {
                nk::space space(ctx, 340);
                const struct nk_rect area = space.bounds();
                const nk::canvas canvas(ctx, area); // space coordinates, as the node bounds
                const struct nk_input& in = ctx.native()->input;
                const struct nk_style& style = nk::style(ctx);
                const float header = style.font->height + 2 * style.window.header.padding.y +
                                     2 * style.window.header.label_padding.y; // a group's title bar
                app.mouse_in_space = space.to_local(in.mouse.pos);

                // Background grid and links, drawn before the nodes so the nodes cover them
                canvas.fill_rect(nk_rect(0, 0, area.w, area.h), nk_rgb(30, 34, 40));
                for (float x = 0; x < area.w; x += 32.0f) {
                    canvas.line(nk_vec2(x, 0), nk_vec2(x, area.h), nk_rgb(45, 50, 58));
                }
                for (float y = 0; y < area.h; y += 32.0f) {
                    canvas.line(nk_vec2(0, y), nk_vec2(area.w, y), nk_rgb(45, 50, 58));
                }
                for (const link& l : app.links) {
                    const struct nk_rect& a = app.nodes[static_cast<std::size_t>(l.from)].bounds;
                    const struct nk_rect& b = app.nodes[static_cast<std::size_t>(l.to)].bounds;
                    const struct nk_vec2 from = nk_vec2(a.x + a.w, a.y + a.h / 2);
                    const struct nk_vec2 to = nk_vec2(b.x, b.y + b.h / 2);
                    canvas.curve(from, nk_vec2(from.x + 60, from.y), nk_vec2(to.x - 60, to.y), to,
                                 nk_rgb(110, 170, 255), 2.0f);
                }

                // Nodes: one group per nk_at, and a drag handle over its title bar
                for (node& n : app.nodes) {
                    nk_at(ctx, n.bounds) {
                        nk_group(ctx, n.name, nk::group_flags::border | nk::group_flags::title |
                                              nk::group_flags::no_scrollbar) {
                            nk_row(ctx, 1) {
                                nk::label(ctx, "at ", nk::fixed(n.bounds.x, 0), ", ", nk::fixed(n.bounds.y, 0));
                            }
                            nk_row(ctx, 20, 2) {
                                (void)nk::button(ctx, "in");
                                (void)nk::button(ctx, "out");
                            }
                        }
                    }
                    nk_at(ctx, nk_rect(n.bounds.x, n.bounds.y, n.bounds.w, header)) {
                        const auto handle = nk::custom_widget(ctx);
                        if (handle.active) {
                            // Kept inside the space: report the clamped move, so the handle keeps hold at the edges
                            struct nk_rect& b = n.bounds;
                            const struct nk_vec2 before{b.x, b.y};
                            b.x = std::clamp(b.x + handle.drag.x, 0.0f, area.w - b.w);
                            b.y = std::clamp(b.y + handle.drag.y, 0.0f, area.h - b.h);
                            handle.moved_by(nk_vec2(b.x - before.x, b.y - before.y));
                        }
                    }
                }
            }
            nk_row(ctx, 1) {
                nk::label(ctx, "Mouse in space coordinates: ",
                          nk::fixed(app.mouse_in_space.x, 0), ", ", nk::fixed(app.mouse_in_space.y, 0));
            }
        }
    }

    // =========================================================================
    // Style: a skin, temporary overrides, disabled widgets
    // =========================================================================

    /// A Windows 3.1 look: written once into the context's style, it lasts until something else is written
    void apply_retro_skin(nk::context_ref ctx) {
        constexpr nk_color face{0xC0, 0xC0, 0xC0, 0xFF};
        constexpr nk_color face_lo{0x80, 0x80, 0x80, 0xFF};
        constexpr nk_color black{0x00, 0x00, 0x00, 0xFF};
        constexpr nk_color white{0xFF, 0xFF, 0xFF, 0xFF};
        constexpr nk_color navy{0x00, 0x00, 0x80, 0xFF};

        auto& s = nk::style(ctx);
        s.text.color = black;

        s.window.fixed_background = nk::item(face);
        s.window.border_color = black;
        s.window.rounding = 0.0f;
        s.window.header.normal = nk::item(face_lo);
        s.window.header.hover = nk::item(face_lo);
        s.window.header.active = nk::item(navy);
        s.window.header.label_normal = white;
        s.window.header.label_hover = white;
        s.window.header.label_active = white;

        s.button.normal = nk::item(face);
        s.button.hover = nk::item(face);
        s.button.active = nk::item(face_lo);
        s.button.border_color = black;
        s.button.text_normal = black;
        s.button.text_hover = black;
        s.button.text_active = black;
        s.button.rounding = 0.0f;

        s.checkbox.normal = nk::item(white);
        s.checkbox.hover = nk::item(white);
        s.checkbox.active = nk::item(white);
        s.checkbox.cursor_normal = nk::item(black);
        s.checkbox.cursor_hover = nk::item(black);
        s.checkbox.text_normal = black;
        s.checkbox.text_hover = black;
        s.checkbox.text_active = black;

        s.selectable.normal = nk::item(face);
        s.selectable.hover = nk::item(face);
        s.selectable.normal_active = nk::item(navy);
        s.selectable.hover_active = nk::item(navy);
        s.selectable.pressed_active = nk::item(navy);
        s.selectable.text_normal = black;
        s.selectable.text_hover = black;
        s.selectable.text_normal_active = white;
        s.selectable.text_hover_active = white;

        s.slider.bar_normal = face_lo;
        s.slider.bar_hover = face_lo;
        s.slider.bar_active = face_lo;
        s.slider.bar_filled = navy;
        s.slider.cursor_normal = nk::item(face);
        s.slider.cursor_hover = nk::item(face);
        s.slider.cursor_active = nk::item(face);

        s.progress.normal = nk::item(white);
        s.progress.hover = nk::item(white);
        s.progress.active = nk::item(white);
        s.progress.cursor_normal = nk::item(navy);
        s.progress.cursor_hover = nk::item(navy);
        s.progress.cursor_active = nk::item(navy);

        s.scrollv.normal = nk::item(face_lo);
        s.scrollv.hover = nk::item(face_lo);
        s.scrollv.active = nk::item(face_lo);
        s.scrollv.cursor_normal = nk::item(white);
        s.scrollv.cursor_hover = nk::item(white);
        s.scrollv.cursor_active = nk::item(face);
        s.scrollh = s.scrollv;
    }

    void style_window(nk::context_ref ctx, AppState& app) {
        // A skin rewrites the style, so it is applied here, before any temporary change: a style_scope active
        // while the skin changes would restore its saved (old skin) values over the new one
        switch (std::exchange(app.skin_request, skin::none)) {
            case skin::retro:
                apply_retro_skin(ctx);
                app.accent = nk_rgb(0x00, 0x00, 0x80);
                break;
            case skin::standard:
                nk::set_theme(ctx, nk::theme::standard);
                app.accent = nk_rgb(255, 200, 90);
                break;
            case skin::none:
                break;
        }

        // The border is drawn when the window ends, so this override must outlive the window scope:
        // declared first, it is destroyed (restored) last
        nk::style_scope frame;
        frame.set(nk::style(ctx).window.border_color, nk_rgb(255, 200, 90))
             .set(nk::style(ctx).window.border, 2.0f);

        if (auto win = nk::window(ctx, "Style", nk_rect(860, 490, 410, 300), window_style); win) {
            heading(ctx, app, "Skin: written once, lasts until changed");
            nk_row(ctx, 25, 2) {
                if (nk::button(ctx, "Retro skin")) {
                    app.skin_request = skin::retro; // applied next frame, outside the style_scope above
                }
                if (nk::button(ctx, "Default skin")) {
                    app.skin_request = skin::standard;
                }
            }

            heading(ctx, app, "nk::style_scope: a danger button");
            nk_row(ctx, 25, 2) {
                {
                    nk::style_scope danger;   // colors become backgrounds: no nk::item needed
                    danger.set(nk::style(ctx).button.normal, nk_rgb(170, 40, 40))
                          .set(nk::style(ctx).button.hover, nk_rgb(200, 50, 50))
                          .set(nk::style(ctx).button.active, nk_rgb(130, 30, 30))
                          .set(nk::style(ctx).button.text_normal, nk_rgb(255, 255, 255))
                          .set(nk::style(ctx).button.text_hover, nk_rgb(255, 255, 255));
                    (void)nk::button(ctx, "Delete");
                }
                (void)nk::button(ctx, "Cancel");
            }

            heading(ctx, app, "nk_style_override: rounded and flat buttons");
            nk_row(ctx, 25, 3) {
                nk_style_override(nk::style(ctx).button.rounding, 10.0f) {
                    (void)nk::button(ctx, "Rounded");
                }
                nk_style_override(nk::style(ctx).button.normal, nk::item_hide) {
                    (void)nk::button(ctx, "Flat");
                }
                (void)nk::button(ctx, "Normal");
            }

            heading(ctx, app, "nk_disabled(ctx, !can_save)");
            nk_row(ctx, 25, nk::fill, nk::px(90)) {
                nk::checkbox(ctx, app.can_save, "Allow saving");
                nk_disabled(ctx, !app.can_save) {
                    (void)nk::button(ctx, "Save");
                }
            }
        }
    }
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    SDL_SetAppMetadata("nuklearpp layout demo", "1.0", "org.neutrino.nuklearpp.layout-demo");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    auto app = std::make_unique<AppState>();

    if (!SDL_CreateWindowAndRenderer("nuklearpp layout demo", 1280, 800,
                                     SDL_WINDOW_RESIZABLE, &app->window, &app->renderer)) {
        SDL_Log("Failed to create window and renderer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    app->ctx = nk_sdl_init(app->window, app->renderer, nk_sdl_allocator());
    if (!app->ctx) {
        SDL_Log("Failed to initialize Nuklear SDL3 backend");
        return SDL_APP_FAILURE;
    }

    nk_sdl_style_set_debug_font(app->ctx);
    nk_input_begin(app->ctx);

    *appstate = app.release();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE) {
        return SDL_APP_SUCCESS;
    }

    SDL_ConvertEventToRenderCoordinates(app->renderer, event);
    nk_sdl_handle_event(app->ctx, event);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    nk_input_end(app->ctx);

    const nk::context_ref ctx(app->ctx);
    rows_window(ctx, *app);
    groups_window(ctx, *app);
    cards_window(ctx, *app);
    space_window(ctx, *app);
    style_window(ctx, *app);

    SDL_SetRenderDrawColorFloat(app->renderer, app->background.r, app->background.g,
                                app->background.b, app->background.a);
    SDL_RenderClear(app->renderer);

    nk_sdl_render(app->ctx, NK_ANTI_ALIASING_ON);
    nk_sdl_update_TextInput(app->ctx);

    SDL_RenderPresent(app->renderer);

    nk_input_begin(app->ctx);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    if (appstate) {
        auto* app = static_cast<AppState*>(appstate);
        if (app->ctx) {
            nk_input_end(app->ctx);
            nk_sdl_shutdown(app->ctx);
        }
        if (app->renderer) {
            SDL_DestroyRenderer(app->renderer);
        }
        if (app->window) {
            SDL_DestroyWindow(app->window);
        }
        delete app;
    }
}
