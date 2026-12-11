#pragma once

/**
 * @file sdlpp.hh
 * @brief The lib_sdlpp backend in one include: nkx::sdlpp::context (rendering, input), fonts, textures and system
 * cursors.
 *
 * The backend lives in the `nuklearpp_sdlpp` library. The toolkit glue, nkx::sdlpp::toolkit_event, is in
 * sdlpp_toolkit.hh, which is not included here because it also needs the `nuklearpp_ui` library. The context's input
 * translation, nkx::sdlpp::input_event, is in sdlpp_input.hh (included here), header-only, for hosts that draw Nuklear
 * themselves.
 */

/**
 * @namespace nkx::sdlpp
 * @brief The SDL3 backend, built on lib_sdlpp: Nuklear drawn with an SDL renderer and fed by SDL events.
 *
 * nkx::sdlpp::context owns a Nuklear context, turns SDL events into Nuklear input and draws each frame with
 * lib_sdlpp's renderer. nkx::sdlpp::font loads fonts of many formats (TrueType, Windows bitmap fonts, BGI stroke
 * fonts, BIOS fonts) through onyx_font; nkx::sdlpp::texture makes the images Nuklear draws; nkx::sdlpp::system_cursors
 * shows the system cursor the UI asks for; nkx::sdlpp::toolkit_event feeds keys to the toolkit (nkx::ui).
 *
 * @code
 * auto ui = nkx::sdlpp::context::create(renderer, {.window = &window}).value();
 * nkx::sdlpp::system_cursors cursors(*ui);
 * while (running) {
 *     ui->begin_input();
 *     while (auto e = sdlpp::event_queue::poll()) { ui->handle_event(*e); }
 *     ui->end_input();
 *     build_ui(*ui);
 *     cursors.apply();
 *     renderer.clear();
 *     (void)ui->render();
 *     renderer.present();
 * }
 * @endcode
 */

#include <nuklearpp/backend/sdlpp_context.hh>
#include <nuklearpp/backend/sdlpp_input.hh>
#include <nuklearpp/backend/sdlpp_cursor.hh>
#include <nuklearpp/backend/sdlpp_font.hh>
#include <nuklearpp/backend/sdlpp_texture.hh>
