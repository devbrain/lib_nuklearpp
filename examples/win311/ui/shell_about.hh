#pragma once

/**
 * @file shell_about.hh
 * @brief The About box applications get from SHELL.DLL (ShellAbout): its dialog #100 with the application's name and
 * icon, the Windows version, the mode and the memory free
 */

#include "res/installation.hh"
#include "ui/dialog_box.hh"

#include <optional>
#include <string>

namespace win311::ui {
    /// "About `app`" for the application named `full_name` ("Microsoft Windows Calculator"); `icon` must outlive it
    [[nodiscard]] std::optional<dialog_box> shell_about(const res::installation& inst, const std::string& app,
                                                        const std::string& full_name, const nkx::sdlpp::texture* icon,
                                                        std::string name);
}
