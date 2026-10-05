#pragma once

/**
 * @file message_box.hh
 * @brief Message boxes: USER lays them out in code (there is no template). An icon left, the text wrapped beside
 * it, the buttons centered under both, in the system font. Not checked against Windows 3.1 at VGA (no reference
 * yet): the layout follows USER-derived code (Wine's MessageBox), the metrics Windows 3.1's dialogs.
 */

#include "ui/dialog_box.hh"

#include <string>

namespace win311::ui {
    enum class mb_buttons : std::uint8_t { ok, ok_cancel, yes_no, yes_no_cancel, retry_cancel };

    inline constexpr std::uint16_t id_yes = 6;
    inline constexpr std::uint16_t id_no = 7;
    inline constexpr std::uint16_t id_retry = 4;

    /// The display driver's system icons (OIC_*)
    inline constexpr std::uint16_t icon_hand = 32513;
    inline constexpr std::uint16_t icon_question = 32514;
    inline constexpr std::uint16_t icon_exclamation = 32515;
    inline constexpr std::uint16_t icon_asterisk = 32516;

    /// A message box named `name` (open() it), its icon `icon` (null: none; it must outlive the box)
    [[nodiscard]] dialog_box make_message_box(const look::theme& t, std::string name, std::string caption,
                                              const std::string& text, const nkx::sdlpp::texture* icon, mb_buttons buttons);
}
