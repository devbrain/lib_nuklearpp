/**
 * @file chart_tab.cc
 * @brief The overview's "Chart" tab: a value under the mouse shows in a tooltip, a click selects it
 */

#include "overview/common.hh"
#include "overview/tabs.hh"

namespace gallery::overview {
    void chart_tab::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::tab, "Chart") {
            nkx_row(ctx, 15, 1) {
                nkx::checkbox(ctx, show_markers, "Show markers");
            }
            const nkx::chart_options options{.markers = show_markers};
            const nkx::series_options unit{.min = -1, .max = 1};

            // line chart
            nkx_row(ctx, 100, 1) {
                const auto r = nkx::chart(ctx, options, nkx::lines(32, cosine_at, unit));
                if (r.hovered_point) {
                    nkx::tooltip(ctx, "Value: ", nkx::fixed(r.hovered_point->value, 2));
                }
                if (r) {
                    line_index = r.clicked_point->index;
                }
            }
            if (line_index) {
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Selected value: ", nkx::fixed(cosine_at(*line_index), 2));
                }
            }

            // column chart
            nkx_row(ctx, 100, 1) {
                const auto r = nkx::chart(ctx, options, nkx::columns(32, abs_sine_at, {.min = 0, .max = 1}));
                if (r.hovered_point) {
                    nkx::tooltip(ctx, "Value: ", nkx::fixed(r.hovered_point->value, 2));
                }
                if (r) {
                    column_index = r.clicked_point->index;
                }
            }
            if (column_index) {
                nkx_row(ctx, 20, 1) {
                    nkx::label(ctx, "Selected value: ", nkx::fixed(abs_sine_at(*column_index), 2));
                }
            }

            // mixed chart
            nkx_row(ctx, 100, 1) {
                nkx::chart(ctx, options, nkx::columns(32, abs_sine_at, {.min = 0, .max = 1}),
                          nkx::lines(32, cosine_at, unit), nkx::lines(32, sine_at, unit));
            }

            // mixed colored chart
            nkx_row(ctx, 100, 1) {
                nkx::chart(ctx, options,
                          nkx::lines(32, abs_sine_at, {.min = 0, .max = 1, .color = nkx::color(255, 0, 0),
                                                      .highlight = nkx::color(150, 0, 0)}),
                          nkx::lines(32, cosine_at, {.min = -1, .max = 1, .color = nkx::color(0, 0, 255),
                                                    .highlight = nkx::color(0, 0, 150)}),
                          nkx::lines(32, sine_at, {.min = -1, .max = 1, .color = nkx::color(0, 255, 0),
                                                  .highlight = nkx::color(0, 150, 0)}));
            }
        }
    }
}
