/**
 * @file 07_drawing.cc
 * @brief Tutorial, chapter 7: a canvas, custom widgets, cells, images made from pixels, and the BIOS fonts
 *
 * See docs/tutorial/07-drawing.md.
 */

#include "example_app.hh"

#include <sdlpp/app/entry_point.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class drawing_app : public examples::app {
    public:
        drawing_app()
            : app({.title = "Chapter 7: drawing", .width = 780, .height = 440}) {
        }

    protected:
        // Once, when the context exists: make the texture and load the fonts
        void setup(nkx::sdlpp::context& ui) override {
            if (auto made = make_tiles(ui.renderer())) {
                m_tiles = std::move(*made);
            } else {
                SDL_Log("%s", made.error().c_str());
            }
            if (auto loaded = nkx::sdlpp::font::load(ui, nkx::sdlpp::bios_font::ega_8x14)) {
                m_medium = std::move(*loaded);
            }
            if (auto loaded = nkx::sdlpp::font::load(ui, nkx::sdlpp::bios_font::cga_8x8)) {
                m_small = std::move(*loaded);
            }
        }

        // Fonts and textures belong to the context and the renderer: they go first
        void teardown() noexcept override {
            m_small.reset();
            m_medium.reset();
            m_tiles = nkx::sdlpp::texture{};
        }

        void build(nkx::context_ref ctx) override {
            sketch_window(ctx);
            images_window(ctx);
        }

    private:
        static constexpr auto window_flags = nkx::window_flags::title | nkx::window_flags::border |
                                             nkx::window_flags::movable;

        struct stroke {
            nkx::color color;
            std::vector<nkx::point> points; // relative to the sketch area's corner
        };

        // ------------------------------------------------------------------ the sketch window

        void sketch_window(nkx::context_ref ctx) {
            nkx_window(ctx, "Sketch", nkx::rect(20, 20, 380, 400), window_flags) {
                nkx_row(ctx, 28, nkx::px(28), nkx::px(28), nkx::px(28), nkx::px(28), nkx::fill, nkx::px(70)) {
                    for (const nkx::color& color : palette) {
                        color_swatch(ctx, color);
                    }
                    nkx::label(ctx, nkx::align::right, m_strokes.size(), " strokes ");
                    if (nkx::button(ctx, "Clear")) {
                        m_strokes.clear();
                    }
                }
                nkx_row(ctx, 300, 1) {
                    sketch_area(ctx);
                }
            }
        }

        // A widget of our own: a round swatch that picks the pen color when clicked
        void color_swatch(nkx::context_ref ctx, nkx::color color) {
            const nkx::custom_widget_result w = nkx::custom_widget(ctx);
            if (w.visible) {
                const nkx::canvas c = w.canvas(); // (0, 0) is the cell's top-left corner
                const nkx::point center{w.bounds.w / 2, w.bounds.h / 2};
                c.fill_circle(center, 10, color);
                if (color == m_pen) {
                    c.stroke_circle(center, 13, nkx::color{255, 255, 255}, {.thickness = 2});
                } else if (w.hovered) {
                    c.stroke_circle(center, 13, nkx::color{150, 150, 150});
                }
            }
            if (w) { // tests as `clicked`
                m_pen = color;
            }
        }

        // The drawing surface: shapes from the canvas, input from the custom widget
        void sketch_area(nkx::context_ref ctx) {
            const nkx::custom_widget_result w = nkx::custom_widget(ctx);
            const nkx::point mouse = nkx::input(ctx).mouse_position() - w.bounds.position();

            // Input: while the left button is held over the area, add the mouse position to the current stroke
            if (w.active && !m_drawing) {
                m_strokes.push_back({m_pen, {}});
            }
            m_drawing = w.active;
            if (w.active) {
                m_strokes.back().points.push_back(mouse);
            }
            if (!w.visible) {
                return;
            }

            // Drawing: the background, a grid, the strokes, and a cursor ring
            const nkx::canvas c = w.canvas();
            const float width = w.bounds.w;
            const float height = w.bounds.h;
            c.fill_rect({0, 0, width, height}, nkx::color{250, 248, 240}, {.rounding = 6});
            for (float x = 20; x < width; x += 20) {
                c.line({x, 0}, {x, height}, nkx::color{225, 225, 235});
            }
            for (float y = 20; y < height; y += 20) {
                c.line({0, y}, {width, y}, nkx::color{225, 225, 235});
            }

            const auto clip = c.clip({0, 0, width, height}); // nothing drawn below spills out of the area
            for (const stroke& s : m_strokes) {
                if (s.points.size() >= 2) {
                    c.polyline(s.points, s.color, {.thickness = 3});
                } else {
                    c.fill_circle(s.points.front(), 2, s.color); // a click without a drag: a dot
                }
            }
            if (w.hovered) {
                c.stroke_circle(mouse, 6, m_pen);
            }
            c.stroke_rect({0, 0, width, height}, nkx::color{120, 120, 120}, {.thickness = 2, .rounding = 6});
        }

        // ------------------------------------------------------------------ the images and fonts window

        void images_window(nkx::context_ref ctx) {
            nkx_window(ctx, "Images and fonts", nkx::rect(410, 20, 350, 400), window_flags) {
                if (m_tiles) {
                    // The whole texture, a tinted copy, and two of its quarters, each in a 64-pixel cell
                    nkx_row(ctx, 64, nkx::px(64), nkx::px(64), nkx::px(64), nkx::px(64)) {
                        nkx::image(ctx, m_tiles.image());
                        nkx::image(ctx, {.tint = m_tint}, m_tiles.image());
                        nkx::image(ctx, m_tiles.sub_image({0, 0, 16, 16}));
                        nkx::image(ctx, m_tiles.sub_image({16, 16, 16, 16}));
                    }
                    // Images work as icons, wherever a symbol does
                    nkx_row(ctx, 30, 1) {
                        if (nkx::button(ctx, m_tiles.sub_image({16, 0, 16, 16}), "Change the tint")) {
                            m_tint = m_tint == tints[0] ? tints[1] : tints[0];
                        }
                    }
                }

                // A cell to draw in, without input: a banner
                nkx_row(ctx, 44, 1) {
                    const nkx::cell_result banner = nkx::cell(ctx);
                    if (banner.visible) {
                        const nkx::canvas c(ctx, banner.bounds);
                        const nkx::rect all{0, 0, banner.bounds.w, banner.bounds.h};
                        c.fill_rect_gradient(all, nkx::color{40, 90, 160}, nkx::color{160, 60, 140},
                                             nkx::color{200, 120, 60}, nkx::color{40, 140, 110});
                        c.text({.align = nkx::align::center | nkx::align::middle}, all, nkx::color{255, 255, 255},
                               "Drawn with nkx::canvas");
                    }
                }

                // Fonts: the built-in one, and two more for a block each
                nkx_row(ctx, 1) {
                    nkx::label(ctx, "VGA 8x16: the built-in font");
                }
                if (m_medium) {
                    nkx_font_scope(ctx, *m_medium) {
                        nkx_row(ctx, 1) {
                            nkx::label(ctx, "EGA 8x14: a font scope");
                        }
                    }
                }
                if (m_small) {
                    nkx_font_scope(ctx, *m_small) {
                        nkx_row(ctx, 1) {
                            nkx::label(ctx, "CGA 8x8: rows follow the font's height");
                        }
                        nkx_row(ctx, 1) {
                            nkx::label(ctx, "This text is ", nkx::text_width(*m_small, "This text is"),
                                       " pixels wide.");
                        }
                    }
                }
                nkx_row(ctx, 1) {
                    nkx::label(ctx, "... and the built-in font is back.");
                }
            }
        }

        // ------------------------------------------------------------------ a texture made in code

        /// A 32x32 texture of four 16x16 tiles, drawn pixel by pixel: no image file needed
        static nkx::expected<nkx::sdlpp::texture, std::string> make_tiles(sdlpp::renderer& renderer) {
            constexpr int size = 32;
            std::vector<std::uint8_t> rgba(size * size * 4, 0); // transparent black
            const auto put = [&](int x, int y, nkx::color c) {
                std::uint8_t* p = &rgba[static_cast<std::size_t>((y * size + x) * 4)];
                p[0] = c.r;
                p[1] = c.g;
                p[2] = c.b;
                p[3] = c.a;
            };
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    const int dx = 2 * x - 15; // from the tile's center, in half pixels
                    const int dy = 2 * y - 15;
                    if (dx * dx + dy * dy < 13 * 13) {
                        put(x, y, {220, 50, 50}); // top left: a red disc
                    }
                    if ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) < 15) {
                        put(16 + x, y, {60, 180, 75}); // top right: a green diamond
                    }
                    if ((x + y) % 2 == 0) {
                        put(x, 16 + y, {70, 110, 230}); // bottom left: a blue checkerboard
                    }
                    if (y >= 2 && x >= 8 - y / 2 && x <= 7 + y / 2) {
                        put(16 + x, 16 + y, {240, 200, 40}); // bottom right: a yellow triangle
                    }
                }
            }
            // Sharp pixels when drawn larger (pixel art), rather than blurred
            return nkx::sdlpp::texture::from_pixels(renderer, size, size, rgba,
                                                    {.scaling = nkx::sdlpp::scale_mode::nearest});
        }

        static constexpr std::array<nkx::color, 4> palette{nkx::color{30, 30, 30}, nkx::color{200, 40, 40},
                                                           nkx::color{40, 120, 200}, nkx::color{40, 160, 70}};

        // Multiplied into an image's colors: white keeps them, alpha below 255 makes the image translucent
        static constexpr std::array<nkx::color, 2> tints{nkx::color{255, 255, 255, 100}, nkx::color{255, 160, 160}};

        std::vector<stroke> m_strokes;
        nkx::color m_pen = palette[0];
        bool m_drawing = false;
        nkx::color m_tint = tints[0];
        nkx::sdlpp::texture m_tiles;
        std::unique_ptr<nkx::sdlpp::font> m_medium;
        std::unique_ptr<nkx::sdlpp::font> m_small;
};

SDLPP_MAIN(drawing_app)
