/**
 * @file widgets.cc
 * @brief The toolkit's containers and lists: splitter, status bar, toolbar, tab bar, list view; their default
 * painter
 */

#include <nuklearpp/ui/widgets.hh>
#include <nuklearpp/ui/window.hh>

#include <nuklearpp/input.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/menu.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "mnemonic.hh"
#include "keyboard_state.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <limits>
#include <climits>
#include <cmath>

namespace nkx::ui {
    namespace {
        [[nodiscard]] float font_height(const nk_context* ctx) {
            return ctx->style.font != nullptr ? ctx->style.font->height : 13.0f;
        }

        /// The current panel's content width
        [[nodiscard]] float content_width(const nk_context* ctx) {
            return ctx->current != nullptr && ctx->current->layout != nullptr ? ctx->current->layout->bounds.w : 0;
        }
    }

    // =========================================================================================================
    // Splitter
    // =========================================================================================================

    splitter::splitter(context& ui, id name, const splitter_options& options)
        : m_ui(ui),
          m_state(&identity::kept_state<splitter_state>(ui, "##nkx.splitter", name)),
          m_name(name),
          m_options(options) {
        start();
    }

    splitter::splitter(context& ui, id name, splitter_state& state, const splitter_options& options)
        : m_ui(ui),
          m_state(&state),
          m_name(name),
          m_options(options) {
        start();
    }

    void splitter::start() {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_splitter must be used inside a window or group");
        if (ctx->current == nullptr) {
            return;
        }
        m_begun = true;
        m_outer = internal::building(m_ui).split;
        internal::building(m_ui).split = this;
        // The panes' Nuklear groups, named once within the scopes open here (§19.4)
        m_pane_names[0] = identity::nuklear_name(m_ui, "##nkx.splitter.1", m_name);
        m_pane_names[1] = identity::nuklear_name(m_ui, "##nkx.splitter.2", m_name);
        m_height = m_options.height > 0 ? m_options.height : remaining_height(m_ui);
        const bool across = m_options.direction == split::horizontal;
        const struct nk_vec2 spacing = ctx->style.window.spacing;
        // The row's two spacings come out of the panes
        const float total = (across ? content_width(ctx) - 2 * spacing.x : m_height - 2 * spacing.y) - m_options.gap;
        const float ratio = m_state->ratio < 0 ? m_options.initial : m_state->ratio;
        const float low = std::min(m_options.min_pane, total / 2);
        m_first = std::clamp(std::round(total * ratio), low, std::max(low, total - low));
        m_second = std::max(0.0f, total - m_first);
        if (across) {
            nk_layout_row_begin(ctx, NK_STATIC, m_height, 3);
        }
    }

    bool splitter::begin_pane() {
        nk_context* ctx = m_ui.native();
        const bool across = m_options.direction == split::horizontal;
        if (m_pane > 1) {
            return false;
        }
        if (m_pane == 1) {
            // The gap: dragged, it moves the share
            if (across) {
                nk_layout_row_push(ctx, m_options.gap);
            } else {
                nk_layout_row_dynamic(ctx, m_options.gap, 1);
            }
            struct nk_rect gap{};
            (void)nk_widget(&gap, ctx);
            const auto in = nkx::input(m_ui);
            const bool off = effectively_disabled(ctx);
            const bool over = !off && hits(ctx, gap, in.mouse_position()); // (the hit test: §17.1)
            if (in.mouse_pressed(nkx::mouse_button::left) && over) {
                m_state->dragging = true;
            }
            if (off) {
                m_state->dragging = false; // disabled mid-drag: the drag ends
            }
            if (m_state->dragging) {
                if (in.mouse_down(nkx::mouse_button::left)) {
                    const float total = m_first + m_second;
                    const float delta = across ? in.mouse_delta().x : in.mouse_delta().y;
                    if (total > 0) {
                        const float low = std::min(m_options.min_pane, total / 2);
                        const float first = std::clamp(m_first + delta, low, std::max(low, total - low));
                        m_state->ratio = first / total;
                    }
                } else {
                    m_state->dragging = false;
                }
            }
            m_ui.current_widget_painter().splitter_gap(nkx::canvas(m_ui.ref()),
                                                       {.bounds = gap, .direction = m_options.direction,
                                                        .active = m_state->dragging || over},
                                                       m_ui.current_theme());
        }
        const float size = m_pane == 0 ? m_first : m_second;
        if (across) {
            nk_layout_row_push(ctx, size);
        } else {
            nk_layout_row_dynamic(ctx, size, 1);
        }
        const std::string& group = m_pane_names[m_pane == 0 ? 0 : 1];
        ++m_pane;
        const nk_flags flags = m_options.scrollbars ? 0 : NK_WINDOW_NO_SCROLLBAR;
        m_group_open = nk_group_begin(ctx, group.c_str(), flags) != 0;
        return m_group_open;
    }

    void splitter::end_pane() {
        if (m_group_open) {
            nk_group_end(m_ui.native());
            m_group_open = false;
        }
    }

    splitter::~splitter() {
        if (!m_begun) {
            return;
        }
        if (m_options.direction == split::horizontal) {
            nk_layout_row_end(m_ui.native());
        }
        internal::building(m_ui).split = m_outer;
    }

    pane::pane(context& ui)
        : m_splitter(internal::building(ui).split) {
        DEBUG_ENFORCE(m_splitter != nullptr && "nkx_ui_pane must be used inside nkx_ui_splitter");
        if (m_splitter != nullptr) {
            m_open = m_splitter->begin_pane();
        }
    }

    pane::~pane() {
        if (m_splitter != nullptr) {
            m_splitter->end_pane();
        }
    }

    // =========================================================================================================
    // Status bar
    // =========================================================================================================

