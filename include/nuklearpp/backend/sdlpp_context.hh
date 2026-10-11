#pragma once

/**
 * @file sdlpp_context.hh
 * @brief nkx::sdlpp::context: an owned Nuklear context drawn with lib_sdlpp's renderer, fed by SDL events
 */

#include <memory>
#include <string>

#include <nuklearpp/context.hh>
#include <nuklearpp/detail/expected.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp_sdlpp_export.h>

#include <sdlpp/events/events.hh>
#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/window.hh>

namespace nkx::sdlpp {
    class font;

    /// Options of nkx::sdlpp::context::create
    struct context_options {
        /// The window the UI is in: events of other windows are ignored, and text input (IME) is started and
        /// stopped on it. Null for a renderer without a window (a software renderer on a surface, tests).
        ::sdlpp::window* window = nullptr;
        /// Memory for the context and its buffers; default: malloc / free
        const struct nk_allocator* allocator = nullptr;
        bool anti_aliasing = true; ///< anti-aliased shapes and lines
        /// Rounds every vertex to a whole UI pixel before drawing, for pixel-exact UIs (pixel art, emulated old
        /// systems). Without anti-aliasing Nuklear grows filled rectangles by half a pixel up and left (an OpenGL
        /// convention); snapping puts their edges back where they were asked for, which matters once `scale` is 2
        /// or more.
        bool snap_to_pixels = false;
        /// UI scale: the UI is laid out in units of `scale` pixels (e.g. 2 on a HiDPI screen); mouse positions are
        /// divided by it. Load fonts at `size * scale` and draw them scaled down for crisp text.
        float scale = 1.0f;
    };

    /**
     * @brief The Nuklear context of an application drawn with lib_sdlpp: owns the nk_context, converts its frame
     * to triangles for the renderer, and turns SDL events into Nuklear input.
     *
     * @code
     * auto ui = nkx::sdlpp::context::create(renderer, {.window = &window});   // expected<unique_ptr<context>, string>
     *
     * // every frame
     * ui->begin_input();
     * while (auto e = sdlpp::event_queue::poll()) ui->handle_event(*e);     // or handle_sdl_event(SDL_Event)
     * ui->end_input();
     * draw(ui->ref());                                                      // nkx widgets, unchanged
     * renderer.clear(); ui->render(); renderer.present();
     * @endcode
     *
     * - A built-in font is set when the context is made (chosen at build time: NUKLEARPP_SDLPP_DEFAULT_FONT).
     * - The context can't be moved (Nuklear and the fonts keep pointers to it); it is made behind a unique_ptr.
     *   Destroy its fonts, textures and cursors first.
     * - ctx->userdata is left to the application.
     */
    class NKX_SDLPP_EXPORT context {
        public:
            [[nodiscard]] static expected <std::unique_ptr <context>, std::string> create(
                ::sdlpp::renderer& renderer, const context_options& options = {});

            ~context();
            context(const context&) = delete;
            context& operator=(const context&) = delete;

            /// What all nkx widgets take; the context converts to it too (`nkx::label(*ui, ...)`), as the toolkit's does
            [[nodiscard]] context_ref ref() noexcept;
            operator context_ref() noexcept { return ref(); } // NOLINT(google-explicit-constructor): by design
            [[nodiscard]] struct nk_context* native() noexcept;
            [[nodiscard]] ::sdlpp::renderer& renderer() noexcept;
            [[nodiscard]] const context_options& options() const noexcept;

            /// Starts collecting a frame's input (and measures the time since the last frame)
            void begin_input();
            /// Ends the frame's input: build the UI after this
            void end_input();

            /// Feeds an event from lib_sdlpp's event queue, as SDL gave it (the mouse is converted to the renderer's
            /// coordinates here: its logical presentation and scale, §28.9). True for an event Nuklear takes (input of
            /// a kind the UI reads), not whether the UI used it: ask nkx::wants_mouse and nkx::wants_keyboard (§31.16)
            bool handle_event(const ::sdlpp::event& e);
            /// Feeds a raw SDL event, for applications that poll SDL themselves (as handle_event, and its result)
            bool handle_sdl_event(const SDL_Event& e);

            /**
             * @brief Draws the frame built since end_input and clears it for the next one: converts Nuklear's
             * commands to triangles, uploads new glyphs, and draws them with the renderer (clip rect restored).
             * Also starts or stops SDL text input as a text field gains or loses the keyboard.
             */
            [[nodiscard]] expected <void, std::string> render();

            /// The built-in font (none when built with NUKLEARPP_SDLPP_DEFAULT_FONT=none); `nkx::set_font(ctx, f)` sets
            /// any font as the context's
            [[nodiscard]] font_ref default_font() const noexcept;

            struct impl;

        private:
            explicit context(std::unique_ptr <impl> state);
            std::unique_ptr <impl> m_impl;

            friend class font;
    };
}
