/**
 * @file ne_module.cc
 * @brief Reading NE resources with libexe, decoding pictures with onyx_image
 */

#include "res/ne_module.hh"

#include "res/grp_file.hh" // ansi_to_utf8: resources' text is Windows' ANSI (code page 1252)

#include <libexe/libexe.hpp>
#include <onyx_image/codecs/bmp.hpp>
#include <onyx_image/codecs/ico.hpp>

#include <cstring>
#include <exception>

namespace win311::res {
    struct ne_module::impl {
        libexe::ne_file file;
        std::shared_ptr<libexe::resource_directory> resources;

        explicit impl(libexe::ne_file f)
            : file(std::move(f)),
              resources(file.resources()) {
        }
    };

    namespace {
        [[nodiscard]] std::uint16_t read_u16(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 2 <= d.size() ? static_cast<std::uint16_t>(d[at] | (d[at + 1] << 8)) : 0;
        }

        [[nodiscard]] std::uint32_t read_u32(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 4 <= d.size() ? static_cast<std::uint32_t>(read_u16(d, at) | (read_u16(d, at + 2) << 16)) : 0;
        }

        void write_u16(std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t v) {
            d[at] = static_cast<std::uint8_t>(v & 0xFF);
            d[at + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
        }

        void write_u32(std::vector<std::uint8_t>& d, std::size_t at, std::uint32_t v) {
            write_u16(d, at, v & 0xFFFF);
            write_u16(d, at + 2, v >> 16);
        }

        /// Decodes with onyx_image into RGBA rows
        template<typename Decoder>
        nkx::expected<rgba_image, std::string> decode(std::span<const std::uint8_t> file) {
            onyx_image::decode_options options;
            options.output = onyx_image::color_output::rgba;
            onyx_image::memory_surface surface;
            const auto result = Decoder::decode(file, surface, options);
            if (!result.ok || surface.format() != onyx_image::pixel_format::rgba8888) {
                return nkx::make_unexpected(std::string("can't decode the picture: ") + result.message);
            }
            rgba_image image{surface.width(), surface.height(), {}};
            image.pixels.resize(static_cast<std::size_t>(image.width * image.height) * 4u);
            for (int y = 0; y < image.height; ++y) {
                std::memcpy(image.pixels.data() + static_cast<std::size_t>(y * image.width) * 4u,
                            surface.pixels().data() + static_cast<std::size_t>(y) * surface.pitch(),
                            static_cast<std::size_t>(image.width) * 4u);
            }
            return image;
        }

        /// The size of a DIB's palette in bytes (12-byte core headers have 3-byte entries, others 4)
        [[nodiscard]] std::size_t palette_size(std::span<const std::uint8_t> dib) {
            const std::uint32_t header = read_u32(dib, 0);
            if (header == 12) {
                const std::uint16_t bpp = read_u16(dib, 10);
                return bpp <= 8 ? (std::size_t{1} << bpp) * 3u : 0;
            }
            const std::uint16_t bpp = read_u16(dib, 14);
            const std::uint32_t used = read_u32(dib, 32);
            return (used != 0 ? used : (bpp <= 8 ? (1u << bpp) : 0u)) * 4u;
        }

        [[nodiscard]] control_kind kind_of(const libexe::dialog_control& c) {
            if (const auto predefined = c.get_predefined_class()) {
                switch (*predefined) {
                    case libexe::control_class::BUTTON: return control_kind::button;
                    case libexe::control_class::EDIT: return control_kind::edit;
                    case libexe::control_class::STATIC: return control_kind::static_text;
                    case libexe::control_class::LISTBOX: return control_kind::list_box;
                    case libexe::control_class::SCROLLBAR: return control_kind::scroll_bar;
                    case libexe::control_class::COMBOBOX: return control_kind::combo_box;
                    default: break;
                }
            }
            return control_kind::custom;
        }

        [[nodiscard]] std::vector<menu_item> convert(const std::vector<libexe::menu_item>& items) {
            std::vector<menu_item> out;
            out.reserve(items.size());
            for (const auto& m : items) {
                menu_item item;
                item.text = ansi_to_utf8(m.text);
                item.id = m.command_id;
                item.popup = m.is_popup();
                item.separator = m.is_separator();
                item.grayed = m.is_grayed();
                item.checked = m.is_checked();
                item.children = convert(m.children);
                out.push_back(std::move(item));
            }
            return out;
        }
    }

    nkx::expected<ne_module, std::string> ne_module::load(const std::filesystem::path& path) {
        try {
            auto file = libexe::ne_file::from_file(path);
            if (!file.has_resources()) {
                return nkx::make_unexpected(path.filename().string() + " has no resources");
            }
            ne_module module;
            module.m_impl = std::make_shared<const impl>(std::move(file));
            return module;
        } catch (const std::exception& e) {
            return nkx::make_unexpected(path.filename().string() + ": " + e.what());
        }
    }

