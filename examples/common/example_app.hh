#pragma once

/**
 * @file example_app.hh
 * @brief The application loop every example shares: a window, a renderer and an nkx::sdlpp::context
 *
 * An example derives from examples::app and writes only its UI:
 *
 * @code
 * class hello_app : public examples::app {
 *     public:
 *         hello_app() : app({.title = "Hello", .width = 800, .height = 600}) {}
 *     protected:
 *         void build(nkx::context_ref ctx) override {
 *             nkx_window(ctx, "Hello", nk_rect(50, 50, 200, 100), nkx::window_flags::title) {
 *                 nkx_row(ctx, 30, 1) { nkx::label(ctx, "Hello, world"); }
 *             }
 *         }
 * };
 * SDLPP_MAIN(hello_app)
 * @endcode
 *
 * Nuklear's input frame spans the events between two renders: input opens after a render and closes before the
 * next UI is built. ESC quits.
 *
 * Setting NKX_EXAMPLE_SCREENSHOT=<file.bmp> saves the window's contents after a few frames and quits (the frame
 * number is NKX_EXAMPLE_SCREENSHOT_FRAME, 5 by default): handy for smoke tests and documentation.
 *
 * NKX_EXAMPLE_INPUT plays mouse input first, as real events through the backend, one action a frame; steps are
 * separated by ';', coordinates are UI units:
 *   move X Y | down | up | rdown | rup | click X Y | dclick X Y | tap X Y (pressed and released in one frame) |
 *   wheel DX DY (notches; DY up is positive) | key KEYS (to the toolkit: Tab, Alt, Alt+F, Shift+Tab, Enter, Esc,
 *   Space, Up, Down, Left, Right, Del, Plus, F1..F12, a letter) | type TEXT (typed into the focused text field) |
 *   wait N (frames) | shot FILE.bmp
 * The screenshot is then taken NKX_EXAMPLE_SCREENSHOT_FRAME frames after the script ends.
 */

#include <sdlpp/app/game_application.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/backend/sdlpp_toolkit.hh>
#include <nuklearpp/ui/ui.hh>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <sstream>
#include <string>

