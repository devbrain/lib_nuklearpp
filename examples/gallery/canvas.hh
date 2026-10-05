#pragma once

/**
 * @file canvas.hh
 * @brief "Canvas" (Nuklear's demo/common/canvas.c): every nkx::canvas shape in one nkx::custom_widget
 */

#include <nuklearpp/nuklearpp.hh>

namespace gallery {
    void canvas_window(nkx::context_ref ctx, bool& open);
}
