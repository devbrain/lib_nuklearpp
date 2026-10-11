#pragma once

/**
 * @file sdlpp_context.hh
 * @brief nkx::sdlpp::context: an owned Nuklear context drawn with lib_sdlpp's renderer and fed by SDL events.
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

    /// Options of nkx::sdlpp::context::create.
    struct context_options {
        /// The window the UI is in: events of other windows are ignored, and text input (IME) is started and
        /// stopped on it. Null for a renderer without a window (a software renderer on a surface, tests); then every
        /// event is taken and text input is never started or stopped.
        ::sdlpp::window* window = nullptr;
        /// Memory for the context and its buffers; null (the default) uses malloc and free. The struct is copied,
        /// but whatever its userdata points to (e.g. an nkx::generic_allocator) must outlive the context.
        const struct nk_allocator* allocator = nullptr;
        bool anti_aliasing = true; ///< Anti-aliased shapes and lines.
        /// Rounds every vertex to a whole UI pixel before drawing, for pixel-exact UIs (pixel art, emulated old
        /// systems). Without anti-aliasing Nuklear grows filled rectangles by half a pixel up and left (an OpenGL
        /// convention); snapping puts their edges back where they were asked for, which matters once `scale` is 2
        /// or more.
        bool snap_to_pixels = false;
        /// UI scale: the UI is laid out in units of `scale` pixels (e.g. 2 on a HiDPI screen); mouse positions are
        /// divided by it, and the renderer's scale is set to it while drawing, so everything, text included, is
        /// drawn `scale` times larger. Fonts are measured in layout units: load a font at the size it should have
        /// in the layout (a bitmap font then shows each of its pixels as `scale` x `scale` screen pixels, so whole
        /// scales keep it crisp). Must be positive: a debug build traps, a release build's create() returns an
        /// error.
        float scale = 1.0f;
    };

    /**
     * @brief The Nuklear context of an application drawn with lib_sdlpp: owns the nk_context, converts its frame
     * to triangles for the renderer, and turns SDL events into Nuklear input.
     *
     * It also connects Nuklear's clipboard to SDL's and starts SDL text input (for IMEs and on-screen keyboards) while
     * a text field has the keyboard.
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
     * - The style starts as Nuklear's default, except that check boxes and radio buttons draw their mark in the
     *   text's color (Nuklear's own is darker than the box, so a checked box reads as empty).
     * - A built-in font is set when the context is made, chosen at build time with NUKLEARPP_SDLPP_DEFAULT_FONT
     *   (a BIOS font, Nuklear's ProggyClean, or none). With none, set a font before feeding events (a debug build
     *   checks).
     * - The context can't be copied or moved (Nuklear and the fonts keep pointers to it); it is made behind a
     *   unique_ptr. Destroy its fonts, textures and cursors first.
     * - The nk_context's userdata is left to the application.
     */
    class NKX_SDLPP_EXPORT context {
        public:
            /**
             * @brief Creates a context drawing with `renderer`.
             * @param renderer The renderer; it must outlive the context.
             * @param options  The window, allocator, anti-aliasing, pixel snapping and scale.
             * @return The context, or an error message if Nuklear can't be initialized or the built-in font can't be
             *         loaded.
             */
            [[nodiscard]] static expected <std::unique_ptr <context>, std::string> create(
                ::sdlpp::renderer& renderer, const context_options& options = {});

            /// Frees the Nuklear context and its buffers; fonts still alive are detached and stop uploading glyphs.
            ~context();
            context(const context&) = delete;
            context& operator=(const context&) = delete;

            /// Returns the reference all nkx widgets take; the context also converts to it (`nkx::label(*ui, ...)`),
            /// as the toolkit's context does.
            [[nodiscard]] context_ref ref() noexcept;
            /// Same as ref().
            operator context_ref() noexcept { return ref(); } // NOLINT(google-explicit-constructor): by design
            /// Returns the Nuklear context, for calling Nuklear directly.
            [[nodiscard]] struct nk_context* native() noexcept;
            /// Returns the renderer the context draws with.
            [[nodiscard]] ::sdlpp::renderer& renderer() noexcept;
            /// Returns the options the context was created with.
            [[nodiscard]] const context_options& options() const noexcept;

            /// Starts collecting a frame's input, and sets Nuklear's delta_time_seconds to the time since the
            /// previous call (nkx::delta_time).
            void begin_input();
            /// Ends the frame's input; build the UI after this.
            void end_input();

            /**
             * @brief Feeds an event from lib_sdlpp's event queue, between begin_input() and end_input().
             *
             * Mouse positions are converted to the renderer's coordinates (its logical presentation and scale), then
             * divided by context_options::scale. With Alt held, the keys that edit text are withheld from Nuklear, as
             * nkx::text_edit_mods says.
             *
             * @param e The event, as SDL gave it.
             * @return True for an event Nuklear takes (input of a kind the UI reads, for the context's window), not
             *         whether the UI used it: ask nkx::wants_mouse and nkx::wants_keyboard for that.
             * @pre A font is set (a debug build checks).
             */
            bool handle_event(const ::sdlpp::event& e);
            /**
             * @brief As handle_event(), for a raw SDL event, for applications that poll SDL themselves.
             * @param e The event, as SDL gave it.
             * @return True for an event Nuklear takes.
             */
            bool handle_sdl_event(const SDL_Event& e);

            /**
             * @brief Draws the frame built since end_input() and clears it for the next one.
             *
             * Converts Nuklear's commands to triangles, uploads new glyphs of the context's fonts, and draws them with
             * the renderer. The renderer's clip rectangle, scale and draw blend mode are restored afterwards. Also
             * starts or stops SDL text input as a text field gains or loses the keyboard. The frame is cleared even
             * when drawing fails.
             *
             * @return Nothing, or an error message if Nuklear's conversion or a draw call failed.
             */
            [[nodiscard]] expected <void, std::string> render();

            /// Returns the built-in font (a null font_ref when built with NUKLEARPP_SDLPP_DEFAULT_FONT=none);
            /// `nkx::set_font(ctx, f)` sets any font as the context's.
            [[nodiscard]] font_ref default_font() const noexcept;

            struct impl; // the implementation's state (opaque)

        private:
            explicit context(std::unique_ptr <impl> state);
            std::unique_ptr <impl> m_impl;

            friend class font;
    };
}
