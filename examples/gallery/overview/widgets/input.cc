/**
 * @file input.cc
 * @brief Widgets / "Input": filtered fields, a password, a box, a field that submits on Enter
 */

#include "widgets.hh"

#include <utility>

namespace gallery::overview::widgets {
    void input_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Input") {
            constexpr std::size_t field_length = 63;
            nkx_grid(ctx, 25, nkx::px(120), nkx::px(150)) {
                const std::array<std::pair<const char*, nk_plugin_filter>, 6> fields{{
                    {"Default:", nkx::filter::any}, {"Int:", nkx::filter::decimal}, {"Float:", nkx::filter::floating},
                    {"Hex:", nkx::filter::hex}, {"Octal:", nkx::filter::oct}, {"Binary:", nkx::filter::binary},
                }};
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    nkx::label(ctx, fields[i].first);
                    nkx::edit(ctx, {.flags = nkx::edit_simple, .filter = fields[i].second, .max_length = field_length},
                             filtered[i]);
                }

                nkx::label(ctx, "Password:");
                nkx::edit(ctx, {.max_length = field_length, .password = true}, password);

                nkx::label(ctx, "Field:");
                nkx::edit(ctx, {.max_length = field_length}, field);

                nkx::label(ctx, "Field 2:");
                nkx::edit(ctx, {.flags = nkx::edit_flags::selectable | nkx::edit_flags::clipboard,
                               .max_length = field_length}, field2);

                nkx::label(ctx, "Box:");
            }
            nkx_row(ctx, 180, 1, 278.0f) {
                nkx::edit(ctx, {.flags = nkx::edit_box, .max_length = 511}, box);
            }

            nkx_row(ctx, 25, nkx::px(120), nkx::px(150)) {
                const auto entered = nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter,
                                                    .filter = nkx::filter::ascii, .max_length = field_length},
                                              submit);
                if (nkx::button(ctx, "Submit") || entered.committed) {
                    box += submit;
                    box += '\n';
                    submit.clear();
                }
            }
        }
    }
}