    float status_bar_height(const context& ui, const status_bar_options& options) {
        const nk_context* ctx = ui.native();
        const float bar = options.height > 0 ? options.height : (ctx->style.font != nullptr ? ctx->style.font->height : 13.0f) + 6;
        return bar + ctx->style.window.spacing.y;
    }

    status_bar::status_bar(context& ui, const status_bar_options& options)
        : m_ui(ui) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_status_bar must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        m_begun = true;
        m_height = status_bar_height(ui, options) - ctx->style.window.spacing.y;
        // Down to the window's bottom
        const float rest = remaining_height(ui) - status_bar_height(ui, options);
        if (rest > 0) {
            // An empty cell (nk_spacing would complete the row and start another as tall)
            nk_layout_row_dynamic(ctx, rest, 1);
            struct nk_rect unused{};
            (void)nk_widget(&unused, ctx);
        }
        m_outer = internal::building(ui).status;
        internal::building(ui).status = this;
    }

    void status_bar::add(std::string_view text, float width) {
        m_sections.push_back({std::string(text), width});
    }

    status_bar::~status_bar() {
        if (!m_begun) {
            return;
        }
        nk_context* ctx = m_ui.native();
        internal::building(m_ui).status = m_outer;
        nk_layout_row_dynamic(ctx, m_height, 1);
        struct nk_rect bar{};
        if (nk_widget(&bar, ctx) == NK_WIDGET_INVALID) {
            return;
        }
        constexpr float gap = 4;
        float fixed = 0;
        int fills = 0;
        for (const section& s : m_sections) {
            if (s.width > 0) {
                fixed += s.width;
            } else {
                ++fills;
            }
        }
        const float gaps = gap * static_cast<float>(std::max<std::size_t>(1, m_sections.size()) - 1);
        const float fill = fills > 0 ? std::max(0.0f, (bar.w - fixed - gaps) / static_cast<float>(fills)) : 0;
        std::vector<status_view> views;
        float x = bar.x;
        for (const section& s : m_sections) {
            const float w = s.width > 0 ? s.width : fill;
            views.push_back({s.text, nk_rect(x, bar.y, w, bar.h)});
            x += w + gap;
        }
        m_ui.current_widget_painter().status_bar(nkx::canvas(m_ui.ref()),
                                                 {.bounds = bar, .sections = views, .font = ctx->style.font},
                                                 m_ui.current_theme());
    }

    void status_section(context& ui, std::string_view text, float width) {
        status_bar* bar = internal::building(ui).status;
        DEBUG_ENFORCE(bar != nullptr && "nkx::ui::status_section must be used inside nkx_ui_status_bar");
        if (bar != nullptr) {
            bar->add(text, width);
        }
    }

    // =========================================================================================================
    // Toolbar
    // =========================================================================================================

    toolbar::toolbar(context& ui, const toolbar_options& options)
        : m_ui(ui),
          m_height(options.height) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_toolbar must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        m_begun = true;
        nk_layout_space_begin(ctx, NK_STATIC, m_height, INT_MAX);
        m_outer = internal::building(ui).tools;
        internal::building(ui).tools = this;
    }

    nkx::rect toolbar::next(float width) {
        const struct nk_rect r = nk_rect(m_x, 0, width, m_height);
        m_x += width + 2;
        nk_layout_space_push(m_ui.native(), r);
        return r;
    }

    toolbar::~toolbar() {
        if (!m_begun) {
            return;
        }
        internal::building(m_ui).tools = m_outer;
        nk_layout_space_end(m_ui.native());
    }

    namespace {
        template<typename Draw>
        nkx::button_result tool(context& ui, float width, const tool_button_options& options, Draw&& draw) {
            toolbar* bar = internal::building(ui).tools;
            DEBUG_ENFORCE(bar != nullptr && "nkx::ui::tool_button must be used inside nkx_ui_toolbar");
            if (bar == nullptr) {
                return {};
            }
            nk_context* ctx = ui.native();
            const struct nk_rect slot = bar->next(width);
            bool clicked = false;
            {
                // Checked: drawn pressed (the style set and restored directly: §19.1)
                nkx::style_scope pressed;
                if (options.checked) {
                    const struct nk_style_item active = ctx->style.button.active;
                    pressed.set(ctx->style.button.normal, active).set(ctx->style.button.hover, active);
                }
                // Grayed: core's scope, which nests (Nuklear's raw end would end an enclosing disabled scope)
                const nkx::disabled scope(ui, options.disabled);
                clicked = draw(ctx);
            }
            // Its tooltip while the mouse is over it, and not over a window above it (a dialog it opened): §17.1
            const struct nk_rect bounds = nk_layout_space_rect_to_screen(ctx, slot);
            // Disabled (its option or an enclosing scope), it reports no mouse, as the toolkit's controls
            const nkx::widget_result o = observed(ui, bounds, options.disabled || effectively_disabled(ctx));
            if (!options.tooltip.empty() && hits(ctx, bounds, ctx->input.mouse.pos)) {
                const std::string tip(options.tooltip);
                nk_tooltip(ctx, tip.c_str());
            }
            // As a push button reports itself (§21.4): its bounds anchor a drop-down menu under it
            return nkx::button_result{clicked && !options.disabled, o.hovered, o.active, o.entered, o.exited, bounds};
        }
    }

    nkx::button_result tool_button(context& ui, std::string_view text, const tool_button_options& options) {
        nk_context* ctx = ui.native();
        const float w = options.width > 0 ? options.width
                                          : text_width(ctx->style.font, text) + 2 * ctx->style.button.padding.x + 8;
        return tool(ui, w, options, [&](nk_context* c) {
            return nk_button_text(c, text.data(), static_cast<int>(text.size())) != 0;
        });
    }

    nkx::button_result tool_button(context& ui, const struct nk_image& image, const tool_button_options& options) {
        toolbar* bar = internal::building(ui).tools;
        const float w = options.width > 0 ? options.width : (bar != nullptr ? bar->height() : 28);
        return tool(ui, w, options, [&](nk_context* c) { return nk_button_image(c, image) != 0; });
    }

    bool step_selection(context& ui, int& selected, int count, int page, const step_options& options) {
        if (count <= 0) {
            return false;
        }
        page = std::max(1, page);
        const int from = std::clamp(selected, 0, count - 1);
        std::optional<int> wanted;
        // (none selected: from just before the first row)
        const auto next = [&] { return take_own_key(ui, key::down) || (options.horizontal && take_own_key(ui, key::right)); };
        const auto back = [&] { return take_own_key(ui, key::up) || (options.horizontal && take_own_key(ui, key::left)); };
        if (next()) wanted = selected < 0 ? 0 : from + 1;
        else if (back()) wanted = selected < 0 ? 0 : from - 1;
        else if (take_own_key(ui, key::page_down)) wanted = (selected < 0 ? -1 : from) + page;
        else if (take_own_key(ui, key::page_up)) wanted = selected < 0 ? 0 : from - page;
        else if (take_own_key(ui, key::home)) wanted = 0;
        else if (take_own_key(ui, key::end)) wanted = count - 1;
        if (!wanted) {
            return false;
        }
        const int to = std::clamp(*wanted, 0, count - 1);
        const bool moved = to != selected;
        selected = to;
        return moved;
    }

    press_event press_in(context& ui, nkx::rect area) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::press_in must be used inside a window");
        press_event e;
        if (ctx->current == nullptr || effectively_disabled(ctx) || under_modal(ui, building_window(ctx))) {
            return e;
        }
        const auto in = nkx::input(ui);
        e.at = in.mouse_position();
        if (!hits(ctx, area, e.at)) {
            return e;
        }
        e.pressed = in.mouse_pressed(nkx::mouse_button::left);
        e.double_clicked = in.mouse_pressed(nkx::mouse_button::double_click);
        return e;
    }

    nkx::button_result press_area(context& ui, press_state& state, nkx::rect bounds_arg) {
        nkx::button_result r;
        r.bounds = bounds_arg;
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::press_area must be used inside a window");
        if (ctx->current == nullptr) {
            return r;
        }
        const bool off = effectively_disabled(ctx);
        if (off || under_modal(ui, building_window(ctx))) {
            state.cancel(); // (a modal hides the mouse from it: as Windows cancels a capture then, §17.6)
        }
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool now = !off && hits(ctx, r.bounds, p); // (the hit test: §16.1)
        const bool before = !off && hits(ctx, r.bounds, ctx->input.mouse.prev);
        if (now && in.mouse_pressed(nkx::mouse_button::left)) {
            state.m_held = true;
        }
        // Held, the press has the mouse: over it is where the region is, whatever is above
        const bool over = state.m_held && inside(r.bounds, p);
        r.hovered = now;
        r.active = over;
        r.entered = now && !before;
        r.exited = before && !now;
        if (state.m_held && !in.mouse_down(nkx::mouse_button::left)) {
            r.clicked = over;
            r.active = false;
            state.m_held = false;
        }
        return r;
    }

    void tool_separator(context& ui) {
        toolbar* bar = internal::building(ui).tools;
        DEBUG_ENFORCE(bar != nullptr && "nkx::ui::tool_separator must be used inside nkx_ui_toolbar");
        if (bar == nullptr) {
            return;
        }
        (void)bar->next(8);
        struct nk_rect r{};
        if (nk_widget(&r, ui.native()) != NK_WIDGET_INVALID) {
            ui.current_widget_painter().tool_separator(nkx::canvas(ui.ref()), r, ui.current_theme());
        }
    }

    // =========================================================================================================
    // Tabs
    // =========================================================================================================

    namespace {
        /// The bar; `bar_out`: where it was laid out (empty without tabs)
        int tab_bar_with(context& ui, std::uint64_t id, string_list labels, int& current,
                         struct nk_rect* bar_out = nullptr);

        /// A caller-state bar's result: the bar's geometry and the mouse on it, as the controls' (§29.4)
        [[nodiscard]] nkx::widget_result tab_bar_result(const context& ui, struct nk_rect bar, bool changed) {
            nkx::widget_result r = observed(ui, bar, effectively_disabled(ui.native()));
            r.changed = changed;
            return r;
        }
    }

    int tab_bar(context& ui, id name, string_list labels) {
        return tab_bar_with(ui, focus_key(ui, name), labels, identity::kept_state<int>(ui, "##nkx.tabs", name));
    }

    nkx::widget_result tab_bar(context& ui, id name, int& current, string_list labels) {
        const int before = current;
        struct nk_rect bar{};
        (void)tab_bar_with(ui, focus_key(ui, name), labels, current, &bar);
        return tab_bar_result(ui, bar, current != before);
    }

    nkx::widget_result tab_bar(context& ui, string_list labels, int& current) {
        std::string all;
        for (const std::string_view l : labels) {
            all += l;
            all += '\n';
        }
        const int before = current;
        struct nk_rect bar{};
        (void)tab_bar_with(ui, focus_key(ui, all), labels, current, &bar);
        return tab_bar_result(ui, bar, current != before);
    }

    namespace {
    int tab_bar_with(context& ui, std::uint64_t id, string_list labels, int& current, struct nk_rect* bar_out) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx::ui::tab_bar must be used inside a window");
        const int n = static_cast<int>(labels.size());
        if (ctx->current == nullptr || n == 0) {
            return -1;
        }
        current = std::clamp(current, 0, n - 1);
        // Keys: Left and Right when focused; Ctrl+Tab and Ctrl+Shift+Tab anywhere in the window
        const nk_hash window = logical_window(ui);
        const bool off = effectively_disabled(ctx);
        const bool focused = !off && internal::keyboard_of(ui).focused(window, id);
        if (focused) {
            if (take_own_key(ui, key::left)) current = std::max(0, current - 1);
            if (take_own_key(ui, key::right)) current = std::min(n - 1, current + 1);
        }
        if (!off && internal::keyboard_of(ui).scope(ui) == window && !internal::keyboard_of(ui).held(window)) {
            if (take_own_key(ui, {key::tab, {.ctrl = true}})) current = (current + 1) % n;
            if (take_own_key(ui, {key::tab, {.shift = true, .ctrl = true}})) current = (current + n - 1) % n;
        }
        const struct nk_user_font* font = ctx->style.font;
        const struct nk_vec2 pad = ctx->style.button.padding;
        const float h = font_height(ctx) + 2 * pad.y + 6;
        const auto in = nkx::input(ui);

        nk_layout_space_begin(ctx, NK_STATIC, h, n);
        std::vector<tab_view> views;
        float x = 0;
        int i = 0;
        for (const std::string_view label : labels) {
            const float w = mnemonic_text_width(font, label) + 2 * pad.x + 12;
            nk_layout_space_push(ctx, nk_rect(x, 0, w, h));
            struct nk_rect r{};
            (void)nk_widget(&r, ctx);
            const bool over = !off && hits(ctx, r, in.mouse_position()); // (the hit test: §17.1)
            if (over && in.mouse_pressed(nkx::mouse_button::left)) {
                current = i;
            }
            views.push_back({label, r, false, over});
            x += w;
            ++i;
        }
        for (std::size_t k = 0; k < views.size(); ++k) {
            views[k].current = static_cast<int>(k) == current;
        }
        // The row (Nuklear's space bounds give the panel's top, not the row's: the tabs' is the row's)
        struct nk_rect bar = nk_layout_space_bounds(ctx);
        bar.y = views.front().bounds.y;
        bar.h = h;
        nk_layout_space_end(ctx);
        if (bar_out != nullptr) {
            *bar_out = bar;
        }
        const widget_painter& painter = ui.current_widget_painter();
        painter.tab_bar(nkx::canvas(ui.ref()), {.bounds = bar, .tabs = views, .font = font}, ui.current_theme());
        const focus_result f = register_focusable(ui, id, bar, {.mnemonic = 0, .action = mnemonic_action::focus,
                                                       .takes_text = false, .tab_stop = true});
        // Each tab's & letter: Alt+letter (a plain one in a modal) selects it and focuses the bar (§28.11)
        if (!off) {
            for (std::size_t k = 0; k < views.size(); ++k) {
                const char32_t letter = mnemonic_letter(views[k].label);
                if (letter == 0) {
                    continue;
                }
                const focus_result t = internal::keyboard_of(ui).add(window, identity::mix(id, k + 1), views[k].bounds,
                                                     {.mnemonic = letter, .action = mnemonic_action::press,
                                                      .takes_text = false, .tab_stop = false, .focus_on_click = false},
                                                     false);
                if (t.mnemonic) {
                    current = static_cast<int>(k);
                    internal::keyboard_of(ui).focus(ui, window, id);
                }
            }
        }
        if (f.focused || focused) {
            const struct nk_rect t = views[static_cast<std::size_t>(current)].bounds;
            painter.focus_ring(nkx::canvas(ui.ref()), nk_rect(t.x + 3, t.y + 3, t.w - 6, t.h - 6), ui.current_theme());
        }
        return current;
    }
    }

    tab_page::tab_page(context& ui, id name, const tab_page_options& options)
        : m_ui(ui) {
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_tab_page must be used inside a window");
        const float h = options.height > 0 ? options.height : remaining_height(ui);
        nk_layout_row_dynamic(ctx, h, 1);
        const std::string group = identity::nuklear_name(ui, "##nkx.tab_page", name);
        m_open = nk_group_begin(ctx, group.c_str(), NK_WINDOW_BORDER | (options.scrollbars ? 0 : NK_WINDOW_NO_SCROLLBAR)) != 0;
    }

    tab_page::~tab_page() {
        if (m_open) {
            nk_group_end(m_ui.native());
        }
    }

    // =========================================================================================================
    // List view
    // =========================================================================================================

    bool list_state::selected(int row) const noexcept {
        return std::ranges::binary_search(selection, row);
    }

    void list_state::select_only(int row) {
        selection.assign(1, row);
        anchor = row;
    }

    list::list(context& ui, id name, int row_count, const list_options& options)
        : m_ui(ui),
          m_state(&identity::kept_state<list_state>(ui, "##nkx.list", name)) {
        start(name, row_count, options);
    }

    list::list(context& ui, id name, list_state& state, int row_count, const list_options& options)
        : m_ui(ui),
          m_state(&state) {
        start(name, row_count, options);
    }

    void list::start(id name, int row_count, const list_options& options) {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && "nkx_ui_list must be used inside a window");
        if (ctx->current == nullptr) {
            return;
        }
        m_state->activated.reset();
        m_state->sort_changed = false;
        m_row_height = options.row_height > 0 ? options.row_height : font_height(ctx) + 4;
        const float total_h = options.height > 0 ? options.height : remaining_height(m_ui);
        const float outer_w = content_width(ctx);
        const struct nk_style_window& ws = ctx->style.window;
        const bool has_header = !options.columns.empty();
        const float header_h = has_header ? font_height(ctx) + 8 : 0;
        const float body_h = std::max(m_row_height, total_h - (has_header ? header_h + ws.spacing.y : 0));

        // The columns' widths inside the list's group (its padding, border and, when the rows overflow, scrollbar)
        const std::size_t n = std::max<std::size_t>(1, options.columns.size());
        if (m_state->widths.size() != n) {
            m_state->widths.assign(n, 0);
            for (std::size_t i = 0; i < options.columns.size(); ++i) {
                m_state->widths[i] = options.columns[i].width;
            }
        }
        // The rows the list has: as many as Nuklear's list view can be given (§19.5); the keys, the selection's
        // bounds and the drawing all count these
        const int row_height = std::max(1, static_cast<int>(m_row_height));
        const int rows =
            nkx::detail::list_view_rows(m_ui.ref(), row_height, static_cast<std::size_t>(std::max(row_count, 0)));
        // Nothing of the state past them: the focus row and the anchor at the last row, selected rows past it dropped
        // (the limit changed, the list shrank), before the mouse or the keys use them
        {
            list_state& s = *m_state;
            s.focus_row = std::min(s.focus_row, rows - 1);
            s.anchor = std::min(s.anchor, rows - 1);
            std::erase_if(s.selection, [rows](int r) { return r >= rows || r < 0; });
        }
        const float row_pitch = m_row_height + ws.spacing.y;
        const bool scrolls = static_cast<float>(rows) * row_pitch > body_h - 2 * ws.group_padding.y;
        const float inner_w = outer_w - 2 * ws.group_padding.x - 2 * ws.group_border - (scrolls ? ws.scrollbar_size.x : 0);
        float fixed = 0;
        int fills = 0;
        for (const float w : m_state->widths) {
            if (w > 0) {
                fixed += w;
            } else {
                ++fills;
            }
        }
        const float spacings = ws.spacing.x * static_cast<float>(n - 1);
        const float fill = fills > 0 ? std::max(20.0f, (inner_w - fixed - spacings) / static_cast<float>(fills)) : 0;
        m_widths.clear();
        for (const float w : m_state->widths) {
            m_widths.push_back(w > 0 ? w : fill);
        }

        if (has_header) {
            header(options, outer_w);
        }
        m_id = focus_key(m_ui, name);
        m_multi = options.multi;
        if (!m_multi && m_state->selection.size() > 1) {
            // (a selection made elsewhere: the focus row's, else the first)
            const bool keep_focus = std::ranges::binary_search(m_state->selection, m_state->focus_row);
            m_state->select_only(keep_focus ? m_state->focus_row : m_state->selection.front());
        }
        m_focused = !effectively_disabled(ctx) && internal::keyboard_of(m_ui).focused(logical_window(m_ui), m_id);
        if (m_focused) {
            keys(rows, body_h, options.multi);
        }
        nk_layout_row_dynamic(ctx, body_h, 1);
        const std::string id = identity::nuklear_name(m_ui, "##nkx.list", name); // (its scroll: §19.4)
        m_open = nk_list_view_begin(ctx, &m_view, id.c_str(), NK_WINDOW_BORDER, row_height, rows) != 0;
        if (m_open) {
            m_outer = internal::building(m_ui).rows;
            internal::building(m_ui).rows = this;
            const struct nk_rect area = ctx->current->layout->bounds;
            m_focused = register_focusable(m_ui, m_id, area, {.mnemonic = 0, .action = mnemonic_action::focus,
                                                     .takes_text = false, .tab_stop = true}).focused;
            if (m_scroll_to_focus && m_view.scroll_pointer != nullptr && m_state->focus_row >= 0) {
                // Keep the focus row in view (from the next frame)
                const float pitch = m_row_height + ctx->style.window.spacing.y;
                const float top = static_cast<float>(m_state->focus_row) * pitch;
                const float visible = area.h;
                float scroll = static_cast<float>(*m_view.scroll_pointer);
                if (top < scroll) {
                    scroll = top;
                } else if (top + pitch > scroll + visible) {
                    scroll = top + pitch - visible;
                }
                *m_view.scroll_pointer = static_cast<nk_uint>(std::max(0.0f, scroll));
            }
        }
    }

    void list::header(const list_options& options, float width) {
        nk_context* ctx = m_ui.native();
        const struct nk_style_window& ws = ctx->style.window;
        const float h = font_height(ctx) + 8;
        nk_layout_space_begin(ctx, NK_STATIC, h, 1);
        nk_layout_space_push(ctx, nk_rect(0, 0, width, h));
        struct nk_rect bar{};
        (void)nk_widget(&bar, ctx);
        nk_layout_space_end(ctx);

        // Cells line up with the rows' columns (inside the group's border and padding)
        const auto in = nkx::input(m_ui);
        const struct nk_vec2 mouse = in.mouse_position();
        std::vector<header_view> cells;
        float x = bar.x + ws.group_border + ws.group_padding.x;
        for (std::size_t i = 0; i < m_widths.size(); ++i) {
            const float w = i + 1 == m_widths.size() ? std::max(0.0f, bar.x + bar.w - x) : m_widths[i] + ws.spacing.x;
            const struct nk_rect cell = nk_rect(i == 0 ? bar.x : x, bar.y, i == 0 ? w + (x - bar.x) : w, bar.h);
            cells.push_back({i < options.columns.size() ? options.columns[i].title : std::string_view{}, cell,
                             m_state->sort_column == static_cast<int>(i), m_state->sort_ascending});
            x += m_widths[i] + ws.spacing.x;
        }

        // A divider's grip: 3 pixels either side of a cell's right edge; dragged, it resizes the column
        if (!effectively_disabled(ctx) && in.mouse_pressed(nkx::mouse_button::left) && hits(ctx, bar, mouse)) {
            for (std::size_t i = 0; i + 1 < cells.size(); ++i) {
                const float edge = cells[i].bounds.x + cells[i].bounds.w;
                if (std::abs(mouse.x - edge) <= 3 && mouse.y >= bar.y && mouse.y < bar.y + bar.h) {
                    m_state->dragging_divider = static_cast<int>(i);
                }
            }
            if (m_state->dragging_divider < 0) {
                for (std::size_t i = 0; i < cells.size(); ++i) {
                    if (inside(cells[i].bounds, mouse)) {
                        // A click on a header sorts by it; again, the other way
                        if (m_state->sort_column == static_cast<int>(i)) {
                            m_state->sort_ascending = !m_state->sort_ascending;
                        } else {
                            m_state->sort_column = static_cast<int>(i);
                            m_state->sort_ascending = true;
                        }
                        m_state->sort_changed = true;
                    }
                }
            }
        }
        if (effectively_disabled(ctx)) {
            m_state->dragging_divider = -1; // disabled mid-drag: the drag ends
        }
        if (m_state->dragging_divider >= 0) {
            if (in.mouse_down(nkx::mouse_button::left)) {
                const std::size_t i = static_cast<std::size_t>(m_state->dragging_divider);
                const float dx = in.mouse_delta().x;
                if (m_state->widths[i] > 0) {
                    m_state->widths[i] = std::max(20.0f, m_state->widths[i] + dx);
                } else if (i + 1 < m_state->widths.size() && m_state->widths[i + 1] > 0) {
                    m_state->widths[i + 1] = std::max(20.0f, m_state->widths[i + 1] - dx);
                }
            } else {
                m_state->dragging_divider = -1;
            }
        }
        m_ui.current_widget_painter().list_header(nkx::canvas(m_ui.ref()),
                                                  {.bounds = bar, .cells = cells, .font = ctx->style.font},
                                                  m_ui.current_theme());
    }

    void list::keys(int row_count, float view_height, bool multi) {
        if (row_count <= 0) {
            return;
        }
        list_state& s = *m_state;
        const int page = std::max(1, static_cast<int>(view_height / (m_row_height + m_ui->style.window.spacing.y)) - 1);
        const int from = std::clamp(s.focus_row, 0, row_count - 1);
        // Plain: move and select; Shift: extend from the anchor; Ctrl: move only
        for (const bool shift : {false, true}) {
            for (const bool ctrl : {false, true}) {
                const modifiers mods{.shift = shift, .ctrl = ctrl, .alt = false};
                std::optional<int> wanted;
                if (take_own_key(m_ui, {key::down, mods})) wanted = s.focus_row < 0 ? 0 : from + 1;
                else if (take_own_key(m_ui, {key::up, mods})) wanted = s.focus_row < 0 ? 0 : from - 1;
                else if (take_own_key(m_ui, {key::page_down, mods})) wanted = from + page;
                else if (take_own_key(m_ui, {key::page_up, mods})) wanted = from - page;
                else if (take_own_key(m_ui, {key::home, mods})) wanted = 0;
                else if (take_own_key(m_ui, {key::end, mods})) wanted = row_count - 1;
                if (!wanted) {
                    continue;
                }
                const int to = std::clamp(*wanted, 0, row_count - 1);
                s.focus_row = to;
                m_scroll_to_focus = true;
                if (ctrl && multi) {
                    continue;
                }
                if (shift && multi && s.anchor >= 0) {
                    s.selection.clear();
                    for (int r = std::min(s.anchor, to); r <= std::max(s.anchor, to); ++r) {
                        s.selection.push_back(r);
                    }
                } else {
                    s.select_only(to);
                }
            }
        }
        if (s.focus_row >= 0) {
            if (take_own_key(m_ui, key::space) || take_own_key(m_ui, {key::space, {.ctrl = true}})) {
                if (multi) {
                    const auto it = std::ranges::lower_bound(s.selection, s.focus_row);
                    if (it != s.selection.end() && *it == s.focus_row) {
                        s.selection.erase(it);
                    } else {
                        s.selection.insert(it, s.focus_row);
                    }
                    s.anchor = s.focus_row;
                } else {
                    s.select_only(s.focus_row);
                }
            }
            if (take_enter(m_ui)) {
                s.activated = s.focus_row;
            }
        }
    }

    list::~list() {
        if (m_open) {
            internal::building(m_ui).rows = m_outer;
            nk_list_view_end(&m_view);
        }
    }

    std::ranges::iota_view<int, int> visible_rows(const context& ui) {
        const list* l = internal::building(ui).rows;
        DEBUG_ENFORCE(l != nullptr && "nkx::ui::visible_rows must be used inside nkx_ui_list");
        if (l == nullptr) {
            return std::views::iota(0, 0);
        }
        return std::views::iota(l->first_visible(), std::max(l->first_visible(), l->end_visible()));
    }

    list_row_result list_row(context& ui, int row, string_list cells,
                             const list_row_options& options) {
        list* l = internal::building(ui).rows;
        DEBUG_ENFORCE(l != nullptr && "nkx::ui::list_row must be used inside nkx_ui_list");
        if (l == nullptr) {
            return {};
        }
        nk_context* ctx = ui.native();
        const std::span<const float> widths = internal_access::widths(*l);
        nk_layout_row_begin(ctx, NK_STATIC, internal_access::row_height(*l), static_cast<int>(widths.size()));
        std::vector<nkx::rect> rects;
        for (const float w : widths) {
            nk_layout_row_push(ctx, w);
            struct nk_rect r{};
            (void)nk_widget(&r, ctx);
            rects.push_back(r);
        }
        nk_layout_row_end(ctx);

        list_row_result result;
        const struct nk_rect first = rects.front();
        const struct nk_rect last = rects.back();
        result.bounds = nk_rect(first.x, first.y, last.x + last.w - first.x, first.h);
        const auto in = nkx::input(ui);
        result.hovered = !effectively_disabled(ctx) && hits(ctx, result.bounds, in.mouse_position()); // (§17.1)

        list_state& s = internal_access::state(*l);
        if (result.hovered && in.mouse_pressed(nkx::mouse_button::left)) {
            result.clicked = true;
            s.focus_row = row;
            // Ctrl and Shift only in a list that selects several rows (§17.4)
            const bool ctrl = internal_access::multi(*l) && nk_input_is_key_down(&ctx->input, NK_KEY_CTRL) != 0;
            const bool shift = internal_access::multi(*l) && nk_input_is_key_down(&ctx->input, NK_KEY_SHIFT) != 0;
            if (shift && s.anchor >= 0) {
                s.selection.clear();
                for (int r = std::min(s.anchor, row); r <= std::max(s.anchor, row); ++r) {
                    s.selection.push_back(r);
                }
            } else if (ctrl) {
                const auto it = std::ranges::lower_bound(s.selection, row);
                if (it != s.selection.end() && *it == row) {
                    s.selection.erase(it);
                } else {
                    s.selection.insert(it, row);
                }
                s.anchor = row;
            } else {
                s.select_only(row);
            }
        }
        if (result.hovered && in.mouse_pressed(nkx::mouse_button::double_click)) {
            result.activated = true;
            s.activated = row;
        }
        result.activated = result.activated || s.activated == row; // double-clicked, or Enter on the focus row
        result.selected = s.selected(row);

        std::vector<std::string_view> texts(cells.begin(), cells.end());
        texts.resize(rects.size());
        ui.current_widget_painter().list_row(nkx::canvas(ui.ref()),
                                             {.bounds = result.bounds, .cells = rects, .texts = texts,
                                              .icon = options.icon ? &*options.icon : nullptr,
                                              .selected = result.selected,
                                              .focused = internal_access::focused(*l) && s.focus_row == row,
                                              .hovered = result.hovered, .font = ctx->style.font},
                                             ui.current_theme());
        return result;
    }

    splitter_state& splitter_state_of(context& ui, id name) {
        return identity::kept_state<splitter_state>(ui, "##nkx.splitter", name);
    }

    int& tab_state_of(context& ui, id name) {
        return identity::kept_state<int>(ui, "##nkx.tabs", name);
    }

    list_state& list_state_of(context& ui, id name) {
        return identity::kept_state<list_state>(ui, "##nkx.list", name);
    }

    // =========================================================================================================
    // The default painter: flat, from the toolkit theme
    // =========================================================================================================

    widget_painter::~widget_painter() = default;

    void widget_painter::tab_bar(const nkx::canvas& c, const tab_bar_view& v, const resolved_theme& t) const {
        const struct nk_rect bar = v.bounds;
        const std::span<const tab_view> tabs = v.tabs;
        const struct nk_user_font* font = v.font;
        const float fh = font != nullptr ? font->height : 0;
        const float base = bar.y + bar.h - 1;
        for (const tab_view& tab : tabs) {
            const struct nk_rect r = tab.current ? tab.bounds : nkx::rect(tab.bounds.x, tab.bounds.y + 2, tab.bounds.w,
                                                                          tab.bounds.h - 2);
            c.fill_rect(r, tab.current ? t.tab_active : t.tab_inactive);
            c.line(nk_vec2(r.x, r.y + r.h), nk_vec2(r.x, r.y), t.divider);
            c.line(nk_vec2(r.x, r.y), nk_vec2(r.x + r.w - 1, r.y), t.divider);
            c.line(nk_vec2(r.x + r.w - 1, r.y), nk_vec2(r.x + r.w - 1, r.y + r.h), t.divider);
            draw_mnemonic_text(c, font, tab.label,
                               nk_vec2(r.x + std::floor((r.w - mnemonic_text_width(font, tab.label)) / 2),
                                       r.y + std::floor((r.h - fh) / 2)),
                               t.tab_text);
        }
        // The line the page hangs from, open under the current tab
        float x = bar.x;
        for (const tab_view& tab : tabs) {
            if (tab.current) {
                c.line(nk_vec2(x, base), nk_vec2(tab.bounds.x, base), t.divider);
                x = tab.bounds.x + tab.bounds.w;
            }
        }
        c.line(nk_vec2(x, base), nk_vec2(bar.x + bar.w, base), t.divider);
    }

    void widget_painter::splitter_gap(const nkx::canvas& c, const splitter_gap_view& v, const resolved_theme& t) const {
        const struct nk_rect gap = v.bounds;
        const split direction = v.direction;
        const bool active = v.active;
        if (active) {
            c.fill_rect(gap, t.divider);
            return;
        }
        // A short grip in the middle
        if (direction == split::horizontal) {
            const float x = gap.x + std::floor(gap.w / 2);
            const float y = gap.y + gap.h / 2;
            c.line(nk_vec2(x, y - 12), nk_vec2(x, y + 12), t.divider, {.thickness = 2});
        } else {
            const float y = gap.y + std::floor(gap.h / 2);
            const float x = gap.x + gap.w / 2;
            c.line(nk_vec2(x - 12, y), nk_vec2(x + 12, y), t.divider, {.thickness = 2});
        }
    }

    void widget_painter::tool_separator(const nkx::canvas& c, struct nk_rect r, const resolved_theme& t) const {
        const float x = r.x + std::floor(r.w / 2);
        c.line(nk_vec2(x, r.y + 4), nk_vec2(x, r.y + r.h - 4), t.divider);
    }

    void widget_painter::list_header(const nkx::canvas& c, const list_header_view& v, const resolved_theme& t) const {
        const struct nk_rect bar = v.bounds;
        const std::span<const header_view> cells = v.cells;
        const struct nk_user_font* font = v.font;
        const float fh = font != nullptr ? font->height : 0;
        c.fill_rect(bar, t.header_background);
        for (const header_view& cell : cells) {
            const struct nk_rect r = cell.bounds;
            c.text({.font = font}, nk_rect(r.x + 6, r.y + std::floor((r.h - fh) / 2), std::max(0.0f, r.w - 18), fh),
                   t.header_text, cell.title);
            if (cell.sorted) {
                const float s = std::max(4.0f, std::floor(fh * 0.3f));
                const float ax = r.x + r.w - 10;
                const float ay = r.y + r.h / 2;
                if (cell.ascending) {
                    c.fill_triangle(nk_vec2(ax - s, ay + s / 2), nk_vec2(ax + s, ay + s / 2), nk_vec2(ax, ay - s / 2),
                                    t.header_text);
                } else {
                    c.fill_triangle(nk_vec2(ax - s, ay - s / 2), nk_vec2(ax + s, ay - s / 2), nk_vec2(ax, ay + s / 2),
                                    t.header_text);
                }
            }
            c.line(nk_vec2(r.x + r.w - 1, r.y + 3), nk_vec2(r.x + r.w - 1, r.y + r.h - 3), t.divider);
        }
    }

    icon_view_metrics widget_painter::icon_metrics(const resolved_theme&, const struct nk_user_font* font) const {
        return {.font = font, .title_pad_x = 3, .title_pad_y = 0};
    }

    std::vector<std::string> widget_painter::icon_title_lines(std::string_view title, float width, bool wrap,
                                                              const struct nk_user_font* font) const {
        const auto measure = [&](std::string_view s) { return text_width(font, s); };
        std::vector<std::string> out;
        if (!wrap) {
            out.emplace_back(title);
            return out;
        }
        std::string line;
        std::size_t at = 0;
        while (at < title.size()) {
            const std::size_t space = title.find(' ', at);
            const std::string_view word = title.substr(at, space == std::string_view::npos ? std::string_view::npos
                                                                                         : space - at);
            const std::string tried = line.empty() ? std::string(word) : line + " " + std::string(word);
            if (!line.empty() && measure(tried) > width) {
                out.push_back(line);
                line = std::string(word);
            } else {
                line = tried;
            }
            if (space == std::string_view::npos) {
                break;
            }
            at = space + 1;
        }
        if (!line.empty() || out.empty()) {
            out.push_back(line);
        }
        return out;
    }

    void widget_painter::icon_item(const nkx::canvas& c, const icon_item_view& v, const resolved_theme& t) const {
        // The default: the icon, its overlay; the title, in the selection colors when selected in an active view
        if (v.image != nullptr) {
            c.image(v.icon, *v.image);
        }
        if (v.overlay != nullptr) {
            c.image(v.icon, *v.overlay);
        }
        const bool lit = v.selected && v.active;
        if (lit) {
            c.fill_rect(v.title, t.selection);
        }
        if (v.font != nullptr) {
            const float fh = v.font->height;
            float y = v.title.y;
            for (const std::string& line : v.lines) {
                const float w = text_width(v.font, line);
                c.text({.font = v.font}, nk_rect(std::floor(v.center_x - w / 2), y, w + 1, fh),
                       lit ? t.selection_text : v.text.value_or(t.list_text), line);
                y += fh;
            }
        }
        if (v.focused) {
            focus_ring(c, v.title, t);
        }
    }

    void widget_painter::list_row(const nkx::canvas& c, const list_row_view& v, const resolved_theme& t) const {
        const float fh = v.font != nullptr ? v.font->height : 0;
        if (v.selected) {
            c.fill_rect(v.bounds, t.selection);
        }
        for (std::size_t i = 0; i < v.cells.size() && i < v.texts.size(); ++i) {
            struct nk_rect r = v.cells[i];
            if (i == 0 && v.icon != nullptr) {
                const float s = std::max(0.0f, r.h - 2);
                c.image(nk_rect(r.x + 2, r.y + 1, s, s), *v.icon);
                r.x += s + 4;
                r.w = std::max(0.0f, r.w - s - 4);
            }
            if (!v.texts[i].empty()) {
                c.text({.font = v.font}, nk_rect(r.x + 2, r.y + std::floor((r.h - fh) / 2), std::max(0.0f, r.w - 4), fh),
                       v.selected ? t.selection_text : t.list_text, v.texts[i]);
            }
        }
        if (v.focused) {
            focus_ring(c, v.bounds, t);
        }
    }

    void widget_painter::status_bar(const nkx::canvas& c, const status_bar_view& v, const resolved_theme& t) const {
        const struct nk_rect bar = v.bounds;
        const std::span<const status_view> sections = v.sections;
        const struct nk_user_font* font = v.font;
        const float fh = font != nullptr ? font->height : 0;
        c.line(nk_vec2(bar.x, bar.y), nk_vec2(bar.x + bar.w, bar.y), t.divider);
        for (std::size_t i = 0; i < sections.size(); ++i) {
            const struct nk_rect r = sections[i].bounds;
            c.text({.font = font}, nk_rect(r.x + 4, r.y + std::floor((r.h - fh) / 2) + 1, std::max(0.0f, r.w - 8), fh),
                   t.list_text, sections[i].text);
            if (i + 1 < sections.size()) {
                c.line(nk_vec2(r.x + r.w + 1, r.y + 3), nk_vec2(r.x + r.w + 1, r.y + r.h - 2), t.divider);
            }
        }
    }

    void widget_painter::focus_ring(const nkx::canvas& c, struct nk_rect r, const resolved_theme& t) const {
        c.stroke_rect(r, t.focus_ring, {.thickness = 1, .rounding = 0});
    }

    const widget_painter& default_widget_painter() {
        static const widget_painter painter;
        return painter;
    }

}
