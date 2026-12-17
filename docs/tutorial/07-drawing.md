# 7. Drawing

In this chapter you will:

- draw shapes, lines and text of your own with `nkx::canvas`;
- make widgets of your own with `nkx::custom_widget`, which takes a cell of the layout and reports the mouse over
  it, and with `nkx::cell`, for drawing without input;
- make an image texture with the SDL backend (`nkx::sdlpp::texture`), from pixels computed in code, and show it
  with `nkx::image` and on buttons;
- load more fonts (`nkx::sdlpp::font`) and switch between them with `nkx_font_scope` and `nkx::set_font`.

The program for this chapter is [`examples/tutorial/07_drawing.cc`](../../examples/tutorial/07_drawing.cc). It has
two windows: a small sketch pad, and a window of images and fonts. It needs no files: its image and its fonts are
made in code or built into the library.

![The Sketch window: four round color swatches, a stroke counter, a Clear button, and a grid with two strokes](images/07-sketch.png)

## How Nuklear draws

Until now, widgets drew themselves. Under the hood, each one adds **drawing commands** to its window's **command
buffer**: "fill this rectangle", "draw this text", "draw this image". At the end of the frame, the backend's
`render()` turns every window's commands into triangles and draws them, windows in their stacking order.

`nkx::canvas` lets you add commands of your own to the window being built. You get the same shapes the widgets
use, drawn in the same pass, clipped to the window, and covered correctly by the windows above it. As with
everything else, you draw again each frame: a shape you stop drawing is gone.

## The canvas

A canvas is a light handle on the current window's command buffer, with an **origin**: the screen point that the
canvas's (0, 0) stands for.

```cpp
nkx::canvas c(ctx);                 // screen coordinates
nkx::canvas c(ctx, nkx::point{100, 50});   // (0, 0) is the screen point (100, 50)
nkx::canvas c(ctx, some_rect);      // (0, 0) is the rectangle's top-left corner
```

Make it inside a window's block and use it during that frame only. Its methods, all in canvas coordinates:

| Method | Draws |
|---|---|
| `fill_rect(r, color, {.rounding})`, `stroke_rect(r, color, {.thickness, .rounding})` | Rectangles, optionally with round corners. |
| `fill_rect_gradient(r, top_left, top_right, bottom_right, bottom_left)` | A rectangle shaded between four corner colors. |
| `fill_circle(center, radius, color)`, `stroke_circle(...)` | Circles. |
| `fill_ellipse(r, color)`, `stroke_ellipse(...)` | The ellipse inside a rectangle. |
| `fill_arc(center, radius, from, to, color)`, `stroke_arc(...)` | Pie slices; angles in radians, clockwise from the right. |
| `line(from, to, color, {.thickness})` | A straight line. |
| `curve(from, control0, control1, to, color)` | A cubic Bezier curve. |
| `fill_triangle(a, b, c, color)`, `stroke_triangle(...)` | Triangles. |
| `polyline(points, color)`, `fill_polygon(points, color)`, `stroke_polygon(...)` | Lines through any range of points. |
| `text(r, color, args...)`, `text({.font, .background, .align}, r, color, args...)` | One line of text in a rectangle. |
| `image(r, img)`, `nine_slice(r, slice)` | Images (below). |
| `clip(r)` | Limits drawing to a rectangle, for a scope. |

Points, rectangles and colors are `nkx::point`, `nkx::rect` and `nkx::color`, which also convert from Nuklear's
types and from braces, so `c.fill_rect({0, 0, 10, 10}, nkx::color{255, 0, 0})` works. The options come last and
are optional: rectangles take `nkx::shape_options` (`thickness` and `rounding`), every other outline
`nkx::stroke_options` (`thickness`).

A canvas takes no room in the layout. It draws wherever you tell it, even over widgets. To draw *inside* the
layout, in a cell of a row like a widget, you first reserve a cell.

## A widget of your own: `nkx::custom_widget`

`nkx::custom_widget(ctx)` takes the next cell of the row, as a button would, and returns an
`nkx::custom_widget_result`: where the cell is and what the mouse is doing with it.

| Field | Meaning |
|---|---|
| `bounds` | The cell, in screen coordinates. |
| `visible` | False when the cell is scrolled out of view: skip drawing. |
| `hovered`, `entered`, `exited` | The mouse is over the cell, moved onto it, moved off it. |
| `active` | The left button went down over the cell and is still held, wherever the mouse is now. |
| `clicked` | A click on the cell completed this frame (the result tests as `clicked`). |
| `drag` | How far the mouse moved this frame while `active`. |

