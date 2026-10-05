/**
 * @file grp_file.cc
 * @brief Reading Program Manager's group files
 */

#include "res/grp_file.hh"

#include <array>
#include <fstream>
#include <iterator>

namespace win311::res {
    namespace {
        /// Bounds-checked little-endian reads; any read past the end marks the whole parse as failed
        class reader {
            public:
                explicit reader(std::span<const std::uint8_t> data)
                    : m_data(data) {
                }

                [[nodiscard]] std::uint16_t u16(std::size_t at) {
                    if (at + 2 > m_data.size()) {
                        m_ok = false;
                        return 0;
                    }
                    return static_cast<std::uint16_t>(m_data[at] | (m_data[at + 1] << 8));
                }

                [[nodiscard]] int i16(std::size_t at) { return static_cast<std::int16_t>(u16(at)); }

                [[nodiscard]] std::uint8_t u8(std::size_t at) {
                    if (at >= m_data.size()) {
                        m_ok = false;
                        return 0;
                    }
                    return m_data[at];
                }

                /// The zero-terminated string at `at`, as UTF-8
                [[nodiscard]] std::string text(std::size_t at) {
                    std::string s;
                    for (std::size_t i = at; i < m_data.size(); ++i) {
                        if (m_data[i] == 0) {
                            return ansi_to_utf8(s);
                        }
                        s += static_cast<char>(m_data[i]);
                    }
                    m_ok = false;
                    return {};
                }

                [[nodiscard]] bool ok() const noexcept { return m_ok; }
                [[nodiscard]] std::size_t size() const noexcept { return m_data.size(); }

            private:
                std::span<const std::uint8_t> m_data;
                bool m_ok = true;
        };

        // The VGA driver's 16 colors, by the index the planes spell (plane p gives bit p). Windows' logical palette
        // order, except 7 and 8: here 7 is dark gray and 8 light gray (the driver's physical order, checked
        // against a Windows 3.1 screenshot)
        constexpr std::array<std::array<std::uint8_t, 3>, 16> vga_palette{{
            {0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128}, {0, 128, 128},
            {128, 128, 128}, {192, 192, 192}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255},
            {255, 0, 255}, {0, 255, 255}, {255, 255, 255},
        }};