    std::vector<std::uint16_t> ne_module::ids(resource_kind kind) const {
        const libexe::resource_type type = kind == resource_kind::menu     ? libexe::resource_type::RT_MENU
                                         : kind == resource_kind::dialog   ? libexe::resource_type::RT_DIALOG
                                         : kind == resource_kind::bitmap   ? libexe::resource_type::RT_BITMAP
                                                                           : libexe::resource_type::RT_GROUP_CURSOR;
        std::vector<std::uint16_t> out;
        for (const auto& r : m_impl->resources->resources_by_type(type)) {
            if (const auto id = r.id()) {
                out.push_back(*id);
            }
        }
        return out;
    }

    namespace {
        [[nodiscard]] nkx::expected<std::vector<menu_item>, std::string> read_menu(
            const libexe::resource_collection& found, libexe::windows_resource_format format, const std::string& what) {
            if (found.empty()) {
                return nkx::make_unexpected("no menu " + what);
            }
            const auto parsed = libexe::menu_parser::parse(found[0].data(), format);
            if (!parsed) {
                return nkx::make_unexpected("can't read menu " + what);
            }
            return convert(parsed->items);
        }

        [[nodiscard]] nkx::expected<dialog_template, std::string> read_dialog(const libexe::resource_collection& found,
                                                                            const std::string& what) {
            if (found.empty()) {
                return nkx::make_unexpected("no dialog " + what);
            }
            const auto parsed = found[0].as_dialog();
            if (!parsed) {
                return nkx::make_unexpected("can't read dialog " + what);
            }
            dialog_template d;
            d.caption = ansi_to_utf8(parsed->caption);
            d.x = parsed->x;
            d.y = parsed->y;
            d.width = parsed->width;
            d.height = parsed->height;
            d.style = parsed->style;
            d.font_name = parsed->font_name;
            d.point_size = parsed->point_size;
            for (const auto& c : parsed->controls) {
                dialog_control control;
                control.kind = kind_of(c);
                control.class_name = c.get_class_name().value_or("");
                control.id = c.id;
                control.x = c.x;
                control.y = c.y;
                control.width = c.width;
                control.height = c.height;
                control.style = c.style;
                control.text = ansi_to_utf8(c.get_text_string().value_or(""));
                control.text_id = c.get_text_id();
                d.controls.push_back(std::move(control));
            }
            return d;
        }
    }

    nkx::expected<std::vector<menu_item>, std::string> ne_module::menu(std::uint16_t id) const {
        return read_menu(m_impl->resources->resources_by_type(libexe::resource_type::RT_MENU).filter_by_id(id),
                         m_impl->resources->format(), std::to_string(id));
    }

    nkx::expected<std::vector<menu_item>, std::string> ne_module::menu(const std::string& name) const {
        return read_menu(m_impl->resources->resources_by_type(libexe::resource_type::RT_MENU).filter_by_name(name),
                         m_impl->resources->format(), name);
    }

    nkx::expected<dialog_template, std::string> ne_module::dialog(std::uint16_t id) const {
        return read_dialog(m_impl->resources->resources_by_type(libexe::resource_type::RT_DIALOG).filter_by_id(id),
                           std::to_string(id));
    }

    nkx::expected<dialog_template, std::string> ne_module::dialog(const std::string& name) const {
        return read_dialog(m_impl->resources->resources_by_type(libexe::resource_type::RT_DIALOG).filter_by_name(name),
                           name);
    }

    std::optional<std::string> ne_module::string(std::uint16_t id) const {
        for (const auto& block : m_impl->resources->resources_by_type(libexe::resource_type::RT_STRING)) {
            if (const auto table = block.as_string_table()) {
                if (const auto it = table->strings.find(id); it != table->strings.end()) {
                    return ansi_to_utf8(it->second);
                }
            }
        }
        return std::nullopt;
    }

    std::size_t ne_module::icon_count() const {
        return m_impl->resources->resources_by_type(libexe::resource_type::RT_GROUP_ICON).size();
    }

    namespace {
        /// An icon group's best image (VGA's 16 colors if offered, else the deepest)
        nkx::expected<rgba_image, std::string> group_image(const libexe::resource_directory& resources,
                                                           const libexe::resource_entry& group_entry,
                                                           const std::string& what) {
            const auto group = group_entry.as_icon_group();
            if (!group || group->entries.empty()) {
                return nkx::make_unexpected("can't read icon group " + what);
            }
            const libexe::icon_directory_entry* best = &group->entries.front();
            for (const auto& e : group->entries) {
                if (e.bit_count == 4 || (best->bit_count != 4 && e.bit_count > best->bit_count)) {
                    best = &e;
                }
            }
            const auto images = resources.resources_by_type(libexe::resource_type::RT_ICON).filter_by_id(best->resource_id);
            if (images.empty()) {
                return nkx::make_unexpected("icon " + what + ": no image " + std::to_string(best->resource_id));
            }
            const auto image = images[0].as_icon();
            if (!image) {
                return nkx::make_unexpected("icon " + what + ": can't read its image");
            }
            const std::vector<std::uint8_t> ico = image->to_ico_file();
            return decode<onyx_image::ico_decoder>(ico);
        }
    }

