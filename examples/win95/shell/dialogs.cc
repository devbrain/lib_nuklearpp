/**
 * @file dialogs.cc
 * @brief The shell's dialogs
 */

#include "shell/dialogs.hh"

#include "res/shell.hh"

#include <algorithm>
#include <unistd.h>

namespace win95::shell {
    namespace {
        constexpr std::uint16_t run_template = 1003;
        constexpr std::uint16_t shut_down_template = 1064;
        constexpr std::uint16_t about_template = 14352;

        // Run's controls
        constexpr std::uint16_t run_icon = 12297, run_field = 12298;
        // Shut Down's radio buttons
        constexpr std::uint16_t standby = 14340, standby_no_wake = 14341, hibernate = 14342, shut_down = 14336,
                                restart = 14337, restart_dos = 14339; // 14338: log off
        // About's statics
        constexpr std::uint16_t about_icon = 12297, about_product = 13568, about_version = 13579, about_owner = 13575,
                                about_organization = 13576, about_memory = 13571, about_resources = 13572;

        /// `s` with its first "%s" replaced by `with`
        [[nodiscard]] std::string with_arg(std::string s, std::string_view with) {
            if (const std::size_t at = s.find("%s"); at != std::string::npos) {
                s.replace(at, 2, with);
            }
            return s;
        }

        /// A number with the locale's thousands separator ("65 536")
        [[nodiscard]] std::string grouped(unsigned long long v, std::string_view separator) {
            std::string digits = std::to_string(v);
            std::string out;
            for (std::size_t i = 0; i < digits.size(); ++i) {
                if (i > 0 && (digits.size() - i) % 3 == 0) {
                    out += separator;
                }
                out += digits[i];
            }
            return out;
        }
    }

    dialogs::dialogs(const res::installation& inst, const look::theme& t)
        : m_installation(&inst),
          m_theme(&t) {
    }

    void dialogs::open_run(look::irect work_area) {
        auto shell32 = m_installation->module("SHELL32.DLL");
        if (!shell32) {
            return;
        }
        auto tmpl = shell32->dialog(run_template);
        if (!tmpl) {
            return;
        }
        m_run.emplace(std::move(*tmpl), "##win95.run");
        m_run->set_icon(run_icon, &m_theme->icon(res::shell32_icon(*m_installation, -160), 32));
        // The history: RunMRU's values, in MRUList's order, each ending with "\1"
        const std::string key = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RunMRU";
        std::vector<std::string> history;
        for (const char letter : m_installation->user().string(key, "MRUList").value_or("")) {
            if (auto v = m_installation->user().string(key, std::string(1, letter))) {
                if (const std::size_t end = v->rfind("\\1"); end != std::string::npos && end + 2 == v->size()) {
                    v->resize(end);
                }
                history.push_back(*v);
            }
        }
        m_run->text(run_field) = history.empty() ? std::string() : history.front();
        m_run->set_items(run_field, std::move(history));
        m_run->open(*m_theme);
        // Explorer puts it at the work area's bottom left, above the Start button
        m_run->move_to(work_area.x, work_area.bottom() - m_run->bounds().h);
    }

    void dialogs::open_shut_down() {
        auto shell32 = m_installation->module("SHELL32.DLL");
        if (!shell32) {
            return;
        }
        auto tmpl = shell32->dialog(shut_down_template);
        if (!tmpl) {
            return;
        }
        // A desktop's choices: without the power states, the others moved up into their place
        constexpr int step = 12; // the radio buttons' spacing, dialog units
        const auto is_power = [](const wincommon::res::dialog_control& c) {
            return c.id == standby || c.id == standby_no_wake || c.id == hibernate;
        };
        const int removed = static_cast<int>(std::ranges::count_if(tmpl->controls, is_power));
        std::vector<wincommon::res::dialog_control> kept;
        for (auto c : tmpl->controls) {
            if (is_power(c)) {
                continue;
            }
            // Up by the removed choices above it (whatever the template's order)
            const auto above = std::ranges::count_if(tmpl->controls, [&](const wincommon::res::dialog_control& p) {
                return is_power(p) && p.y < c.y;
            });
            c.y -= static_cast<int>(above) * step;
            if (c.id == shut_down) {
                c.style |= 0x00010000; // the group's tab stop moves to the first one left
            }
            kept.push_back(c);
        }
        tmpl->controls = std::move(kept);
        tmpl->height -= removed * step;
        // Its icon: the static's resource ID, a SHELL32 icon group
        std::vector<std::pair<std::uint16_t, std::uint16_t>> icons;
        for (const auto& c : tmpl->controls) {
            if (c.kind == wincommon::res::control_kind::static_text && (c.style & 0x1F) == 3 && c.text_id) {
                icons.emplace_back(c.id, *c.text_id);
            }
        }
        m_shut_down.emplace(std::move(*tmpl), "##win95.shutdown");
        for (const auto& [id, resource] : icons) {
            m_shut_down->set_icon(id, &m_theme->icon(res::shell32_icon(*m_installation, -resource), 32));
        }
        m_shut_down->set_radio(shut_down);
        m_shut_down->open(*m_theme);
    }

