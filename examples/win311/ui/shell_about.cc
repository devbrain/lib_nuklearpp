/**
 * @file shell_about.cc
 * @brief SHELL.DLL's About box
 */

#include "ui/shell_about.hh"

namespace win311::ui {
    std::optional<dialog_box> shell_about(const res::installation& inst, const std::string& app,
                                          const std::string& full_name, const nkx::sdlpp::texture* icon,
                                          std::string name) {
        const auto shell = inst.module("SHELL.DLL");
        if (!shell) {
            return std::nullopt;
        }
        auto about = shell->dialog(100);
        if (!about) {
            return std::nullopt;
        }
        dialog_box a(std::move(*about), std::move(name));
        const auto shell_string = [&](std::uint16_t id, const char* fallback) {
            return shell->string(id).value_or(fallback);
        };
        a.set_caption("About " + app);
        a.set_text(101, full_name);
        a.set_text(112, "Version 3.11");
        a.set_text(108, "nkx playground");
        a.set_text(109, "Neutrino");
        a.set_text(102, shell_string(213, "386 Enhanced Mode"));
        a.set_text(104, "14,320 KB Free");
        a.set_text(113, shell_string(215, "System Resources:"));
        a.set_text(105, "86% Free");
        a.set_hidden(106, true);
        a.set_hidden(107, true);
        a.set_icon(111, icon);
        return a;
    }
}
