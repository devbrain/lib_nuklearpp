#pragma once

/**
 * @file media.hh
 * @brief The icons and images of Nuklear's own examples (example/icon, example/images), loaded once the renderer
 * exists; the Button Demo, Basic Demo and File Browser windows use them
 */

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>

#include <array>
#include <string>

namespace gallery {
    struct media {
        // extended.c
        nkx::sdlpp::texture unchecked, checked, rocket, cloud, pen, play, pause, stop, prev, next, tools, dir, copy,
            convert, del, edit;
        std::array<nkx::sdlpp::texture, 9> images;
        std::array<nkx::sdlpp::texture, 6> menu; ///< the pie menu's icons

        // file_browser.c
        nkx::sdlpp::texture home, desktop, computer, default_file, text_file, music_file, font_file, img_file,
            movie_file;

        std::string error; ///< why loading failed (the first file that failed), empty when all loaded

        [[nodiscard]] bool ready() const { return error.empty(); }

        /// Loads every file from the fetched Nuklear sources (NUKLEARPP_NUKLEAR_EXAMPLE_DIR)
        void load(sdlpp::renderer& renderer);
    };

    /// Shown in place of a window's contents when the media didn't load; true if so
    [[nodiscard]] bool media_missing(nkx::context_ref ctx, const media& m);
}