and `canvas()` gives a canvas whose origin is the cell's top-left corner. Nothing is drawn for you: the cell is
empty until you draw in it.

The swatches above the sketch pad are custom widgets. Each is a colored disc that picks the pen color when
clicked, with a white ring around the current color and a grey one under the mouse:

```cpp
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
```

The function places four of them in a row, one per palette color:

```cpp
nkx_row(ctx, 28, nkx::px(28), nkx::px(28), nkx::px(28), nkx::px(28), nkx::fill, nkx::px(70)) {
    for (const nkx::color& color : palette) {
        color_swatch(ctx, color);
    }
    nkx::label(ctx, nkx::align::right, m_strokes.size(), " strokes ");
    if (nkx::button(ctx, "Clear")) {
        m_strokes.clear();
    }
}
```

This is all a custom widget is: a function that takes a cell, draws in it according to your state and to the
mouse, and changes your state when the user acts. A click completes as for `nkx::button`: on release, after a
press that started inside the cell. A custom widget built inside a disabled block (chapter 8) or in a window that
isn't on top reports no mouse at all.

## The sketch pad: input and drawing

The drawing area is one big custom widget, 300 pixels tall, filling its row:

```cpp
nkx_row(ctx, 300, 1) {
    sketch_area(ctx);
}
```

The strokes are your data, as always. Each is a color and the points the mouse went through, kept relative to the
area's corner so that they move with the window:

```cpp
struct stroke {
    nkx::color color;
    std::vector<nkx::point> points; // relative to the sketch area's corner
};
```

### Input

```cpp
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
```

`nkx::input(ctx)` is a read-only view of this frame's input: the mouse position, its movement, the buttons, the
wheel, the keys. Subtracting the cell's corner turns the mouse position into the area's coordinates.

`active` is true for as long as the button is held after a press on the area, so the first frame it is true
starts a new stroke, and every frame after adds a point. Keeping `m_drawing` from the last frame is how you notice
the *change* from "not pressed" to "pressed": in immediate mode, events are differences between frames.

### Drawing

```cpp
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
```

Order matters: later commands draw over earlier ones. The paper goes first, then the grid on it, then the
strokes:

```cpp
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
```

`polyline` takes any range of points, here the stroke's `std::vector<nkx::point>`. It needs at least two, so a
stroke made by a single click is drawn as a dot.

While you hold the button, `active` stays true even when the mouse leaves the area, so a stroke can run past its
edge. The **clip** keeps those points from being drawn over the rest of the window: `c.clip(r)` returns an
`nkx::clip_scope` that limits drawing to `r` until it goes out of scope, here at the end of the function. Keep it
in a named variable; a temporary would end at once. The clip *replaces* the window's own clip rather than
narrowing it, so make it no larger than the part of the window you draw in.

The ring under the mouse follows the pointer only while `hovered`, and is drawn in the pen's color: a cheap,
useful cursor.

## Drawing without input: `nkx::cell`

When a cell only shows something, `nkx::cell(ctx)` takes it without reading the mouse. It returns an
`nkx::cell_result` with `bounds`, `visible` and `disabled`. The Images and fonts window draws a banner in one:

```cpp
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
```

Here the canvas is made from the cell's rectangle, so (0, 0) is its corner. `text` draws one line, cut at the
rectangle's width, never wrapped; with `.align` it is placed inside the rectangle. Its arguments after the color
are joined as in `nkx::label`. `canvas_text_options` can also name a `.font` other than the current one, and a
`.background` color.

`nkx::reserve(ctx, height)` is a shorthand for a one-column row of that height and its cell.

![The Images and fonts window: four images, a button with an image, the gradient banner, and text in three fonts](images/07-images-and-fonts.png)

## Images

Nuklear doesn't load or own images. An `nk_image` only *names* a texture of the backend, with a size and an
optional region of it. The SDL backend's textures are `nkx::sdlpp::texture` objects, made by one of three
factories:

