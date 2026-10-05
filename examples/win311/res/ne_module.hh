#pragma once

/**
 * @file ne_module.hh
 * @brief The shared module reader (wincommon) under the playground's names
 */

#include "wincommon/res/exe_module.hh"

namespace win311::res {
    using wincommon::res::control_kind;
    using wincommon::res::dialog_control;
    using wincommon::res::dialog_template;
    using wincommon::res::menu_item;
    using wincommon::res::resource_kind;
    using ne_module = wincommon::res::exe_module;
}
