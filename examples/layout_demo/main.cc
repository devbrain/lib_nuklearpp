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
    void heading(nkx::context_ref ctx, const AppState& app, const char* text) {
        nkx_row(ctx, 22, 1) {
            nkx::label(ctx, {.color = app.accent}, text);
        }
    }

    constexpr auto window_style = nkx::window_flags::border | nkx::window_flags::movable |
                                  nkx::window_flags::scalable | nkx::window_flags::minimizable |
                                  nkx::window_flags::title;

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

    void rows_window(nkx::context_ref ctx, AppState& app) {
        nkx_window(ctx, "Rows & widths", nk_rect(10, 10, 430, 780), window_style) {
            heading(ctx, app, "nkx_row(ctx, 25, 3): equal columns");
            nkx_row(ctx, 25, 3) {
                (void)nkx::button(ctx, "One");
                (void)nkx::button(ctx, "Two");
                (void)nkx::button(ctx, "Three");
            }

            heading(ctx, app, "nkx_row(ctx, 2): automatic height");
            nkx_row(ctx, 2) {
                nkx::label(ctx, "left");
                nkx::label(ctx, {.align = nkx::align::right}, "right");
            }

            heading(ctx, app, "nkx_row(ctx, 25, 3, 80.0f): 80 px columns");
            nkx_row(ctx, 25, 3, 80.0f) {
                (void)nkx::button(ctx, "A");
                (void)nkx::button(ctx, "B");
                (void)nkx::button(ctx, "C");
            }

            heading(ctx, app, "nkx_width: px, ratio, fill");
            nkx_row(ctx, 25, 3) {
                nkx_width(ctx, nkx::px(80)) (void)nkx::button(ctx, "px(80)");
                nkx_width(ctx, nkx::ratio(0.25f)) (void)nkx::button(ctx, "ratio(.25)");
                nkx_width(ctx, nkx::fill) (void)nkx::button(ctx, "fill");
            }

            heading(ctx, app, "Column list: px(70) | fill | px(50)");
            nkx_row(ctx, 25, nkx::px(70), nkx::fill, nkx::px(50)) {
                nkx::label(ctx, "Volume");
                nkx::slider(ctx, app.volume, 0, 100, 1);
                nkx::label(ctx, {.align = nkx::align::right}, nkx::fixed(app.volume, 0));
            }

            heading(ctx, app, "ratio(.3) | ratio(.2) | fill");
            nkx_row(ctx, 25, nkx::ratio(0.3f), nkx::ratio(0.2f), nkx::fill) {
                (void)nkx::button(ctx, "30%");
                (void)nkx::button(ctx, "20%");
                (void)nkx::button(ctx, "rest");
            }

            heading(ctx, app, "px(60) | fill | fill(150): resize the window");
            nkx_row(ctx, 25, nkx::px(60), nkx::fill, nkx::fill(150)) {
                (void)nkx::button(ctx, "60 px");
                (void)nkx::button(ctx, "fill");
                (void)nkx::button(ctx, "fill(150)");
            }
            nkx_row(ctx, 48, 1) {
                nkx::label_wrap(ctx, "Fill columns share the rest equally; when the share drops below 150, "
                                    "fill(150) keeps 150 and plain fill gets what is left.");
            }

            heading(ctx, app, "nkx::spacing: right-aligned button, a 20 px gap");
            nkx_row(ctx, 25, nkx::fill, nkx::px(90)) {
                nkx::spacing(ctx);
                (void)nkx::button(ctx, "OK");
            }
            nkx_row(ctx, 25, 3) {
                (void)nkx::button(ctx, "Before");
                nkx_width(ctx, nkx::px(20)) nkx::spacing(ctx);
                nkx_width(ctx, nkx::fill) (void)nkx::button(ctx, "After the gap");
            }

            heading(ctx, app, "nkx_min_row_height(ctx, 40): taller automatic rows");
            nkx_min_row_height(ctx, 40) {
                nkx_row(ctx, 2) {
                    (void)nkx::button(ctx, "40 px");
                    (void)nkx::button(ctx, "tall");
                }
                nkx_row(ctx, 25, 1) {
                    (void)nkx::button(ctx, "An explicit height ignores the minimum");
                }
            }

            heading(ctx, app, "nkx::next_widget_bounds: outlined before drawing");
            nkx_row(ctx, 30, 1) {
                const struct nk_rect next = nkx::next_widget_bounds(ctx);
                nkx::canvas(ctx).stroke_rect(next, nk_rgb(255, 200, 90), {.thickness = 1.5f, .rounding = 3.0f});
                nkx::label(ctx, {.align = nkx::align::center},
                          "x=", next.x, " y=", next.y, " w=", next.w, " h=", next.h);
            }
        }
    }

    // =========================================================================
    // Groups
    // =========================================================================

    void groups_window(nkx::context_ref ctx, AppState& app) {
        nkx_window(ctx, "Groups", nk_rect(450, 10, 400, 450), window_style) {
            heading(ctx, app, "Sidebar and content: two groups in one row");
            nkx_row(ctx, 150, nkx::px(110), nkx::fill) {
                nkx_group(ctx, "sidebar", nkx::group_flags::border) {
                    for (std::size_t i = 0; i < sections.size(); ++i) {
                        nkx_row(ctx, 22, 1) {
                            nkx::selectable(ctx, app.selected, i, sections[i]);
                        }
                    }
                }
                // Titled group: "content" keeps the scroll state, the title follows the selection
                nkx_group(ctx, "content", sections[app.selected], nkx::group_flags::border | nkx::group_flags::title) {
                    nkx_row(ctx, 60, 1) {
                        nkx::label_wrap(ctx, section_texts[app.selected]);
                    }
                }
            }

            heading(ctx, app, "Scrolled group: you own the nk_scroll");
            nkx_row(ctx, 25, 3) {
                if (nkx::button(ctx, "Add line")) {
                    app.log_lines.push_back("Event " + std::to_string(app.log_lines.size() + 1));
                }
                if (nkx::button(ctx, nkx::symbol::triangle_up, "Top")) {
                    app.log_scroll.y = 0;
                }
                if (nkx::button(ctx, nkx::symbol::triangle_down, "Bottom")) {
                    // Nuklear clamps the offset when the group ends, so "far enough" is enough
                    // (this frame draws past the end; the next ones are clamped)
                    app.log_scroll.y = 1'000'000;
                }
            }
            nkx_row(ctx, 120, 1) {
                nkx_group(ctx, app.log_scroll, "Log", nkx::group_flags::border | nkx::group_flags::title) {
                    for (const std::string& line : app.log_lines) {
                        nkx_row(ctx, 18, 1) {
                            nkx::label(ctx, line);
                        }
                    }
                }
            }
            nkx_row(ctx, 1) {
                nkx::label(ctx, "log_scroll.y = ", app.log_scroll.y);
            }
        }
    }

    // =========================================================================
    // Cards: groups in a loop
    // =========================================================================

    void cards_window(nkx::context_ref ctx, AppState& app) {
        nkx_window(ctx, "Cards", nk_rect(450, 470, 400, 320), window_style) {
            heading(ctx, app, "A grid of groups: 2 rows of 3 cells");
            for (std::size_t r = 0; r < 2; ++r) {
                nkx_row(ctx, 120, 3) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        const std::size_t i = r * 3 + c;
                        // names must be unique within the window: they key each group's scroll state
                        const std::string name = "card " + std::to_string(i + 1);
                        nkx_group(ctx, name, nkx::group_flags::border | nkx::group_flags::title) {
                            nkx_row(ctx, 1) {
                                nkx::label(ctx, app.progress[i], "%");
                            }
                            nkx_row(ctx, 18, 1) {
                                nkx::progress(ctx, {.editable = true}, app.progress[i], 100);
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

    void space_window(nkx::context_ref ctx, AppState& app) {
        nkx_window(ctx, "Layout space", nk_rect(860, 10, 410, 470), window_style) {
            heading(ctx, app, "Drag the nodes by their title bar");
            {
                nkx::space space(ctx, 340);
                const struct nk_rect area = space.bounds();
                const nkx::canvas canvas(ctx, area); // space coordinates, as the node bounds
                const struct nk_style& style = nkx::style(ctx);
                const float header = style.font->height + 2 * style.window.header.padding.y +
                                     2 * style.window.header.label_padding.y; // a group's title bar
                app.mouse_in_space = space.to_local(nkx::input(ctx).mouse_position());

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

                // Nodes: one group per nkx_at, and a drag handle over its title bar
                for (node& n : app.nodes) {
                    nkx_at(ctx, n.bounds) {
                        nkx_group(ctx, n.name, nkx::group_flags::border | nkx::group_flags::title |
                                              nkx::group_flags::no_scrollbar) {
                            nkx_row(ctx, 1) {
                                nkx::label(ctx, "at ", nkx::fixed(n.bounds.x, 0), ", ", nkx::fixed(n.bounds.y, 0));
                            }
                            nkx_row(ctx, 20, 2) {
                                (void)nkx::button(ctx, "in");
                                (void)nkx::button(ctx, "out");
                            }
                        }
                    }
                    nkx_at(ctx, nk_rect(n.bounds.x, n.bounds.y, n.bounds.w, header)) {
                        const auto handle = nkx::custom_widget(ctx);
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
            nkx_row(ctx, 1) {
                nkx::label(ctx, "Mouse in space coordinates: ",
                          nkx::fixed(app.mouse_in_space.x, 0), ", ", nkx::fixed(app.mouse_in_space.y, 0));
            }
        }
    }

    // =========================================================================
    // Style: a skin, temporary overrides, disabled widgets
    // =========================================================================

    /// A Windows 3.1 look: written once into the context's style, it lasts until something else is written
    void apply_retro_skin(nkx::context_ref ctx) {
        constexpr nk_color face{0xC0, 0xC0, 0xC0, 0xFF};
        constexpr nk_color face_lo{0x80, 0x80, 0x80, 0xFF};
        constexpr nk_color black{0x00, 0x00, 0x00, 0xFF};
        constexpr nk_color white{0xFF, 0xFF, 0xFF, 0xFF};
        constexpr nk_color navy{0x00, 0x00, 0x80, 0xFF};

        auto& s = nkx::style(ctx);
        s.text.color = black;

        s.window.fixed_background = nkx::item(face);
        s.window.border_color = black;
        s.window.rounding = 0.0f;
        s.window.header.normal = nkx::item(face_lo);
        s.window.header.hover = nkx::item(face_lo);
        s.window.header.active = nkx::item(navy);
        s.window.header.label_normal = white;
        s.window.header.label_hover = white;
        s.window.header.label_active = white;

        s.button.normal = nkx::item(face);
        s.button.hover = nkx::item(face);
        s.button.active = nkx::item(face_lo);
        s.button.border_color = black;
        s.button.text_normal = black;
        s.button.text_hover = black;
        s.button.text_active = black;
        s.button.rounding = 0.0f;

        s.checkbox.normal = nkx::item(white);
        s.checkbox.hover = nkx::item(white);
        s.checkbox.active = nkx::item(white);
        s.checkbox.cursor_normal = nkx::item(black);
        s.checkbox.cursor_hover = nkx::item(black);
        s.checkbox.text_normal = black;
        s.checkbox.text_hover = black;
        s.checkbox.text_active = black;

        s.selectable.normal = nkx::item(face);
        s.selectable.hover = nkx::item(face);
        s.selectable.normal_active = nkx::item(navy);
        s.selectable.hover_active = nkx::item(navy);
        s.selectable.pressed_active = nkx::item(navy);
        s.selectable.text_normal = black;
        s.selectable.text_hover = black;
        s.selectable.text_normal_active = white;
        s.selectable.text_hover_active = white;

        s.slider.bar_normal = face_lo;
        s.slider.bar_hover = face_lo;
        s.slider.bar_active = face_lo;
        s.slider.bar_filled = navy;
        s.slider.cursor_normal = nkx::item(face);
        s.slider.cursor_hover = nkx::item(face);
        s.slider.cursor_active = nkx::item(face);

        s.progress.normal = nkx::item(white);
        s.progress.hover = nkx::item(white);
        s.progress.active = nkx::item(white);
        s.progress.cursor_normal = nkx::item(navy);
        s.progress.cursor_hover = nkx::item(navy);
        s.progress.cursor_active = nkx::item(navy);

        s.scrollv.normal = nkx::item(face_lo);
        s.scrollv.hover = nkx::item(face_lo);
        s.scrollv.active = nkx::item(face_lo);
        s.scrollv.cursor_normal = nkx::item(white);
        s.scrollv.cursor_hover = nkx::item(white);
        s.scrollv.cursor_active = nkx::item(face);
        s.scrollh = s.scrollv;
    }

    void style_window(nkx::context_ref ctx, AppState& app) {
        // A skin rewrites the style, so it is applied here, before any temporary change: a style_scope active
        // while the skin changes would restore its saved (old skin) values over the new one
        switch (std::exchange(app.skin_request, skin::none)) {
            case skin::retro:
                apply_retro_skin(ctx);
                app.accent = nk_rgb(0x00, 0x00, 0x80);
                break;
            case skin::standard:
                nkx::set_theme(ctx, nkx::theme::standard);
                app.accent = nk_rgb(255, 200, 90);
                break;
            case skin::none:
                break;
        }

        // The border is drawn when the window ends, so this override must outlive the window scope:
        // declared first, it is destroyed (restored) last
        nkx::style_scope frame;
        frame.set(nkx::style(ctx).window.border_color, nk_rgb(255, 200, 90))
             .set(nkx::style(ctx).window.border, 2.0f);

        nkx_window(ctx, "Style", nk_rect(860, 490, 410, 300), window_style) {
            heading(ctx, app, "Skin: written once, lasts until changed");
            nkx_row(ctx, 25, 2) {
                if (nkx::button(ctx, "Retro skin")) {
                    app.skin_request = skin::retro; // applied next frame, outside the style_scope above
                }
                if (nkx::button(ctx, "Default skin")) {
                    app.skin_request = skin::standard;
                }
            }

            heading(ctx, app, "nkx::style_scope: a danger button");
            nkx_row(ctx, 25, 2) {
                {
                    nkx::style_scope danger;   // colors become backgrounds: no nkx::item needed
                    danger.set(nkx::style(ctx).button.normal, nk_rgb(170, 40, 40))
                          .set(nkx::style(ctx).button.hover, nk_rgb(200, 50, 50))
                          .set(nkx::style(ctx).button.active, nk_rgb(130, 30, 30))
                          .set(nkx::style(ctx).button.text_normal, nk_rgb(255, 255, 255))
                          .set(nkx::style(ctx).button.text_hover, nk_rgb(255, 255, 255));
                    (void)nkx::button(ctx, "Delete");
                }
                (void)nkx::button(ctx, "Cancel");
            }

            heading(ctx, app, "nkx_style_override: rounded and flat buttons");
            nkx_row(ctx, 25, 3) {
                nkx_style_override(nkx::style(ctx).button.rounding, 10.0f) {
                    (void)nkx::button(ctx, "Rounded");
                }
                nkx_style_override(nkx::style(ctx).button.normal, nkx::item_hide) {
                    (void)nkx::button(ctx, "Flat");
                }
                (void)nkx::button(ctx, "Normal");
            }

            heading(ctx, app, "nkx_disabled(ctx, !can_save)");
            nkx_row(ctx, 25, nkx::fill, nkx::px(90)) {
                nkx::checkbox(ctx, app.can_save, "Allow saving");
                nkx_disabled(ctx, !app.can_save) {
                    (void)nkx::button(ctx, "Save");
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

    const nkx::context_ref ctx(app->ctx);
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