    nkx::expected<rgba_image, std::string> ne_module::icon(std::size_t index) const {
        const auto groups = m_impl->resources->resources_by_type(libexe::resource_type::RT_GROUP_ICON);
        if (index >= groups.size()) {
            return nkx::make_unexpected("no icon " + std::to_string(index));
        }
        return group_image(*m_impl->resources, groups[index], std::to_string(index));
    }

    nkx::expected<rgba_image, std::string> ne_module::icon_by_id(std::uint16_t id) const {
        const auto groups = m_impl->resources->resources_by_type(libexe::resource_type::RT_GROUP_ICON).filter_by_id(id);
        if (groups.empty()) {
            return nkx::make_unexpected("no icon #" + std::to_string(id));
        }
        return group_image(*m_impl->resources, groups[0], "#" + std::to_string(id));
    }

    nkx::expected<rgba_image, std::string> ne_module::bitmap(std::uint16_t id) const {
        const auto found = m_impl->resources->resources_by_type(libexe::resource_type::RT_BITMAP).filter_by_id(id);
        if (found.empty()) {
            return nkx::make_unexpected("no bitmap " + std::to_string(id));
        }
        const auto dib = found[0].data();
        // A resource bitmap is a BMP file without its 14-byte file header
        std::vector<std::uint8_t> file(14);
        file[0] = 'B';
        file[1] = 'M';
        write_u32(file, 2, static_cast<std::uint32_t>(dib.size() + 14));
        write_u32(file, 10, static_cast<std::uint32_t>(14 + read_u32(dib, 0) + palette_size(dib)));
        file.insert(file.end(), dib.begin(), dib.end());
        return decode<onyx_image::bmp_decoder>(file);
    }

    std::optional<std::vector<std::uint8_t>> ne_module::raw(std::uint16_t type_id, std::uint16_t id) const {
        const auto found = m_impl->resources->resources_by_type_id(type_id).filter_by_id(id);
        if (found.empty()) {
            return std::nullopt;
        }
        const auto data = found[0].data();
        return std::vector<std::uint8_t>(data.begin(), data.end());
    }

    nkx::expected<cursor_image, std::string> ne_module::cursor(std::uint16_t id) const {
        const auto groups = m_impl->resources->resources_by_type(libexe::resource_type::RT_GROUP_CURSOR).filter_by_id(id);
        if (groups.empty()) {
            return nkx::make_unexpected("no cursor " + std::to_string(id));
        }
        // The group directory: 6-byte header, then 14-byte entries ending with the image's ID
        const auto dir = groups[0].data();
        if (read_u16(dir, 4) == 0) {
            return nkx::make_unexpected("cursor " + std::to_string(id) + " is empty");
        }
        const std::uint16_t image_id = read_u16(dir, 6 + 12);
        const auto images = m_impl->resources->resources_by_type(libexe::resource_type::RT_CURSOR).filter_by_id(image_id);
        if (images.empty()) {
            return nkx::make_unexpected("cursor " + std::to_string(id) + ": no image " + std::to_string(image_id));
        }
        // A cursor image is its hot spot, then a DIB (twice as tall: XOR then AND); as a .CUR file:
        const auto data = images[0].data();
        const auto dib = data.subspan(4);
        cursor_image cursor;
        cursor.hot_x = read_u16(data, 0);
        cursor.hot_y = read_u16(data, 2);
        std::vector<std::uint8_t> file(22, 0);
        write_u16(file, 2, 2); // type: cursor
        write_u16(file, 4, 1); // one image
        file[6] = static_cast<std::uint8_t>(read_u32(dib, 4));
        file[7] = static_cast<std::uint8_t>(read_u32(dib, 8) / 2);
        write_u16(file, 10, static_cast<std::uint32_t>(cursor.hot_x));
        write_u16(file, 12, static_cast<std::uint32_t>(cursor.hot_y));
        write_u32(file, 14, static_cast<std::uint32_t>(dib.size()));
        write_u32(file, 18, 22);
        file.insert(file.end(), dib.begin(), dib.end());
        auto image = decode<onyx_image::ico_decoder>(file);
        if (!image) {
            return nkx::make_unexpected("cursor " + std::to_string(id) + ": " + image.error());
        }
        cursor.image = std::move(*image);
        return cursor;
    }
}
