#pragma once

/**
 * @file dialogs.hh
 * @brief The shell's dialogs, from SHELL32.DLL's templates: Run (1003), Shut Down (1064) and About Windows
 * (ShellAbout's, 14352)
 *
 * Run keeps its history (RunMRU) as an editable combo box's list; a folder typed in opens a folder window. Shut Down
 * offers what a desktop offers (the power states of laptops are left out) over the screen shaded gray; shutting down
 * or restarting ends the program. About shows the version and the registered owner from the registry.
 */

#include "look/theme.hh"
#include "res/installation.hh"
#include "ui/dialog_box.hh"

#include <nuklearpp/ui/ui.hh>

#include <filesystem>
#include <optional>
#include <string>

namespace win95::shell {
    /// What the dialogs ask the shell to do
    struct dialog_result {
        bool quit{false};                                ///< Shut Down: shut down or restart
        std::optional<std::filesystem::path> open_folder; ///< Run: a folder
    };

    class dialogs {
        public:
            dialogs(const res::installation& inst, const look::theme& t);

            void open_run(look::irect work_area);
            void open_shut_down();
            void open_about();

            /// Shut Down is open: the screen under it is shaded
            [[nodiscard]] bool shading() const noexcept { return m_shut_down && m_shut_down->is_open(); }

            /// Builds the open dialogs (at the frame's top level, after the windows)
            dialog_result run(nkx::ui::context& ui);

        private:
            const res::installation* m_installation;
            const look::theme* m_theme;
            std::optional<ui::dialog_box> m_run;
            std::optional<ui::dialog_box> m_shut_down;
            std::optional<ui::dialog_box> m_about;
    };
}
