#pragma once

/**
 * @file ui_frames.hh
 * @brief Test harness for the toolkit: whole frames with input inside a toolkit frame, and the text drawn
 */

#include <nuklearpp/ui/ui.hh>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "widget_frames.hh"

namespace ui_test {
    /// Whole frames with input, a toolkit frame, and the text every window drew
    struct menu_frames {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        std::unique_ptr<nkx::ui::context> ui;
        struct text {
            std::string s;
            float x, y;
        };
        std::vector<text> texts;
        std::vector<struct nk_rect> fills; ///< the filled rectangles drawn last frame
        std::vector<struct nk_color> fill_colors; ///< their colors
        std::vector<int> image_ids; ///< the handle ids of the images drawn last frame

        menu_frames() {
            nk_init_default(&ctx, &font);
            ui = std::make_unique<nkx::ui::context>(nkx::context_ref(&ctx));
        }
        ~menu_frames() {
            ui.reset();
            nk_free(&ctx);
        }
        menu_frames(const menu_frames&) = delete;
        menu_frames& operator=(const menu_frames&) = delete;

        template<typename Input, typename Body>
        void run(Input&& input, Body&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            nkx_ui_frame(*ui) {
                body(*ui);
            }
            texts.clear();
            fills.clear();
            fill_colors.clear();
            image_ids.clear();
            const struct nk_command* cmd = nullptr;
            nk_foreach(cmd, &ctx) {
                if (cmd->type == NK_COMMAND_RECT_FILLED) {
                    const auto* r = reinterpret_cast<const struct nk_command_rect_filled*>(cmd);
                    fills.push_back(nk_rect(r->x, r->y, r->w, r->h));
                    fill_colors.push_back(r->color);
                }
                if (cmd->type == NK_COMMAND_IMAGE) {
                    image_ids.push_back(reinterpret_cast<const struct nk_command_image*>(cmd)->img.handle.id);
                }
                if (cmd->type == NK_COMMAND_TEXT) {
                    const auto* t = reinterpret_cast<const struct nk_command_text*>(cmd);
                    texts.push_back({std::string(t->string, static_cast<std::size_t>(t->length)),
                                     static_cast<float>(t->x), static_cast<float>(t->y)});
                }
            }
            nk_clear(&ctx);
        }

        /// A point on the text `s` drawn last frame
        [[nodiscard]] std::optional<struct nk_vec2> where(const std::string& s) const {
            for (const text& t : texts) {
                if (t.s == s) {
                    return nk_vec2(t.x + 3, t.y + 3);
                }
            }
            return std::nullopt;
        }
    };

    inline auto move(float x, float y) {
        return [=](nk_context* c) { nk_input_motion(c, static_cast<int>(x), static_cast<int>(y)); };
    }
    inline auto button(nk_buttons b, float x, float y, bool down) {
        return [=](nk_context* c) {
            nk_input_motion(c, static_cast<int>(x), static_cast<int>(y));
            nk_input_button(c, b, static_cast<int>(x), static_cast<int>(y), down ? nk_true : nk_false);
        };
    }
    inline auto press(float x, float y) { return button(NK_BUTTON_LEFT, x, y, true); }
    inline auto release(float x, float y) { return button(NK_BUTTON_LEFT, x, y, false); }
    inline auto at(struct nk_vec2 p) { return move(p.x, p.y); }
    inline auto press_at(struct nk_vec2 p) { return press(p.x, p.y); }
    inline auto release_at(struct nk_vec2 p) { return release(p.x, p.y); }

    inline auto key(nk_keys k, bool down) {
        return [=](nk_context* c) { nk_input_key(c, k, down ? nk_true : nk_false); };
    }
}