    void dialogs::open_about() {
        auto shell32 = m_installation->module("SHELL32.DLL");
        if (!shell32) {
            return;
        }
        auto tmpl = shell32->dialog(about_template);
        if (!tmpl) {
            return;
        }
        const std::string version_key = "Software\\Microsoft\\Windows\\CurrentVersion";
        const res::registry& sys = m_installation->system();
        const std::string product = sys.string(version_key, "Version").value_or("Windows 95");
        m_about.emplace(std::move(*tmpl), "##win95.about");
        m_about->set_caption(with_arg(m_about->caption(), "Windows"));
        m_about->set_text(about_product, with_arg(m_about->text(about_product), "Windows"));
        m_about->set_text(about_version, product + " " + sys.string(version_key, "VersionNumber").value_or("") +
                                             sys.string(version_key, "SubVersionNumber").value_or(""));
        m_about->set_text(about_owner, sys.string(version_key, "RegisteredOwner").value_or(""));
        m_about->set_text(about_organization, sys.string(version_key, "RegisteredOrganization").value_or(""));
        // The memory: this machine's, in SHELL32's "%s КБ"; the resources: the free share of USER's and GDI's
        // heaps, which this playground hasn't, as an idle Windows 95 shows them
        const long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGESIZE);
        const unsigned long long kb = pages > 0 && page > 0 ? static_cast<unsigned long long>(pages) *
                                                                  static_cast<unsigned long long>(page) / 1024
                                                            : 0;
        // WIN.INI's text is in the code page: a Russian Windows' separator is a no-break space (0xA0)
        const std::string separator = wincommon::res::ansi_to_utf8(
            m_installation->win_ini().get("intl", "sThousand").value_or(" "), m_installation->codepage());
        m_about->set_text(about_memory, with_arg(shell32->string(62).value_or("%s KB"), grouped(kb, separator)));
        std::string free = shell32->string(63).value_or("%d%% free");
        if (const std::size_t at = free.find("%d%%"); at != std::string::npos) {
            free.replace(at, 4, "87%");
        }
        m_about->set_text(about_resources, free);
        // ShellAbout's default icon: Windows' logo, USER.EXE's first icon (USER32 only thunks to USER.EXE)
        if (const auto user = m_installation->find("USER.EXE")) {
            m_about->set_icon(about_icon, &m_theme->icon(res::icon_ref{*user, 0}, 32));
        }
        m_about->open(*m_theme, look::irect{0, 0, 0, 0});
    }

    dialog_result dialogs::run(nkx::ui::context& ui) {
        dialog_result r;
        if (m_run) {
            if (const auto id = m_run->run(ui, *m_theme)) {
                if (*id == ui::id_ok) {
                    const std::string typed = m_run->text(run_field);
                    std::optional<std::filesystem::path> path = m_installation->map_dos_path(typed);
                    std::error_code ec;
                    if (path && std::filesystem::is_directory(*path, ec)) {
                        r.open_folder = *path;
                    }
                }
                if (*id == ui::id_ok || *id == ui::id_cancel) {
                    m_run.reset();
                }
            }
        }
        if (m_shut_down) {
            if (const auto id = m_shut_down->run(ui, *m_theme)) {
                if (*id == ui::id_ok) {
                    const int choice = m_shut_down->radio();
                    r.quit = choice == shut_down || choice == restart || choice == restart_dos;
                }
                if (*id == ui::id_ok || *id == ui::id_cancel) {
                    m_shut_down.reset();
                }
            }
        }
        if (m_about) {
            if (const auto id = m_about->run(ui, *m_theme); id && (*id == ui::id_ok || *id == ui::id_cancel)) {
                m_about.reset();
            }
        }
        return r;
    }
}
