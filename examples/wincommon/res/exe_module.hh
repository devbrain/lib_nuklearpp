#pragma once

/**
 * @file exe_module.hh
 * @brief The resources of a 16-bit Windows executable (NE): menus, dialog templates, strings, icons, bitmaps,
 * cursors. libexe reads the file, onyx_image decodes the pictures.
 */

#include "wincommon/res/codepage.hh"
#include "wincommon/res/image.hh"

#include <nuklearpp/detail/expected.hh>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace wincommon::res {
    /// One item of a menu template. The text keeps Windows' markup: `&` before the mnemonic, a tab before the
    /// shortcut text (`"&Open\tEnter"`)
    struct menu_item {
        std::string text;
        std::uint16_t id{0};   ///< the command, 0 for popups and separators
        bool popup{false};
        bool separator{false};
        bool grayed{false};
        bool checked{false};
        std::vector<menu_item> children; ///< a popup's items
    };

    enum class control_kind { button, edit, static_text, list_box, scroll_bar, combo_box, custom };

    /// A control of a dialog template; positions and sizes in dialog units
    struct dialog_control {
        control_kind kind{control_kind::custom};
        std::string class_name; ///< for custom controls (e.g. "pmhotkey")
        std::uint16_t id{0};
        int x{0};
        int y{0};
        int width{0};
        int height{0};
        std::uint32_t style{0};       ///< WS_* and the class's own styles (BS_*, ES_*, SS_*, ...)
        std::string text;
        std::optional<std::uint16_t> text_id; ///< a resource ID instead of text (an icon for SS_ICON)
    };

    /// A dialog template; positions and sizes in dialog units
    struct dialog_template {
        std::string caption;
        int x{0};
        int y{0};
        int width{0};
        int height{0};
        std::uint32_t style{0};
        std::string font_name; ///< e.g. "Helv"; empty without DS_SETFONT (the system font)
        int point_size{0};
        std::vector<dialog_control> controls;
    };

    enum class resource_kind { menu, dialog, bitmap, cursor };

    class exe_module {
        public:
            /// The module at `path`, NE or PE; `cp`: the code page of a 16-bit module's text
            [[nodiscard]] static nkx::expected<exe_module, std::string> load(const std::filesystem::path& path,
                                                                             code_page cp = code_page::windows_1252);

            /// A 32-bit module (PE)
            [[nodiscard]] bool is_pe() const noexcept;

            /// The numeric IDs of the resources of a kind, in resource-table order (named ones are left out)
            [[nodiscard]] std::vector<std::uint16_t> ids(resource_kind kind) const;

            /// The menu resource `id`, as its top-level items
            [[nodiscard]] nkx::expected<std::vector<menu_item>, std::string> menu(std::uint16_t id) const;

            /// The menu resource named `name` (CALC.EXE's "SM")
            [[nodiscard]] nkx::expected<std::vector<menu_item>, std::string> menu(const std::string& name) const;

            /// The dialog resource `id`
            [[nodiscard]] nkx::expected<dialog_template, std::string> dialog(std::uint16_t id) const;

            /// The dialog resource named `name` (CALC.EXE's "SC" and "SB")
            [[nodiscard]] nkx::expected<dialog_template, std::string> dialog(const std::string& name) const;

            /// The IDs of the strings in the string tables, ascending
            [[nodiscard]] std::vector<std::uint16_t> string_ids() const;

            /// The string `id` of the string tables, or nullopt
            [[nodiscard]] std::optional<std::string> string(std::uint16_t id) const;

            /// How many icons the module offers: its icon groups, in resource-table order (the order of Program
            /// Manager's Change Icon dialog, and of the icon index in .GRP and .INI files)
            [[nodiscard]] std::size_t icon_count() const;

            /// Icon `index` (see icon_count): its 16-color image if it has one, else its best one. With a `size`
            /// (32: the desktop's, 16: small icons), an image of that size; a group without one gives its best image
            /// scaled to it, as Windows stretches it
            [[nodiscard]] nkx::expected<rgba_image, std::string> icon(std::size_t index, int size = 0) const;

            /// The icon group with resource ID `id` (USER.EXE's 32513 to 32516: the message box icons)
            [[nodiscard]] nkx::expected<rgba_image, std::string> icon_by_id(std::uint16_t id, int size = 0) const;

            /// The bitmap resource `id` (e.g. the display driver's OBM_* bitmaps)
            [[nodiscard]] nkx::expected<rgba_image, std::string> bitmap(std::uint16_t id) const;

            /// The cursor group `id` (e.g. the display driver's OCR_* cursors)
            [[nodiscard]] nkx::expected<cursor_image, std::string> cursor(std::uint16_t id) const;

            /// The bytes of resource `id` of type `type_id` (for types no parser knows, like a driver's OEMBIN)
            [[nodiscard]] std::optional<std::vector<std::uint8_t>> raw(std::uint16_t type_id, std::uint16_t id) const;

        private:
            struct impl;
            /// What turns a resource's text into UTF-8
            [[nodiscard]] auto texts() const {
                return [this](std::string_view raw) { return text_of(raw); };
            }
            [[nodiscard]] std::string text_of(std::string_view raw) const;
            std::shared_ptr<const impl> m_impl;
    };
}
