/**
 * @file cursors.cc
 * @brief Loading Windows 3.1's cursors
 */

#include "look/cursors.hh"

#include <sdlpp/video/surface.hh>

#include <cstring>

namespace win311::look {
    namespace {
        // The OCR_* cursor IDs, in the order of cursor_shape
        constexpr std::array<std::uint16_t, static_cast<std::size_t>(cursor_shape::count_)> ids{
            32512, 32513, 32514, 32515, 32516, 32640, 32641, 32642, 32643, 32644, 32645,
        };
    }

    nkx::expected<cursors, std::string> cursors::load(const res::installation& inst, int scale) {
        const auto driver = inst.display_driver();
        if (!driver) {
            return nkx::make_unexpected(driver.error());
        }
        cursors out;
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const auto c = driver->cursor(ids[i]);
            if (!c) {
                return nkx::make_unexpected(c.error());
            }
            const int w = c->image.width * scale;
            const int h = c->image.height * scale;
            SDL_Surface* raw = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
            if (raw == nullptr) {
                return nkx::make_unexpected(std::string("can't make a cursor surface: ") + SDL_GetError());
            }
            ::sdlpp::surface surface(raw);
            if (!SDL_LockSurface(raw)) {
                return nkx::make_unexpected(std::string("can't lock a cursor surface: ") + SDL_GetError());
            }
            for (int y = 0; y < h; ++y) {
                auto* row = static_cast<std::uint8_t*>(raw->pixels) + static_cast<std::size_t>(y) * static_cast<std::size_t>(raw->pitch);
                for (int x = 0; x < w; ++x) {
                    std::memcpy(row + static_cast<std::size_t>(x) * 4u,
                                c->image.pixels.data() + (static_cast<std::size_t>((y / scale) * c->image.width + x / scale)) * 4u,
                                4);
                }
            }
            SDL_UnlockSurface(raw);
            auto made = ::sdlpp::cursor::create_color(surface, c->hot_x * scale, c->hot_y * scale);
            if (!made) {
                return nkx::make_unexpected(made.error());
            }
            out.m_cursors[i] = std::move(*made);
        }
        return out;
    }

    void cursors::show(cursor_shape shape) {
        const int index = static_cast<int>(shape);
        if (index == m_current) {
            return;
        }
        m_current = index;
        (void)m_cursors[static_cast<std::size_t>(index)].set();
    }
}
