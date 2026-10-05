#pragma once

/**
 * @file file_open.hh
 * @brief COMMDLG's File Open (GetOpenFileName), over the installation only: drive C: holds just the WINDOWS
 * directory, which is the installation; nothing outside it is listed, and nothing is ever written
 *
 * COMMDLG.DLL's template #1536 and its folder and drive bitmaps (#576); the file types come in Windows' filter
 * form ("Programs#*.exe;*.pif#All Files (*.*)#*.*#", '#' for the NULs). OK takes the File Name: a pattern filters,
 * a directory changes to it, a file is the result ("C:\WINDOWS\CALC.EXE"). Double-clicking a directory changes to
 * it, a file chooses it.
 */

#include "look/theme.hh"
#include "res/installation.hh"
#include "ui/dialog_box.hh"

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace win311::ui {
    class file_open {
        public:
            [[nodiscard]] static nkx::expected<std::unique_ptr<file_open>, std::string>
            create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer);

            /// Opens it titled `caption`, with the file types `filter`, in the WINDOWS directory
            void open(const look::theme& t, const std::string& caption, const std::string& filter,
                      std::optional<wm::ipoint> owner_client);
            [[nodiscard]] bool is_open() const noexcept { return m_dialog.is_open(); }

            struct result {
                bool ok{false};
                std::string path; ///< with OK: the file's DOS path
            };

            /// Builds it (after its owner's dialog): its result in the frame it closes
            std::optional<result> run(nkx::ui::context& ui, const look::theme& t);

            /// "*.exe;*.pif" matches `name`, ignoring case
            [[nodiscard]] static bool matches(const std::string& patterns, const std::string& name);

        private:
            file_open(res::dialog_template tmpl, const res::installation& inst);

            /// The listed directory on the disk (the installation's), or nullopt for C:'s root
            [[nodiscard]] std::optional<std::filesystem::path> host_dir() const;
            /// The DOS path of the listed directory ("c:\windows\system")
            [[nodiscard]] std::string dos_dir() const;
            /// Lists the directory: its files matching the pattern, the directories' tree
            void refresh();
            /// OK on `name`: a pattern, a directory, or a file (the result)
            std::optional<result> take(const std::string& name, const look::theme& t);
            void error(const look::theme& t, std::uint16_t id, const std::string& name);

            const res::installation* m_inst;
            dialog_box m_dialog;
            std::optional<res::ne_module> m_commdlg;
            std::array<nkx::sdlpp::texture, 8> m_glyphs;   ///< #576: open, current, closed folders; drives
            nkx::sdlpp::texture m_exclamation;
            std::optional<dialog_box> m_message;
            std::vector<std::string> m_parts;              ///< the listed directory under C:\ ({"windows", ...})
            std::vector<std::pair<std::string, std::string>> m_types; ///< label, patterns
            std::string m_pattern;
            std::vector<std::string> m_files;
            std::vector<std::string> m_dirs;               ///< the listed directory's subdirectories
            int m_file_selected{-1};
            int m_type_selected{0};
    };
}
