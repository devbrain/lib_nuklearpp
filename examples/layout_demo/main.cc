/**
 * @file main.cc
 * @brief Tour of the nuklearpp layout API: rows, widths, column lists, spacing, minimum row height,
 *        groups (plain, titled, scrolled) and layout space, each in its own window
 */

#define SDL_MAIN_USE_CALLBACKS 1
#include <nuklearpp/backend/sdl3_main.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/backend/sdl3.hh>

#include <array>
#include <cstddef>
#include <memory>
#include <string>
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

    struct AppState {
        SDL_Window* window{nullptr};
        SDL_Renderer* renderer{nullptr};
        struct nk_context* ctx{nullptr}; // owned by the SDL3 backend (nk_sdl_init / nk_sdl_shutdown)
        struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f};

        // "Rows & widths"
        float volume{40.0f};

        // "Groups"
        int selected{0};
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
        int dragging{-1};
        struct nk_vec2 mouse_in_space{0, 0};
    };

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

    /// Section heading: one line in an accent color
    void heading(nk::context_ref ctx, const char* text) {
        nk_row(ctx, 22, 1) {
            nk_label_colored(ctx, text, NK_TEXT_LEFT, nk_rgb(255, 200, 90));
        }
    }

    // =========================================================================
    // Rows & widths
    // =========================================================================

    void rows_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Rows & widths", nk_rect(10, 10, 430, 780), window_style)) {
            heading(ctx, "nk_row(ctx, 25, 3): equal columns");
            nk_row(ctx, 25, 3) {
                nk_button_label(ctx, "One");
                nk_button_label(ctx, "Two");
                nk_button_label(ctx, "Three");
            }

            heading(ctx, "nk_row(ctx, 2): automatic height");
            nk_row(ctx, 2) {
                nk_label(ctx, "left", NK_TEXT_LEFT);
                nk_label(ctx, "right", NK_TEXT_RIGHT);
            }

            heading(ctx, "nk_row(ctx, 25, 3, 80.0f): 80 px columns");
            nk_row(ctx, 25, 3, 80.0f) {
                nk_button_label(ctx, "A");
                nk_button_label(ctx, "B");
                nk_button_label(ctx, "C");
            }

            heading(ctx, "nk_width: px, ratio, fill");
            nk_row(ctx, 25, 3) {
                nk_width(ctx, nk::px(80)) nk_button_label(ctx, "px(80)");
                nk_width(ctx, nk::ratio(0.25f)) nk_button_label(ctx, "ratio(.25)");
                nk_width(ctx, nk::fill) nk_button_label(ctx, "fill");
            }

            heading(ctx, "Column list: px(70) | fill | px(50)");
            nk_row(ctx, 25, nk::px(70), nk::fill, nk::px(50)) {
                nk_label(ctx, "Volume", NK_TEXT_LEFT);
                nk_slider_float(ctx, 0.0f, &app.volume, 100.0f, 1.0f);
                nk_labelf(ctx, NK_TEXT_RIGHT, "%.0f", static_cast<double>(app.volume));
            }

            heading(ctx, "ratio(.3) | ratio(.2) | fill");
            nk_row(ctx, 25, nk::ratio(0.3f), nk::ratio(0.2f), nk::fill) {
                nk_button_label(ctx, "30%");
                nk_button_label(ctx, "20%");
                nk_button_label(ctx, "rest");
            }

            heading(ctx, "px(60) | fill | fill(150): resize the window");
            nk_row(ctx, 25, nk::px(60), nk::fill, nk::fill(150)) {
                nk_button_label(ctx, "60 px");
                nk_button_label(ctx, "fill");
                nk_button_label(ctx, "fill(150)");
            }
            nk_row(ctx, 48, 1) {
                nk_label_wrap(ctx, "Fill columns share the rest equally; when the share drops below 150, "
                                   "fill(150) keeps 150 and plain fill gets what is left.");
            }

            heading(ctx, "nk::spacing: right-aligned button, a 20 px gap");
            nk_row(ctx, 25, nk::fill, nk::px(90)) {
                nk::spacing(ctx);
                nk_button_label(ctx, "OK");
            }
            nk_row(ctx, 25, 3) {
                nk_button_label(ctx, "Before");
                nk_width(ctx, nk::px(20)) nk::spacing(ctx);
                nk_width(ctx, nk::fill) nk_button_label(ctx, "After the gap");
            }

            heading(ctx, "nk_min_row_height(ctx, 40): taller automatic rows");
            nk_min_row_height(ctx, 40) {
                nk_row(ctx, 2) {
                    nk_button_label(ctx, "40 px");
                    nk_button_label(ctx, "tall");
                }
                nk_row(ctx, 25, 1) {
                    nk_button_label(ctx, "An explicit height ignores the minimum");
                }
            }

            heading(ctx, "nk::next_widget_bounds: outlined before drawing");
            nk_row(ctx, 30, 1) {
                const struct nk_rect next = nk::next_widget_bounds(ctx);
                nk_stroke_rect(nk_window_get_canvas(ctx), next, 3.0f, 1.5f, nk_rgb(255, 200, 90));
                nk_labelf(ctx, NK_TEXT_CENTERED, "x=%.0f y=%.0f w=%.0f h=%.0f",
                          static_cast<double>(next.x), static_cast<double>(next.y),
                          static_cast<double>(next.w), static_cast<double>(next.h));
            }
        }
    }

    // =========================================================================
    // Groups
    // =========================================================================

    void groups_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Groups", nk_rect(450, 10, 400, 450), window_style)) {
            heading(ctx, "Sidebar and content: two groups in one row");
            nk_row(ctx, 150, nk::px(110), nk::fill) {
                nk_group(ctx, "sidebar", nk::group_flags::border) {
                    for (std::size_t i = 0; i < sections.size(); ++i) {
                        nk_row(ctx, 22, 1) {
                            nk_bool is_selected = app.selected == static_cast<int>(i) ? nk_true : nk_false;
                            if (nk_selectable_label(ctx, sections[i], NK_TEXT_LEFT, &is_selected) && is_selected) {
                                app.selected = static_cast<int>(i);
                            }
                        }
                    }
                }
                // Titled group: "content" keeps the scroll state, the title follows the selection
                const auto selected = static_cast<std::size_t>(app.selected);
                nk_group(ctx, "content", sections[selected], nk::group_flags::border | nk::group_flags::title) {
                    nk_row(ctx, 60, 1) {
                        nk_label_wrap(ctx, section_texts[selected]);
                    }
                }
            }

            heading(ctx, "Scrolled group: you own the nk_scroll");
            nk_row(ctx, 25, 3) {
                if (nk_button_label(ctx, "Add line")) {
                    app.log_lines.push_back("Event " + std::to_string(app.log_lines.size() + 1));
                }
                if (nk_button_label(ctx, "Top")) {
                    app.log_scroll.y = 0;
                }
                if (nk_button_label(ctx, "Bottom")) {
                    // Nuklear clamps the offset when the group ends, so "far enough" is enough
                    // (this frame draws past the end; the next ones are clamped)
                    app.log_scroll.y = 1'000'000;
                }
            }
            nk_row(ctx, 120, 1) {
                nk_group(ctx, app.log_scroll, "Log", nk::group_flags::border | nk::group_flags::title) {
                    for (const std::string& line : app.log_lines) {
                        nk_row(ctx, 18, 1) {
                            nk_label(ctx, line.c_str(), NK_TEXT_LEFT);
                        }
                    }
                }
            }
            nk_row(ctx, 1) {
                nk_labelf(ctx, NK_TEXT_LEFT, "log_scroll.y = %u", app.log_scroll.y);
            }
        }
    }

    // =========================================================================
    // Cards: groups in a loop
    // =========================================================================

    void cards_window(nk::context_ref ctx, AppState& app) {
        if (auto win = nk::window(ctx, "Cards", nk_rect(450, 470, 400, 320), window_style)) {
            heading(ctx, "A grid of groups: 2 rows of 3 cells");
            for (std::size_t r = 0; r < 2; ++r) {
                nk_row(ctx, 120, 3) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        const std::size_t i = r * 3 + c;
                        // names must be unique within the window: they key each group's scroll state
                        const std::string name = "card " + std::to_string(i + 1);
                        nk_group(ctx, name, nk::group_flags::border | nk::group_flags::title) {
                            nk_row(ctx, 1) {
                                nk_labelf(ctx, NK_TEXT_LEFT, "%zu%%", app.progress[i]);
                            }
                            nk_row(ctx, 18, 1) {
                                nk_progress(ctx, &app.progress[i], 100, nk_true);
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
        if (auto win = nk::window(ctx, "Layout space", nk_rect(860, 10, 410, 470), window_style)) {
            heading(ctx, "Drag the nodes by their title bar");
            {
                nk::space space(ctx, 340);
                const struct nk_rect area = space.bounds();
                struct nk_command_buffer* canvas = nk_window_get_canvas(ctx);
                const struct nk_input& in = ctx.native()->input;
                constexpr float header = 24.0f;

                // Dragging: start on a title bar, follow the mouse while the button is held
                if (app.dragging < 0) {
                    for (std::size_t i = 0; i < app.nodes.size(); ++i) {
                        const struct nk_rect& b = app.nodes[i].bounds;
                        if (nk_input_has_mouse_click_down_in_rect(&in, NK_BUTTON_LEFT,
                                                                  space.to_screen(nk_rect(b.x, b.y, b.w, header)),
                                                                  nk_true)) {
                            app.dragging = static_cast<int>(i);
                        }
                    }
                } else if (nk_input_is_mouse_down(&in, NK_BUTTON_LEFT)) {
                    struct nk_rect& b = app.nodes[static_cast<std::size_t>(app.dragging)].bounds;
                    b.x = NK_CLAMP(0.0f, b.x + in.mouse.delta.x, area.w - b.w);
                    b.y = NK_CLAMP(0.0f, b.y + in.mouse.delta.y, area.h - b.h);
                } else {
                    app.dragging = -1;
                }
                app.mouse_in_space = space.to_local(in.mouse.pos);

                // Background grid and links, drawn before the nodes so the nodes cover them
                nk_fill_rect(canvas, area, 0, nk_rgb(30, 34, 40));
                for (float x = 0; x < area.w; x += 32.0f) {
                    nk_stroke_line(canvas, area.x + x, area.y, area.x + x, area.y + area.h, 1.0f, nk_rgb(45, 50, 58));
                }
                for (float y = 0; y < area.h; y += 32.0f) {
                    nk_stroke_line(canvas, area.x, area.y + y, area.x + area.w, area.y + y, 1.0f, nk_rgb(45, 50, 58));
                }
                for (const link& l : app.links) {
                    const struct nk_rect a = space.to_screen(app.nodes[static_cast<std::size_t>(l.from)].bounds);
                    const struct nk_rect b = space.to_screen(app.nodes[static_cast<std::size_t>(l.to)].bounds);
                    const float ax = a.x + a.w;
                    const float ay = a.y + a.h / 2;
                    const float bx = b.x;
                    const float by = b.y + b.h / 2;
                    nk_stroke_curve(canvas, ax, ay, ax + 60, ay, bx - 60, by, bx, by, 2.0f, nk_rgb(110, 170, 255));
                }

                // Nodes: one group per nk_at
                for (const node& n : app.nodes) {
                    nk_at(ctx, n.bounds) {
                        nk_group(ctx, n.name, nk::group_flags::border | nk::group_flags::title |
                                              nk::group_flags::no_scrollbar) {
                            nk_row(ctx, 1) {
                                nk_labelf(ctx, NK_TEXT_LEFT, "at %.0f, %.0f",
                                          static_cast<double>(n.bounds.x), static_cast<double>(n.bounds.y));
                            }
                            nk_row(ctx, 20, 2) {
                                nk_button_label(ctx, "in");
                                nk_button_label(ctx, "out");
                            }
                        }
                    }
                }
            }
            nk_row(ctx, 1) {
                nk_labelf(ctx, NK_TEXT_LEFT, "Mouse in space coordinates: %.0f, %.0f",
                          static_cast<double>(app.mouse_in_space.x), static_cast<double>(app.mouse_in_space.y));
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