        /// Decodes an icon stored the display driver's way: AND mask rows of `row_bytes`, then the XOR bitmap as
        /// one plane (monochrome) or four planes per scanline (VGA)
        nkx::expected<rgba_image, std::string> decode_icon(reader& r, std::size_t header, std::size_t and_at,
                                                           std::size_t and_size, std::size_t xor_at,
                                                           std::size_t xor_size) {
            const int width = r.i16(header + 4);
            const int height = r.i16(header + 6);
            const int row_bytes = r.i16(header + 8);
            if (!r.ok() || width <= 0 || height <= 0 || width > 256 || height > 256 || row_bytes * 8 < width) {
                return nkx::make_unexpected(std::string("bad icon header"));
            }
            const std::size_t plane_size = static_cast<std::size_t>(row_bytes) * static_cast<std::size_t>(height);
            int planes = 0;
            if (xor_size == plane_size) {
                planes = 1;
            } else if (xor_size == plane_size * 4) {
                planes = 4;
            } else {
                return nkx::make_unexpected("unsupported icon format (" + std::to_string(xor_size) + " bytes)");
            }
            if (and_size != plane_size || and_at + and_size > r.size() || xor_at + xor_size > r.size()) {
                return nkx::make_unexpected(std::string("icon data out of the file"));
            }

            rgba_image image{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width * height) * 4u)};
            const auto bit = [&](std::size_t at, int x) { return (r.u8(at + static_cast<std::size_t>(x / 8)) >> (7 - x % 8)) & 1; };
            for (int y = 0; y < height; ++y) {
                const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(row_bytes);
                for (int x = 0; x < width; ++x) {
                    std::uint8_t* px = image.pixels.data() + (static_cast<std::size_t>(y * width + x)) * 4u;
                    if (bit(and_at + row, x) != 0) {
                        // AND 1: the screen shows through (or is inverted, when the XOR bits are set)
                        continue;
                    }
                    int color = 0;
                    if (planes == 1) {
                        color = bit(xor_at + row, x) != 0 ? 15 : 0;
                    } else {
                        const std::size_t scan = static_cast<std::size_t>(y) * static_cast<std::size_t>(row_bytes) * 4u;
                        for (int p = 0; p < 4; ++p) {
                            color |= bit(xor_at + scan + static_cast<std::size_t>(p * row_bytes), x) << p;
                        }
                    }
                    const auto& rgb = vga_palette[static_cast<std::size_t>(color)];
                    px[0] = rgb[0];
                    px[1] = rgb[1];
                    px[2] = rgb[2];
                    px[3] = 255;
                }
            }
            return image;
        }
    }

    std::string ansi_to_utf8(std::string_view text) {
        // Windows-1252's 0x80-0x9F; the rest of the upper half is Latin-1
        static constexpr std::array<char32_t, 32> c1{
            0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039,
            0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
        };
        std::string out;
        out.reserve(text.size());
        for (const char ch : text) {
            const auto b = static_cast<unsigned char>(ch);
            const char32_t cp = b >= 0x80 && b < 0xA0 ? c1[b - 0x80u] : b;
            if (cp < 0x80) {
                out += static_cast<char>(cp);
            } else if (cp < 0x800) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }
        return out;
    }

    nkx::expected<group, std::string> parse_grp(std::span<const std::uint8_t> data) {
        if (data.size() < 34 || data[0] != 'P' || data[1] != 'M' || data[2] != 'C' || data[3] != 'C') {
            return nkx::make_unexpected(std::string("not a Program Manager group (no PMCC signature)"));
        }
        reader r(data);
        group g;
        const std::size_t group_size = r.u16(6);
        g.show = r.u16(8);
        g.normal = {r.i16(10), r.i16(12), r.i16(14), r.i16(16)};
        g.minimized_at = {r.i16(18), r.i16(20)};
        g.name = r.text(r.u16(22));
        g.icon_width = r.u16(24);
        g.icon_height = r.u16(26);
        const std::size_t count = r.u16(32);
        if (!r.ok() || group_size > data.size() || 34 + count * 2 > data.size()) {
            return nkx::make_unexpected(std::string("truncated group header"));
        }

        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t at = r.u16(34 + i * 2);
            if (at == 0) {
                g.slots.emplace_back();
                continue;
            }
            group_item item;
            item.position = {r.i16(at), r.i16(at + 2)};
            item.icon_index = r.u16(at + 4);
            const std::size_t and_size = r.u16(at + 8);
            const std::size_t xor_size = r.u16(at + 10);
            const std::size_t header = r.u16(at + 12);
            const std::size_t and_at = r.u16(at + 14);
            const std::size_t xor_at = r.u16(at + 16);
            item.name = r.text(r.u16(at + 18));
            item.command = r.text(r.u16(at + 20));
            item.icon_path = r.text(r.u16(at + 22));
            if (!r.ok()) {
                return nkx::make_unexpected("truncated item " + std::to_string(i));
            }
            auto icon = decode_icon(r, header, and_at, and_size, xor_at, xor_size);
            if (!icon) {
                return nkx::make_unexpected("item " + std::to_string(i) + " (" + item.name + "): " + icon.error());
            }
            item.icon = std::move(*icon);
            g.slots.emplace_back(std::move(item));
        }

        // Tagged records after the group data
        std::size_t at = group_size;
        while (at + 6 <= data.size()) {
            const std::uint16_t id = r.u16(at);
            const std::uint16_t slot = r.u16(at + 2);
            const std::size_t size = r.u16(at + 4);
            if (id == 0xFFFF || size < 6 || at + size > data.size()) {
                break;
            }
            const bool valid_item = slot < g.slots.size() && g.slots[slot].has_value();
            if (valid_item) {
                group_item& item = *g.slots[slot];
                switch (id) {
                    case 0x8101: item.working_directory = r.text(at + 6); break;
                    case 0x8102: item.hotkey = r.u16(at + 6); break;
                    case 0x8103: item.run_minimized = true; break;
                    default: break;
                }
            }
            at += size;
        }
        return g;
    }

    nkx::expected<group, std::string> load_grp(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return nkx::make_unexpected("can't open " + path.string());
        }
        const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto g = parse_grp(data);
        if (!g) {
            return nkx::make_unexpected(path.filename().string() + ": " + g.error());
        }
        return g;
    }
}
