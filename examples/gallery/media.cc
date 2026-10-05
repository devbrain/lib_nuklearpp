/**
 * @file media.cc
 * @brief Loading the icons and images of Nuklear's examples
 */

#include "media.hh"

#include <filesystem>
#include <utility>

namespace gallery {
    void media::load(sdlpp::renderer& renderer) {
        const std::filesystem::path root = NUKLEARPP_NUKLEAR_EXAMPLE_DIR;
        const auto file = [&](nkx::sdlpp::texture& texture, const std::filesystem::path& path) {
            if (!error.empty()) {
                return;
            }
            if (auto loaded = nkx::sdlpp::texture::load(renderer, root / path)) {
                texture = std::move(*loaded);
            } else {
                error = loaded.error();
            }
        };
        const std::pair<nkx::sdlpp::texture*, const char*> icons[] = {
            {&unchecked, "unchecked"}, {&checked, "checked"}, {&rocket, "rocket"}, {&cloud, "cloud"},
            {&pen, "pen"}, {&play, "play"}, {&pause, "pause"}, {&stop, "stop"}, {&prev, "prev"},
            {&next, "next"}, {&tools, "tools"}, {&dir, "directory"}, {&copy, "copy"}, {&convert, "export"},
            {&del, "delete"}, {&edit, "edit"}, {&menu[0], "home"}, {&menu[1], "phone"}, {&menu[2], "plane"},
            {&menu[3], "wifi"}, {&menu[4], "settings"}, {&menu[5], "volume"},
            {&home, "home"}, {&desktop, "desktop"}, {&computer, "computer"}, {&default_file, "default"},
            {&text_file, "text"}, {&music_file, "music"}, {&font_file, "font"}, {&img_file, "img"},
            {&movie_file, "movie"},
        };
        for (const auto& [texture, name] : icons) {
            file(*texture, std::filesystem::path("icon") / (std::string(name) + ".png"));
        }
        for (std::size_t i = 0; i < images.size(); ++i) {
            file(images[i], std::filesystem::path("images") / ("image" + std::to_string(i + 1) + ".png"));
        }
    }

    bool media_missing(nkx::context_ref ctx, const media& m) {
        if (m.ready()) {
            return false;
        }
        nkx_row(ctx, 1) { nkx::label_wrap(ctx, "The images didn't load: ", m.error); }
        return true;
    }
}