- `nkx::sdlpp::texture::load(renderer, "icons.png")`: from an image file (PNG, BMP and the other formats
  lib_sdlpp's image loader reads);
- `nkx::sdlpp::texture::from_surface(renderer, surface)`: from an SDL surface;
- `nkx::sdlpp::texture::from_pixels(renderer, width, height, rgba)`: from RGBA bytes, four per pixel, row by row.

Each returns an `expected`: the texture or an error message. An optional last argument picks how the texture is
scaled when drawn larger or smaller: `scale_mode::linear` (smooth, the default) or `scale_mode::nearest` (sharp
pixels, for pixel art).

### Making the texture

The program computes its image instead of reading a file: a 32 × 32 texture of four 16 × 16 tiles (a disc, a
diamond, a checkerboard and a triangle). The interesting part is the end:

```cpp
// Sharp pixels when drawn larger (pixel art), rather than blurred
return nkx::sdlpp::texture::from_pixels(renderer, size, size, rgba,
                                        {.scaling = nkx::sdlpp::scale_mode::nearest});
```

where `rgba` is a `std::vector<std::uint8_t>` of 32 × 32 × 4 bytes, filled pixel by pixel (see `make_tiles` in the
program). Bytes left at zero are transparent: textures blend with their alpha channel.

Textures need the renderer, which exists only once the program runs. `examples::app` has a `setup` function,
called once after the context is made, for exactly this; `ui.renderer()` is the renderer the context draws with:

```cpp
// Once, when the context exists: make the texture and load the fonts
void setup(nkx::sdlpp::context& ui) override {
    if (auto made = make_tiles(ui.renderer())) {
        m_tiles = std::move(*made);
    } else {
        SDL_Log("%s", made.error().c_str());
    }
```

### Showing images

A texture makes the images:

- `image()` is the whole texture;
- `sub_image(region)` is a part of it, in the texture's pixels: one icon of an **atlas**, a texture that packs
  many small images, as this one packs four tiles.

`nkx::image(ctx, img)` draws an image stretched over the next cell, so the cell's size is the image's size on the
screen. The first row shows the whole texture, a tinted copy, and two of its tiles, each in a 64-pixel cell:

```cpp
nkx_row(ctx, 64, nkx::px(64), nkx::px(64), nkx::px(64), nkx::px(64)) {
    nkx::image(ctx, m_tiles.image());
    nkx::image(ctx, {.tint = m_tint}, m_tiles.image());
    nkx::image(ctx, m_tiles.sub_image({0, 0, 16, 16}));
    nkx::image(ctx, m_tiles.sub_image({16, 16, 16, 16}));
}
```

The **tint** is multiplied into the image's colors: white leaves them as they are, a color shades them, and an
alpha below 255 makes the image translucent.

Images also work wherever a symbol does: on buttons, selectables, menu items and menu or dropdown headers. The
image goes first (left of the text) or last (right of it):

```cpp
if (nkx::button(ctx, m_tiles.sub_image({16, 0, 16, 16}), "Change the tint")) {
    m_tint = m_tint == tints[0] ? tints[1] : tints[0];
}
```

On a canvas, `c.image(rect, img)` draws an image anywhere, and `c.nine_slice(rect, slice)` draws a
**nine-slice** (from `texture::nine_slice(left, top, right, bottom)`): an image whose corners keep their size
while its edges and middle stretch, the usual way to skin a frame or a button of any size.

### Lifetime

Nuklear keeps only the texture's handle until the frame is drawn, so a texture must outlive every frame that uses
its images. Keep textures as members, as `m_tiles` is, never as locals of `build`. And because a texture belongs
to the renderer, destroy it before the renderer goes. `examples::app` calls `teardown` at the right moment:

```cpp
// Fonts and textures belong to the context and the renderer: they go first
void teardown() noexcept override {
    m_small.reset();
    m_medium.reset();
    m_tiles = nkx::sdlpp::texture{};
}
```

Assigning an empty texture releases the old one.

### Images of your own renderer

Everything that takes an image takes an `nkx::image_ref`, made from an `nk_image` or from a type of your own: a
renderer that names its pictures with handles of its own (a game engine's atlas entries, say) declares, next to
the handle type, how Nuklear sees one:

```cpp
namespace engine {
    struct picture { int id; nk_ushort w, h; };
    inline struct nk_image to_nk_image(const picture& p) {
        return nk_subimage_id(p.id, p.w, p.h, nk_rect(0, 0, p.w, p.h));
    }
}
```

and passes the handle itself: `nkx::image(ctx, coin)`, `nkx::button(ctx, coin, "Buy")`, `canvas.image(r, coin)`,
`nkx::item(coin)` for a background, `nkx::nine_slice_image(panel, 4, 4, 4, 4)` for a nine-slice, `.icon = coin`
in the toolkit's options. Its renderer then turns the handle back into the picture when it draws the frame.

## Fonts

All text so far used the context's **built-in font**, the VGA BIOS font, 8 × 16 pixels (the build can choose
another). Nuklear itself only needs a font to measure text and to know its height; the backend draws it. The SDL
backend's fonts are `nkx::sdlpp::font` objects, loaded with:

- `nkx::sdlpp::font::load(ui, path, size)`: a TrueType or OpenType file (`.ttf`, `.otf`, `.ttc`), a Windows bitmap
  font (`.fon`, `.fnt`) or a BGI stroke font, at a size in pixels;
- the same with a `std::span` of bytes, for a font embedded in the program;
- `nkx::sdlpp::font::load(ui, bios_font)`: one of the three BIOS fonts compiled into the library,
  `bios_font::cga_8x8`, `ega_8x14` and `vga_8x16`.

Each returns an `expected<std::unique_ptr<font>, std::string>`. This program loads the two BIOS fonts it doesn't
have yet, in `setup`:

```cpp
if (auto loaded = nkx::sdlpp::font::load(ui, nkx::sdlpp::bios_font::ega_8x14)) {
    m_medium = std::move(*loaded);
}
if (auto loaded = nkx::sdlpp::font::load(ui, nkx::sdlpp::bios_font::cga_8x8)) {
    m_small = std::move(*loaded);
}
```

with the members

```cpp
std::unique_ptr<nkx::sdlpp::font> m_medium;
std::unique_ptr<nkx::sdlpp::font> m_small;
```

A font, like a texture, must stay alive while it is used, and must be destroyed before its context (`teardown`
again).

A renderer whose fonts are handles of its own, keeping the `nk_user_font`s alive itself, declares a
`nkx::font_ref to_nk_font(const handle&)` in the handle's namespace; the handle is then a font wherever one is
taken, `nkx::set_font(ctx, title_font)` and `.font = title_font` alike. A handle that owns its font, which goes
with it, also declares `nkx::font_ref to_nk_font(const handle&&) = delete;`: a temporary one would take its font
away before it is used, so it doesn't compile.

### Switching fonts for a block

`nkx_font_scope(ctx, font)` draws everything in its block with `font`, and puts the previous font back at its
closing brace:

```cpp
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
```

`nkx_row(ctx, 1)` is the row form with an **automatic height** (chapter 3): it is as tall as the current font
needs. Inside the scope the rows are sized for the 8-pixel font, which is why the CGA lines in the picture sit
closer together. The `if (m_small)` skips the block if the font failed to load: a scope needs a real font.

Scopes nest, up to eight deep. Use them for headings, for a monospaced code view, for the small print.

### The context's font

`nkx::set_font(ctx, font)` makes a font the context's font for everything that follows, frame after frame, until
you set another. Call it outside any scope, typically first in `build`:

```cpp
nkx::set_font(ctx, *m_body_font);
nkx::set_font(ctx, ui().default_font());   // back to the built-in font
```

### Measuring text

To lay out or draw text yourself, measure it:

- `nkx::text_width(font, text)` and `nkx::text_width(ctx, text)` (in the current font): the width in pixels;
- `nkx::font_height(ctx)`: the current font's height;
- `nkx::ellipsize(font, text, width)`: the text cut to fit, with "..." at the end;
- `nkx::wrap_text(font, text, width)`: the lines a text wraps to.

The label above prints the width of "This text is" in the CGA font: 12 characters of 8 pixels, 96.

## Things to try

- Add an "Undo" button to the sketch pad that removes the last stroke.
- Make the strokes' thickness a slider (`nkx::slider`, chapter 4), stored with each stroke.
- Draw the swatches as rounded squares with `fill_rect` and `{.rounding = 4}` instead of discs.
- Draw the texture's checkerboard tile with `c.image` across the whole sketch area, under the grid, with a light
  tint.
- If you have a TrueType font, load it with `nkx::sdlpp::font::load(ui, "/path/to/font.ttf", 24)` and use it for
  the banner's text with `{.font = *m_title, .align = ...}`.

## What's next

Your widgets now have your own colors and shapes. The next chapter changes the look of the standard widgets
instead: themes, colors, temporary style changes, and disabled widgets.

Next: [8. Style](08-style.md).