namespace examples {
    struct app_config {
        const char* title = "nuklearpp example";
        int width = 1280;  ///< the SDL window's size in pixels
        int height = 800;
        struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f}; ///< behind the windows
        float scale = 1.0f;          ///< window pixels per UI unit: 2 lays out 640x480 in a 1280x960 window
        bool anti_aliasing = true;   ///< off for pixel-exact shapes
        bool snap_to_pixels = false; ///< whole-pixel geometry (see nkx::sdlpp::context_options)
        bool escape_quits = true;    ///< Escape with no toolkit menu, popup or modal open quits (else it is a key)
    };

    class app : public sdlpp::game_application {
        public:
            explicit app(app_config config)
                : m_config(config) {
            }

        protected:
            /// Once, after the context exists: load fonts, textures, cursors
            virtual void setup(nkx::sdlpp::context& ui) { (void)ui; }

            /// Every frame: the whole UI, inside the toolkit's frame (toolkit())
            virtual void build(nkx::context_ref ctx) = 0;

            /// Every frame, after the UI is built and before it is rendered (for example to set the cursor)
            virtual void before_render(nkx::context_ref ctx) { (void)ctx; }

            /// At exit: release everything that belongs to the context or the renderer (fonts, textures, cursors)
            virtual void teardown() noexcept {}

            /// The backend context (valid from setup() to teardown())
            [[nodiscard]] nkx::sdlpp::context& ui() noexcept { return *m_ui; }

            /// The toolkit's context (docs/design/toolkit.md; valid from setup() to teardown()): build() runs inside
            /// its frame
            [[nodiscard]] nkx::ui::context& toolkit() noexcept { return *m_toolkit; }

        private:
            sdlpp::window_config get_window_config() final {
                return {m_config.title, m_config.width, m_config.height, sdlpp::window_flags::resizable, 60};
            }

            void on_ready() final {
                auto made = nkx::sdlpp::context::create(get_renderer(), {.window = &get_window(),
                                                                         .anti_aliasing = m_config.anti_aliasing,
                                                                         .snap_to_pixels = m_config.snap_to_pixels,
                                                                         .scale = m_config.scale});
                if (!made) {
                    SDL_Log("%s", made.error().c_str());
                    quit();
                    return;
                }
                m_ui = std::move(*made);
                m_toolkit = std::make_unique<nkx::ui::context>(m_ui->ref());
                setup(*m_ui);
                m_ui->begin_input();
            }

            void handle_event(const sdlpp::event& e) final {
                if (!m_ui) {
                    return;
                }
                if (e.type() == sdlpp::event_type::key_down && e.raw().key.key == SDLK_ESCAPE) {
                    if (e.raw().key.repeat) {
                        return; // held: once
                    }
                    // Escape closes the toolkit's menu, popup or modal; with none open it quits
                    if (m_toolkit && (m_toolkit->wants_escape() || !m_config.escape_quits)) {
                        m_toolkit->key_escape();
                    } else {
                        quit();
                    }
                    return;
                }
                if (m_toolkit) {
                    nkx::sdlpp::toolkit_event(*m_toolkit, e.raw()); // the toolkit's keys
                }
                SDL_Event raw = e.raw();
                SDL_ConvertEventToRenderCoordinates(get_renderer().get(), &raw);
                m_ui->handle_sdl_event(raw);
            }

            /// A script's `key` step: modifiers joined by '+' to a key ("Alt" alone is Alt pressed and released)
            void play_key(const std::string& keys) {
                using nkx::ui::key;
                nkx::ui::modifiers mods;
                std::string rest = keys;
                std::string last;
                while (!rest.empty()) {
                    const std::size_t plus = rest.find('+');
                    last = rest.substr(0, plus);
                    rest = plus == std::string::npos ? std::string{} : rest.substr(plus + 1);
                    if (!rest.empty()) {
                        if (last == "Ctrl") mods.ctrl = true;
                        if (last == "Shift") mods.shift = true;
                        if (last == "Alt") mods.alt = true;
                    }
                }
                key k = key::none;
                char32_t ch = 0;
                if (last == "Alt") k = key::alt;
                else if (last == "Tab") k = key::tab;
                else if (last == "Enter") k = key::enter;
                else if (last == "Esc") k = key::escape;
                else if (last == "Plus") { k = key::character; ch = '+'; }
                else if (last == "Del") k = key::del;
                else if (last == "Space") k = key::space;
                else if (last == "Up") k = key::up;
                else if (last == "Down") k = key::down;
                else if (last == "Left") k = key::left;
                else if (last == "Right") k = key::right;
                else if (last.size() >= 2 && last[0] == 'F') k = static_cast<key>(static_cast<int>(key::f1) + std::atoi(last.c_str() + 1) - 1);
                else if (const char32_t c = one_character(last); c != 0) {
                    k = key::character; // a letter of any script ("Alt+П"), a digit, a symbol
                    ch = c;
                }
                if (k != key::none && m_toolkit) {
                    m_toolkit->key_event(k, true, mods, ch);
                    m_toolkit->key_event(k, false, mods, ch);
                }
            }

            /// The one character `s` is (UTF-8), or 0
            [[nodiscard]] static char32_t one_character(std::string_view s) {
                if (s.empty()) {
                    return 0;
                }
                const auto lead = static_cast<unsigned char>(s[0]);
                const std::size_t n = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : 4;
                if (s.size() != n) {
                    return 0;
                }
                char32_t c = n == 1 ? lead : lead & (0x7F >> n);
                for (std::size_t i = 1; i < n; ++i) {
                    c = (c << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
                }
                return c;
            }

            void on_update(float) final {
                if (!m_ui) {
                    return;
                }
                m_ui->end_input();
                // Popups stay on the screen
                int w = 0, h = 0;
                if (SDL_GetRenderOutputSize(get_renderer().get(), &w, &h)) {
                    m_toolkit->set_viewport(nk_rect(0, 0, static_cast<float>(w) / m_config.scale,
                                                    static_cast<float>(h) / m_config.scale));
                }
                nkx_ui_frame(*m_toolkit) {
                    build(m_ui->ref());
                }
            }

            void on_render(sdlpp::renderer& r) final {
                if (!m_ui) {
                    return;
                }
                const struct nk_colorf& bg = m_config.background;
                SDL_SetRenderDrawColorFloat(r.get(), bg.r, bg.g, bg.b, bg.a);
                SDL_RenderClear(r.get());
                before_render(m_ui->ref());
                if (auto drawn = m_ui->render(); !drawn) {
                    SDL_Log("%s", drawn.error().c_str());
                }
                if (!m_pending_shot.empty()) {
                    save_frame(r, m_pending_shot.c_str());
                    m_pending_shot.clear();
                }
                take_screenshot(r);
                r.present();
                m_ui->begin_input();
                play_script();
            }

            void on_quit() noexcept final {
                if (m_ui) {
                    teardown();
                }
                m_toolkit.reset();
                m_ui.reset(); // before lib_sdlpp destroys the renderer
            }

            /// NKX_EXAMPLE_SCREENSHOT: saves the frame and quits, once the chosen frame after the input script is reached
            void take_screenshot(sdlpp::renderer& r) {
                const char* path = std::getenv("NKX_EXAMPLE_SCREENSHOT");
                if (path == nullptr || !script_done()) {
                    return;
                }
                const char* frame = std::getenv("NKX_EXAMPLE_SCREENSHOT_FRAME");
                const int wanted = frame != nullptr ? std::atoi(frame) : 5;
                if (++m_frames < wanted) {
                    return;
                }
                save_frame(r, path);
                quit();
            }

            static void save_frame(sdlpp::renderer& r, const char* path) {
                if (SDL_Surface* shot = SDL_RenderReadPixels(r.get(), nullptr)) {
                    if (!SDL_SaveBMP(shot, path)) {
                        SDL_Log("can't save %s: %s", path, SDL_GetError());
                    }
                    SDL_DestroySurface(shot);
                }
            }

            [[nodiscard]] bool script_done() {
                if (!m_script_loaded) {
                    m_script_loaded = true;
                    if (const char* script = std::getenv("NKX_EXAMPLE_INPUT")) {
                        std::string text(script);
                        for (std::size_t start = 0; start <= text.size();) {
                            const std::size_t end = std::min(text.find(';', start), text.size());
                            const std::string step = text.substr(start, end - start);
                            if (step.find_first_not_of(" \t") != std::string::npos) {
                                m_script.push_back(step);
                            }
                            start = end + 1;
                        }
                    }
                }
                return m_script.empty() && m_wait == 0;
            }

            /// One mouse event, as SDL delivers it (window pixels)
            void send_mouse(SDL_EventType type, Uint8 button, Uint8 clicks) {
                SDL_Event e;
                std::memset(&e, 0, sizeof(e));
                e.type = type;
                const float x = m_mouse_x * m_config.scale;
                const float y = m_mouse_y * m_config.scale;
                const SDL_WindowID window = SDL_GetWindowID(get_window().get());
                if (type == SDL_EVENT_MOUSE_MOTION) {
                    e.motion.windowID = window;
                    e.motion.x = x;
                    e.motion.y = y;
                    e.motion.xrel = x - m_last_x;
                    e.motion.yrel = y - m_last_y;
                    m_last_x = x;
                    m_last_y = y;
                } else {
                    e.button.windowID = window;
                    e.button.button = button;
                    e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    e.button.clicks = clicks;
                    e.button.x = x;
                    e.button.y = y;
                }
                m_ui->handle_sdl_event(e);
            }

            /// Plays the input script's next action into the input frame that just opened
            void play_script() {
                if (script_done()) {
                    return;
                }
                if (m_wait > 0) {
                    --m_wait;
                    return;
                }
                while (!m_script.empty()) {
                    std::istringstream step(m_script.front());
                    std::string verb;
                    step >> verb;
                    if (verb == "dclick" || verb == "click") {
                        // A click spans frames: press now, release next frame (and press again for a double click)
                        float x = 0, y = 0;
                        step >> x >> y;
                        // The second click's press and release carry a click count of 2, as SDL reports them (the
                        // backend presses and releases Nuklear's double-click button with them)
                        m_script.front() = "up";
                        m_script.insert(m_script.begin() + 1, verb == "dclick" ? "down2" : "wait 0");
                        if (verb == "dclick") {
                            m_script.insert(m_script.begin() + 2, "up2");
                        }
                        m_mouse_x = x;
                        m_mouse_y = y;
                        send_mouse(SDL_EVENT_MOUSE_MOTION, 0, 0);
                        send_mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 1);
                        return;
                    }
                    m_script.pop_front();
                    if (verb == "move") {
                        step >> m_mouse_x >> m_mouse_y;
                        send_mouse(SDL_EVENT_MOUSE_MOTION, 0, 0);
                    } else if (verb == "down" || verb == "rdown" || verb == "down2") {
                        send_mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, verb == "rdown" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT,
                                   verb == "down2" ? 2 : 1);
                        return;
                    } else if (verb == "up" || verb == "rup" || verb == "up2") {
                        send_mouse(SDL_EVENT_MOUSE_BUTTON_UP, verb == "rup" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT,
                                   verb == "up2" ? 2 : 1);
                        return;
                    } else if (verb == "tap") {
                        step >> m_mouse_x >> m_mouse_y;
                        send_mouse(SDL_EVENT_MOUSE_MOTION, 0, 0);
                        send_mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 1);
                        send_mouse(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 1);
                        return;
                    } else if (verb == "type") {
                        // The rest of the step, as SDL's text input delivers it
                        std::string text;
                        std::getline(step >> std::ws, text);
                        SDL_Event e;
                        std::memset(&e, 0, sizeof(e));
                        e.type = SDL_EVENT_TEXT_INPUT;
                        e.text.windowID = SDL_GetWindowID(get_window().get());
                        e.text.text = text.c_str();
                        m_ui->handle_sdl_event(e);
                        return;
                    } else if (verb == "key") {
                        std::string keys;
                        step >> keys;
                        play_key(keys);
                        return;
                    } else if (verb == "wheel") {
                        float dx = 0, dy = 0;
                        step >> dx >> dy;
                        SDL_Event e;
                        std::memset(&e, 0, sizeof(e));
                        e.type = SDL_EVENT_MOUSE_WHEEL;
                        e.wheel.windowID = SDL_GetWindowID(get_window().get());
                        e.wheel.x = dx;
                        e.wheel.y = dy;
                        e.wheel.mouse_x = m_mouse_x * m_config.scale;
                        e.wheel.mouse_y = m_mouse_y * m_config.scale;
                        m_ui->handle_sdl_event(e);
                        return;
                    } else if (verb == "wait") {
                        step >> m_wait;
                        return;
                    } else if (verb == "shot") {
                        step >> m_pending_shot;
                        m_wait = 2; // let the frame with the input draw first
                        return;
                    }
                }
            }

            app_config m_config;
            std::unique_ptr<nkx::sdlpp::context> m_ui;
            std::unique_ptr<nkx::ui::context> m_toolkit;
            int m_frames = 0;
            std::deque<std::string> m_script;
            bool m_script_loaded = false;
            int m_wait = 0;
            float m_mouse_x = 0, m_mouse_y = 0, m_last_x = 0, m_last_y = 0;
            std::string m_pending_shot;
    };
}
