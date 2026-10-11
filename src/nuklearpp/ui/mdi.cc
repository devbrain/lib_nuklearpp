/**
 * @file mdi.cc
 * @brief Child windows in an MDI area: the area, its order and timing, the children's frames, input isolation and
 * capture
 */

#include <nuklearpp/ui/mdi.hh>

#include <nuklearpp/canvas.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/menu.hh>

#include "internals.hh"
#include "common.hh"
#include "identity.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_frame.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <atomic>
#include <climits>
#include <string>

namespace nkx::ui {
    namespace {
        [[nodiscard]] bool contains(const std::vector<id>& ids, id x) noexcept {
            return std::ranges::find(ids, x) != ids.end();
        }

        /// A child's identity scope: its area's identity (its window's and the scopes it was built in) and its own
        [[nodiscard]] std::uint64_t child_identity(std::uint64_t area_key, id child) noexcept {
            return identity::mix(area_key, child.value);
        }

        /// An identity folded to Nuklear's hash width (never 0: 0 is "none")
        [[nodiscard]] nk_hash fold(std::uint64_t v) noexcept {
            const auto h = static_cast<nk_hash>(v ^ (v >> 32));
            return h != 0 ? h : 1;
        }

        [[nodiscard]] std::string hex_name(std::string_view prefix, nk_hash h) {
            std::string out(prefix);
            out.append(8, '0');
            for (std::size_t i = out.size(); i > out.size() - 8; --i) {
                out[i - 1] = "0123456789abcdef"[h & 0xF];
                h >>= 4;
            }
            return out;
        }

        [[nodiscard]] struct nk_rect intersect(const struct nk_rect& a, const struct nk_rect& b) noexcept {
            return nkx::rect(a).intersection(b);
        }

        /// The order the application's activations came in, across every state (and every context: atomic)
        std::atomic<std::uint64_t> g_activations{0};

        /// Nuklear's raw text field or property left active by child `old` of window `w` lets go (they share one
        /// Nuklear window): the field by its number; a property's can't be told apart, so any active one, as Nuklear
        /// ends one itself (a drag lets the mouse grab go)
        void end_raw_editors(nk_context* ctx, window_tracker& tr, struct nk_window* w, nk_hash old) {
            // (Nuklear's property states, of its implementation part: default, edit, drag)
            constexpr int property_default = 0, property_drag = 2;
            if (old == 0) {
                return;
            }
            if (w->edit.active && (w->edit.name & 0xFFFFF000u) == tr.numbering_base(w->name, old)) {
                w->edit.active = nk_false;
            }
            if (w->property.active) {
                if (w->property.state == property_drag) {
                    ctx->input.mouse.grab = nk_false;
                    ctx->input.mouse.grabbed = nk_false;
                    ctx->input.mouse.ungrab = nk_true;
                }
                w->property.state = property_default;
                w->property.select_start = 0;
                w->property.select_end = 0;
                w->property.active = 0;
            }
        }

        constexpr struct nk_vec2 away{-1.0e6f, -1.0e6f};
    }

    void hand_keyboard(context& ui, nk_hash parent, nk_hash child) {
        window_tracker& tr = internal::windows(ui);
        const nk_hash old = tr.active_child(parent);
        tr.set_active_child(parent, child);
        if (old == 0 || old == child) {
            return;
        }
        for (struct nk_window* w = ui.native()->begin; w != nullptr; w = w->next) {
            if (w->name == parent) {
                end_raw_editors(ui.native(), tr, w, old);
                return;
            }
        }
    }

    // ------------------------------------------------------------------------------------------------- the state

    mdi_state::entry* mdi_state::find_entry(id child) noexcept {
        for (entry& e : m_children) {
            if (e.key == child) {
                return &e;
            }
        }
        return nullptr;
    }

    window_state& mdi_state::window(id child) {
        DEBUG_ENFORCE(!child.empty() && "nkx::ui::mdi_state: a child's identity is a key or a name");
        if (entry* e = find_entry(child)) {
            return e->window;
        }
        DEBUG_ENFORCE(false && "nkx::ui::mdi_state::window: no such child (open, insert or build it first)");
        return make(child);
    }

    window_state& mdi_state::make(id child) {
        if (entry* e = find_entry(child)) {
            return e->window;
        }
        const bool known = m_size.w > 0 && m_size.h > 0;
        const nkx::rect cascaded = known ? next_cascade() : nkx::rect{}; // (before it counts itself)
        window_state& w = m_children.emplace_back(entry{child, {}, {}, {}}).window;
        if (known) {
            w.bounds = cascaded; // (without a state, in a known area: the next cascade position)
        }
        return w;
    }


    const window_state* mdi_state::find(id child) const noexcept {
        for (const entry& e : m_children) {
            if (e.key == child) {
                return &e.window;
            }
        }
        return nullptr;
    }

    std::string_view mdi_state::title(id child) const noexcept {
        for (const entry& e : m_children) {
            if (e.key == child) {
                return e.title;
            }
        }
        return {};
    }

    nkx::rect mdi_state::system_box(id child) const noexcept {
        for (const entry& e : m_children) {
            if (e.key == child) {
                return e.system_box;
            }
        }
        return {};
    }

    id mdi_state::maximized() const noexcept {
        for (auto it = m_order.rbegin(); it != m_order.rend(); ++it) {
            const window_state* w = find(*it);
            if (w != nullptr && w->show == show_state::maximized) {
                return *it;
            }
        }
        return {};
    }

    const mdi_state::placed* mdi_state::last(id child) const noexcept {
        for (const placed& p : m_last) {
            if (p.key == child) {
                return &p;
            }
        }
        return nullptr;
    }

    bool mdi_state::in_order(id child) const noexcept {
        return contains(m_order, child);
    }

    namespace {
        /// A child in this state is in its area (an icon and a caption are; minimized to `hide` or `report`, it isn't)
        [[nodiscard]] bool visible(const window_state& w, on_minimize minimize) noexcept {
            return w.show != show_state::hidden &&
                   (w.show != show_state::minimized || minimize == on_minimize::collapse || minimize == on_minimize::icon);
        }
    }

    namespace {
        /// A child that is an icon in its area (minimized under on_minimize::icon)
        [[nodiscard]] bool iconic(const window_state& w, on_minimize minimize) noexcept {
            return w.show == show_state::minimized && minimize == on_minimize::icon;
        }
    }

    bool mdi_state::shown(id child) const noexcept {
        const auto e = std::ranges::find(m_children, child, &entry::key);
        return e == m_children.end() || visible(e->window, e->minimize); // (one without a state yet is, when built)
    }

    void mdi_state::insert(id child, const window_state& state, on_minimize minimize) {
        DEBUG_ENFORCE(!child.empty() && "nkx::ui::mdi_state: a child's identity is a key or a name");
        DEBUG_ENFORCE(!m_building && "nkx::ui::mdi_state::insert: between frames, as a layout loads");
        if (child.empty() || m_building) {
            return; // (the order stays as it is while the area is built)
        }
        (void)make(child);
        entry& e = *find_entry(child);
        e.window = state;
        e.minimize = minimize;
        e.closed = false;
        e.shown_as = state.show; // (no show_changed for it)
        m_inserted = true;
        std::erase(m_order, child);
        m_order.push_back(child);
        // (a shown maximized child stays the active one: the area keeps it so, settle())
        const window_state* active = m_active.empty() ? nullptr : find(m_active);
        const bool maximized_active = active != nullptr && active->show == show_state::maximized;
        // (one not shown isn't made active: the area's settling then finds no maximization to move from it)
        if (visible(state, e.minimize) && (!maximized_active || state.show == show_state::maximized)) {
            m_active = child; // (directly: no maximization moved, no activation event)
            m_reported = child;
        } else if (maximized_active) {
            const id up = m_active; // (it stays on top: the one inserted goes under it)
            std::erase(m_order, up);
            m_order.push_back(up);
        }
    }

    void mdi_state::open(id child) { request(command::open, child); }
    void mdi_state::close(id child) { request(command::close, child); }
    void mdi_state::forget(id child) { request(command::forget, child); }
    void mdi_state::activate(id child) { request(command::activate, child); }
    void mdi_state::next() { request(command::next); }
    void mdi_state::previous() { request(command::previous); }
    void mdi_state::cascade() { request(command::cascade); }
    void mdi_state::arrange_icons() { request(command::arrange); }
    void mdi_state::minimize(id child) { request(command::minimize, child); }
    void mdi_state::maximize(id child) { request(command::maximize, child); }
    void mdi_state::restore(id child) { request(command::restore, child); }

    void mdi_state::sync(std::span<const id> children) {
        if (m_building) {
            // (applied when the area ends, after the commands before it, against the state they leave)
            m_pending.push_back({.c = command::sync, .children = std::vector<id>(children.begin(), children.end())});
            return;
        }
        reconcile(children);
    }

    void mdi_state::reconcile(std::span<const id> children) {
        for (const id c : children) {
            if (find_entry(c) == nullptr) {
                execute(command::open, c);
            }
        }
        std::vector<id> gone;
        for (const entry& e : m_children) {
            if (std::ranges::find(children, e.key) == children.end()) {
                gone.push_back(e.key);
            }
        }
        for (const id c : gone) {
            execute(command::forget, c);
        }
    }

    void mdi_state::tile(tile_mode mode) {
        request(mode == tile_mode::rows ? command::tile_rows
                : mode == tile_mode::columns ? command::tile_columns
                                              : command::tile_grid);
    }

    void mdi_state::request(command c, id child) {
        const bool lays_out = c == command::cascade || c == command::tile_grid || c == command::tile_rows ||
                              c == command::tile_columns || c == command::arrange;
        if (m_building || lays_out) {
            m_pending.push_back({.c = c, .child = child}); // (the layout ones need the area's size: when it next ends)
            return;
        }
        execute(c, child);
    }

    void mdi_state::execute(command c, id child) {
        const id before = m_active;
        const window_state* b = find(before);
        const bool before_maximized = b != nullptr && b->show == show_state::maximized;
        const bool applied = apply(c, child);
        settle(before, before_maximized);
        if (applied && (c == command::open || c == command::first_built || c == command::activate ||
                        c == command::next || c == command::previous || c == command::maximize ||
                        c == command::restore)) {
            // An activation that took: the keyboard follows it (between frames: at the next frame's start; queued
            // in the area: when it ends), in the order they came, across states
            m_activation = g_activations.fetch_add(1, std::memory_order_relaxed) + 1;
        }
    }

    nkx::rect mdi_state::next_cascade() const {
        // Three quarters of the area, a frame's top inset down and right for each child shown normal, from the top
        // left again where it would leave the area (as an MDI child created at CW_USEDEFAULT)
        const float w = std::floor(m_size.w * 3 / 4), h = std::floor(m_size.h * 3 / 4);
        // (the order's, and those first built this frame: they join the order when the area ends)
        const int n = static_cast<int>(std::ranges::count_if(m_children, [&](const entry& e) {
            return e.window.show == show_state::normal && (in_order(e.key) || contains(m_built, e.key));
        }));
        const int fit = m_step > 0 ? 1 + static_cast<int>(std::min(m_size.w - w, m_size.h - h) / m_step) : 1;
        const float at = static_cast<float>(n % std::max(1, fit)) * m_step;
        return {at, at, w, h};
    }

    nkx::point mdi_state::slot(int n) const {
        const auto cw = static_cast<int>(m_icons.cell.w), ch = static_cast<int>(m_icons.cell.h);
        const int columns = std::max(1, static_cast<int>(m_size.w) / std::max(1, cw));
        return nkx::point((n % columns) * cw + (cw - static_cast<int>(m_icons.icon.w)) / 2,
                          static_cast<int>(m_size.h) - ch * (1 + n / columns));
    }

    bool mdi_state::icon_taken(id child, nkx::point at) const {
        return std::ranges::any_of(m_children, [&](const entry& e) {
            return e.key != child && in_order(e.key) && iconic(e.window, e.minimize) && e.window.icon_at &&
                   e.window.icon_at->x == at.x && e.window.icon_at->y == at.y;
        });
    }

    nkx::point mdi_state::free_slot(id child) const {
        for (int n = 0;; ++n) {
            const nkx::point at = slot(n);
            if (!icon_taken(child, at)) {
                return at;
            }
        }
    }

    bool mdi_state::apply(command c, id child) {
        // The shown children that aren't icons, back to front (the layout commands)
        const auto laid_out = [&] {
            std::vector<window_state*> out;
            for (const id k : m_order) {
                window_state& w = window(k);
                if (w.show != show_state::hidden && w.show != show_state::minimized) {
                    out.push_back(&w);
                }
            }
            return out;
        };
        const float aw = m_size.w, ah = m_size.h;
        switch (c) {
            case command::sync: return false; // (reconcile: its own list, not one command)
            case command::minimize:
                if (!in_order(child)) {
                    return false;
                }
                // (an icon or a caption stays the active one; minimized out of sight, settle passes that on)
                window(child).show = show_state::minimized;
                return true;
            case command::maximize:
            case command::restore:
                if (!in_order(child)) {
                    return false;
                }
                // (a child maximized before is restored by settle: maximization moves to the active one)
                if (c == command::maximize) {
                    window(child).show = show_state::maximized;
                } else {
                    nkx::ui::restore(window(child));
                }
                std::erase(m_order, child);
                m_order.push_back(child);
                m_active = child;
                return true;
            case command::open:
            case command::first_built:
            case command::activate:
                if (child.empty() || (c == command::activate && !in_order(child))) {
                    return false;
                }
                if (c == command::open || c == command::first_built) {
                    (void)make(child);
                    entry& e = *find_entry(child);
                    e.closed = false;
                    if (c == command::open && !visible(e.window, e.minimize)) {
                        nkx::ui::restore(e.window); // (opened: seen, hidden or minimized out of sight)
                    }
                }
                std::erase(m_order, child);
                m_order.push_back(child);
                m_active = child;
                return true;
            case command::close:
            case command::forget:
                if (child.empty()) {
                    return false;
                }
                std::erase(m_order, child);
                if (c == command::forget) {
                    std::erase_if(m_children, [&](const entry& e) { return e.key == child; });
                } else if (entry* e = find_entry(child)) {
                    e->closed = true;
                }
                if (m_active == child) {
                    m_active = {}; // the next one down (settle)
                }
                return true;
            case command::next: {
                // The active one to the back, the one under it up
                if (m_active.empty() || std::ranges::count_if(m_order, [&](id k) { return shown(k); }) < 2) {
                    return false;
                }
                const id was = m_active;
                std::erase(m_order, was);
                m_order.insert(m_order.begin(), was);
                m_active = {}; // (settle: the topmost shown one)
                return true;
            }
            case command::previous: {
                const auto bottom = std::ranges::find_if(m_order, [&](id k) { return shown(k); });
                if (bottom == m_order.end() || *bottom == m_active) {
                    return false;
                }
                const id up = *bottom;
                m_order.erase(bottom);
                m_order.push_back(up);
                m_active = up;
                return true;
            }
            case command::cascade: {
                int n = 0;
                for (window_state* w : laid_out()) {
                    w->show = show_state::normal;
                    const float at = static_cast<float>(n++) * m_step;
                    w->bounds = nkx::rect(at, at, std::floor(aw * 3 / 4), std::floor(ah * 3 / 4));
                }
                return true;
            }
            case command::tile_grid:
            case command::tile_rows:
            case command::tile_columns: {
                const std::vector<window_state*> shown_ones = laid_out();
                const int n = static_cast<int>(shown_ones.size());
                if (n == 0) {
                    return false;
                }
                int columns = c == command::tile_rows ? 1 : c == command::tile_columns ? n : 1;
                if (c == command::tile_grid) {
                    while (columns * columns < n) {
                        ++columns;
                    }
                }
                const int rows = (n + columns - 1) / columns;
                // (in whole pixels, as Windows' MDI does: each cell the area's size divided, the remainder unused)
                const auto iw = static_cast<int>(aw), ih = static_cast<int>(ah);
                for (int i = 0; i < n; ++i) {
                    // The active one (on top) first
                    window_state& w = *shown_ones[static_cast<std::size_t>(n - 1 - i)];
                    const int col = i % columns, row = i / columns;
                    w.show = show_state::normal;
                    w.bounds = nkx::rect(col * iw / columns, row * ih / rows, iw / columns, ih / rows);
                }
                return true;
            }
            case command::arrange: {
                for (const id k : m_order) {
                    window(k).icon_at.reset();
                }
                for (const id k : m_order) {
                    const entry& e = *find_entry(k);
                    if (iconic(e.window, e.minimize)) {
                        window(k).icon_at = free_slot(k); // (one out of sight takes no slot)
                    }
                }
                return true;
            }
        }
        return false;
    }

    void mdi_state::settle(id before, bool before_maximized) {
        // The active child is a shown one in the order: else the topmost such
        if (m_active.empty() || !in_order(m_active) || !shown(m_active)) {
            m_active = {};
            for (auto it = m_order.rbegin(); it != m_order.rend() && m_active.empty(); ++it) {
                if (shown(*it)) {
                    m_active = *it;
                }
            }
        }
        // Maximization moves to it from the child active before, if that one was (and is, or is gone)
        if (before_maximized && m_active != before && !m_active.empty()) {
            entry* b = find_entry(before);
            const bool gone = b == nullptr || !in_order(before);
            if (gone || b->window.show == show_state::maximized) {
                if (!gone) {
                    b->window.show = show_state::normal;
                }
                window(m_active).show = show_state::maximized;
            }
        }
        // A maximized child is the active one, on top (one read from a saved layout under its siblings comes up)
        if (const id max = maximized(); !max.empty() && max != m_active) {
            std::erase(m_order, max);
            m_order.push_back(max);
            m_active = max;
        }
    }

    menubar_options mdi_menubar(const mdi_state& state, menubar_options options) {
        options.indent += state.m_bar_indent;
        return options;
    }

    void mdi_window_list(context& ui, mdi_state& state) {
        // (in the order made: the entries' list keeps it; those closed or forgotten are out of the order)
        std::vector<const mdi_state::entry*> listed;
        for (const mdi_state::entry& e : state.m_children) {
            if (state.in_order(e.key) && listed.size() < 9) {
                listed.push_back(&e);
            }
        }
        if (listed.empty()) {
            return;
        }
        menu_separator(ui);
        for (std::size_t i = 0; i < listed.size(); ++i) {
            const mdi_state::entry& e = *listed[i];
            const std::string text = "&" + std::to_string(i + 1) + " " + escape_mnemonics(e.title);
            if (menu_item(ui, text, {.disabled = false, .checked = e.key == state.m_active, .radio = false})) {
                const bool down = e.window.show == show_state::minimized || e.window.show == show_state::hidden;
                if (down) {
                    state.restore(e.key);
                } else {
                    state.activate(e.key);
                }
            }
        }
    }

    std::string mdi_title(const mdi_state& state, std::string_view title) {
        const id max = state.maximized();
        if (max.empty()) {
            return std::string(title);
        }
        return std::string(title) + " - [" + std::string(state.title(max)) + "]";
    }

    child_scope::child_scope(context& ui, mdi_state& state, id child)
        : m_ui(ui),
          m_outer(internal::building(ui).child_window),
          m_outer_state(internal::building(ui).scoped_state),
          m_outer_scoped_child(internal::building(ui).scoped_child) {
        DEBUG_ENFORCE(state.m_area_key != 0 && "nkx::ui::child_scope: after the child's area was built");
        internal::building(ui).child_window = fold(identity::mix(state.m_area_key, child.value));
        ui.push_whole_id_scope(child_identity(state.m_area_key, child));
        m_scoped = true;
        internal::building(ui).scoped_state = &state;
        internal::building(ui).scoped_child = child.value;
    }

    child_scope::~child_scope() {
        if (m_scoped) {
            m_ui.pop_id_scope();
        }
        internal::building(m_ui).scoped_state = m_outer_state;
        internal::building(m_ui).scoped_child = m_outer_scoped_child;
        internal::building(m_ui).child_window = m_outer;
    }

    void begin_keyboard_child(context& ui, const mdi_state& state, id child, bool size); // (mdi_state's friend)

    void begin_keyboard_move(context& ui, const mdi_state& state, id child) {
        begin_keyboard_child(ui, state, child, false);
    }

    void begin_keyboard_size(context& ui, const mdi_state& state, id child) {
        begin_keyboard_child(ui, state, child, true);
    }

    void begin_keyboard_child(context& ui, const mdi_state& state, id child, bool size) {
        window_tracker& tr = internal::windows(ui);
        const nk_hash key = fold(identity::mix(state.m_area_key, child.value));
        const window_tracker::record* r = tr.find_child(key);
        const window_state* w = state.find(child);
        // (where its system menu grays Move or Size: system_command_enabled)
        const bool can = size ? w != nullptr && w->show == show_state::normal && r != nullptr && r->sizable
                              : w != nullptr && w->show != show_state::maximized && r != nullptr && r->movable;
        if (!can) {
            return;
        }
        const struct nk_vec2 p = ui.native()->input.mouse.pos;
        tr.dragging() = {.kind = size ? window_tracker::drag_kind::keyboard_size : window_tracker::drag_kind::keyboard_move,
                         .window = key, .start = w->bounds, .press = p, .current = w->bounds, .origin = state.m_origin,
                         .clip = nkx::rect(state.m_clip), .outline = r->outline, .last_mouse = p};
    }

    int raw_seed(const context& ui, int seed) {
        const nk_hash child = internal::building(ui).child_window;
        if (child == 0) {
            return seed;
        }
        return static_cast<int>(fold(identity::mix(child, static_cast<std::uint64_t>(seed))) & 0x7FFFFFFFu);
    }

    std::string raw_name(const context& ui, std::string_view name) {
        const nk_hash child = internal::building(ui).child_window;
        return child == 0 ? std::string(name) : hex_name("##nkx.raw.", child) + "." + std::string(name);
    }

    mdi_state& mdi_state_of(context& ui, id name) {
        return identity::kept_state<mdi_state>(ui, "mdi", name);
    }

    // ------------------------------------------------------------------------------------------- the toolkit's link

    namespace detail {
        mdi_link_holder::~mdi_link_holder() {
            drop();
        }

        void mdi_link_holder::drop() noexcept {
            if (link) {
                link->state = nullptr;
                link.reset();
            }
        }

        mdi_link_holder& mdi_link_holder::operator=(const mdi_link_holder& other) noexcept {
            if (this != &other) {
                drop(); // (a copied-into state links again when it is built)
            }
            return *this;
        }

        mdi_link_holder::mdi_link_holder(mdi_link_holder&& other) noexcept {
            other.drop();
        }

        mdi_link_holder& mdi_link_holder::operator=(mdi_link_holder&& other) noexcept {
            if (this != &other) {
                drop();
                other.drop();
            }
            return *this;
        }
    }

    void sync_mdi_activations(context& ui) {
        window_tracker& tr = internal::windows(ui);
        auto& links = tr.mdi_links();
        std::erase_if(links, [](const auto& l) { return l->state == nullptr; });
        // In the order the application activated them: the last one has the keyboard
        std::vector<mdi_state*> pending;
        for (const auto& l : links) {
            mdi_state& st = *l->state;
            if ((st.m_active != st.m_synced || st.m_activation > st.m_synced_activation) && st.m_parent != 0 &&
                st.m_area_key != 0) {
                pending.push_back(&st);
            }
        }
        std::ranges::sort(pending, {}, [](const mdi_state* s) { return s->m_activation; });
        for (mdi_state* p : pending) {
            mdi_state& st = *p;
            // An explicit activation: the keyboard goes there, whichever area of the window had it (navigate, next,
            // parks the focus left in the child before and gives the new one its own)
            const nk_hash child = st.m_active.empty() ? 0 : fold(identity::mix(st.m_area_key, st.m_active.value));
            st.m_synced = st.m_active;
            st.m_synced_activation = st.m_activation;
            tr.own_keys(st.m_parent, false); // (from the window's own controls too)
            hand_keyboard(ui, st.m_parent, child);
        }
    }

    // -------------------------------------------------------------------------------------------------- the area

    mdi_area::mdi_area(context& ui, id name, mdi_state& state, const mdi_options& options)
        : m_ui(ui) {
        begin(name, state, options);
    }

    mdi_area::mdi_area(context& ui, id name, const mdi_options& options)
        : m_ui(ui) {
        begin(name, mdi_state_of(ui, name), options);
    }

    void mdi_area::begin(id name, mdi_state& state, const mdi_options& options) {
        nk_context* ctx = m_ui.native();
        DEBUG_ENFORCE(ctx->current != nullptr && ctx->current->layout != nullptr &&
                      "nkx_ui_mdi belongs in a window's body");
        if (ctx->current == nullptr || ctx->current->layout == nullptr) {
            return;
        }
        DEBUG_ENFORCE(internal::building(m_ui).child_window == 0 && internal::building(m_ui).mdi == nullptr &&
                      "nkx_ui_mdi: no area in another area");
        DEBUG_ENFORCE(!state.m_building && "nkx_ui_mdi: one state for two areas");
        m_state = &state;
        m_options = options;
        // The window's frame row, unless the application gives its own bar
        if (const building_scopes& b = internal::building(m_ui); !m_options.menu_bar && b.frame_menu_bar) {
            m_options.menu_bar = b.frame_menu_bar;
            if (m_options.menu_group.empty()) {
                m_options.menu_group = b.frame_menu_group;
            }
        }
        // (the toolkit finds the state at the next frame's start: sync_mdi_activations)
        if (!state.m_link.link) {
            state.m_link.link = std::make_shared<detail::mdi_link>();
        }
        state.m_link.link->state = &state;
        internal::windows(m_ui).link_mdi(state.m_link.link);
        const struct nk_window* root = building_window(ctx);
        m_key = identity::mix(root->name, m_ui.scoped(identity::kept("mdi", name)));

        // The area: a free-placing row (the children are pushed into it at their bounds), the window's visible part
        // narrowed to it while they are built
        DEBUG_ENFORCE(!(options.bounds && options.height != 0) && "nkx_ui_mdi: either a height or bounds");
        const float h = std::max(0.0f, options.bounds ? 0.0f
                                       : options.height > 0 ? options.height
                                                            : nkx::remaining_height(m_ui));
        nk_layout_space_begin(ctx, NK_STATIC, h, INT_MAX);
        m_begun = true;
        struct nk_panel* panel = ctx->current->layout;
        m_outer_max_x = panel->max_x;
        const struct nk_rect origin = nk_layout_space_rect_to_screen(ctx, nk_rect(0, 0, 0, 0));
        m_row = nk_vec2(origin.x, origin.y);
        m_bounds = nk_rect(origin.x, origin.y, panel->bounds.w, h);
        if (options.bounds) {
            m_bounds = *options.bounds;
        }
        m_outer_clip = panel->clip;
        m_clip = intersect(m_bounds, panel->clip);
        panel->clip = m_clip;
        nk_push_scissor(&ctx->current->buffer, m_clip);
        if (options.background) {
            nk_fill_rect(&ctx->current->buffer, m_clip, 0, *options.background);
        }
        m_outer = internal::building(m_ui).mdi;
        internal::building(m_ui).mdi = this;
        state.m_building = true;
        state.m_built.clear();
        state.m_now.clear();
        state.m_bar_indent_now = 0;
        state.m_area_key = m_key;
        state.m_parent = root->name;
        state.m_origin = nk_vec2(m_bounds.x, m_bounds.y);
        state.m_clip = m_clip;
        m_last_index = -1;
        m_shown = true;

        // The area as the layout commands see it: its size, a child frame's top inset (cascade's step), the icons
        const window_painter& painter = m_ui.current_window_painter();
        const resolved_theme theme = m_ui.current_theme();
        state.m_size = nkx::size(m_bounds.w, m_bounds.h);
        state.m_icons = painter.icon_slots(theme);
        {
            frame_view v{};
            v.bounds = nk_rect(0, 0, 400, 300);
            v.kind = frame_kind::child;
            v.buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
            v.system_box = true;
            v.sizable = true;
            v.font = ctx->style.font;
            state.m_step = painter.lay_out(v, theme).client.y;
        }
        m_before = state.m_active;
        const window_state* before = state.find(m_before);
        m_before_maximized = before != nullptr && before->show == show_state::maximized;

        // The MDI keys, when the window has the keyboard: this area's active child (with two areas in the window,
        // the other one's keys are its own), or the window itself when no child has it
        const nk_hash scope = internal::keyboard_of(m_ui).scope(m_ui);
        const window_tracker::record* scope_child = internal::windows(m_ui).find_child(scope);
        const bool mine = scope_child != nullptr ? scope_child->owner == fold(m_key) && scope_child->parent == root->name
                                                 : scope == root->name;
        if (mine && !any_menu_open(m_ui) && !internal::keyboard_of(m_ui).held(scope)) {
            if (take_key(m_ui, "Ctrl+F6") || (options.ctrl_tab && take_key(m_ui, "Ctrl+Tab"))) {
                state.next();
            } else if (take_key(m_ui, "Shift+Ctrl+F6") || (options.ctrl_tab && take_key(m_ui, "Shift+Ctrl+Tab"))) {
                state.previous();
            }
        }

        // The mouse: the child a press is in (it becomes active when the area ends), and the capture
        const struct nk_mouse& m = ctx->input.mouse;
        const struct nk_vec2 p = m.pos;
        const struct nk_vec2 local = nk_vec2(p.x - m_bounds.x, p.y - m_bounds.y);
        const struct nk_window* own_popup = open_popup_of(root);
        // (the window gets the press: nothing above it there, its own open popup neither, no modal over it)
        const bool to_window = window_at(ctx, p) == root && !(own_popup != nullptr && inside(own_popup->bounds, p)) &&
                               !under_modal(m_ui, root) && (root->flags & NK_WINDOW_NO_INPUT) == 0;
        id at{};
        if (to_window) {
            // (a maximized child's controls in the menu bar are its, outside the area)
            for (auto it = state.m_order.rbegin(); it != state.m_order.rend() && at.empty(); ++it) {
                const mdi_state::placed* pl = state.last(*it);
                if (pl != nullptr && ((inside(m_clip, p) && inside(pl->bounds, local)) ||
                                      std::ranges::any_of(pl->bar, [&](const auto& r) { return inside(r, local); }))) {
                    at = *it;
                }
            }
        }
        const struct nk_mouse_button& left = m.buttons[NK_BUTTON_LEFT];
        const struct nk_mouse_button& right = m.buttons[NK_BUTTON_RIGHT];
        const bool press = (left.clicked != 0 && left.down) || (right.clicked != 0 && right.down);
        state.m_pressed = press && !internal::windows(m_ui).press_eaten() ? at : id{};
        if (const nk_hash taken = internal::windows(m_ui).pressed_child(root->name); taken != 0 && state.m_pressed.empty()) {
            // A press a menu title of a child took (its system box): the child is pressed all the same
            for (const id c : state.m_order) {
                if (key_of(c) == taken) {
                    state.m_pressed = c;
                }
            }
        }
        // A left press held in the window keeps the mouse for the child it began in (none: on the area's background
        // or elsewhere in the window) until the release, that frame included (a press and its release in one frame
        // capture nothing), as the window tracker's capture does; a modal ends it
        if (left.down == 0) {
            if (!(state.m_capture_held && left.clicked == 1)) {
                state.m_captured = false;
            }
        } else if (left.clicked != 0) {
            state.m_captured = to_window && !internal::windows(m_ui).press_eaten();
            state.m_capture = at;
        }
        state.m_capture_held = left.down != 0;
        if (under_modal(m_ui, root)) {
            state.m_captured = false;
        }
    }

    nk_hash mdi_area::key_of(id child) const noexcept {
        return fold(identity::mix(m_key, child.value));
    }

    void activate_building_child(context& ui, nk_hash child) {
        mdi_area* area = internal::building(ui).mdi;
        const building_scopes& b = internal::building(ui);
        if (b.scoped_state != nullptr && b.child_window == child) { // (a child_scope is after the area: no body in it)
            b.scoped_state->activate(id{b.scoped_child}); // in a child_scope
        } else if (area != nullptr && b.child_window == child && !area->m_child.empty()) {
            area->m_state->activate(area->m_child);
        }
    }

    mdi_area::~mdi_area() {
        if (!m_begun) {
            return;
        }
        nk_context* ctx = m_ui.native();
        struct nk_panel* panel = ctx->current->layout;
        panel->clip = m_outer_clip;
        panel->max_x = m_outer_max_x;
        nk_push_scissor(&ctx->current->buffer, m_outer_clip);
        nk_layout_space_end(ctx);
        internal::building(m_ui).mdi = m_outer;

        // What changed the order is applied now, to show from the next frame: the children not built leave
        // it, a press activates its child (the one the user saw there), those first built come on top (the last one
        // active), then the commands
        mdi_state& st = *m_state;
        st.m_building = false;
        std::vector<id> fresh;
        for (const id c : st.m_built) {
            if (!st.in_order(c)) {
                fresh.push_back(c);
            }
        }
        // (each step settled before the next: two maximize commands leave one maximized child, two next() go two on)
        std::erase_if(st.m_order, [&](id c) { return !contains(st.m_built, c); });
        st.settle(m_before, m_before_maximized);
        if (st.m_inserted) {
            // A layout inserted: settled as it loads, no event (what the press and the commands do next has them)
            st.m_inserted = false;
            st.m_reported = st.m_active;
            for (mdi_state::entry& e : st.m_children) {
                e.shown_as = e.window.show;
            }
        }
        if (!st.m_pressed.empty()) {
            st.execute(mdi_state::command::activate, st.m_pressed);
        }
        for (const id c : fresh) {
            st.execute(mdi_state::command::first_built, c); // (its show state is the application's)
        }
        const std::vector<mdi_state::pending_command> pending = std::move(st.m_pending);
        st.m_pending.clear();
        for (const mdi_state::pending_command& p : pending) {
            if (p.c == mdi_state::command::sync) {
                st.reconcile(p.children);
            } else {
                st.execute(p.c, p.child);
            }
        }
        // A child that became an icon in this build (its button, its menu, a key, a command) goes back to its place
        // while no other icon has it, else to the first free slot, as one made an icon between frames does when it is
        // built
        for (mdi_state::entry& e : st.m_children) {
            if (st.in_order(e.key) && iconic(e.window, e.minimize) && e.shown_as != show_state::minimized &&
                (!e.window.icon_at || st.icon_taken(e.key, *e.window.icon_at))) {
                e.window.icon_at = st.free_slot(e.key);
            }
        }
        // (the events last until the area next ends: the child's body sees them in the next frame's build). Its
        // show changed: on its frame, by the area's rules (maximization moved), or by a command
        for (mdi_state::entry& e : st.m_children) {
            e.window.activated = false;
            e.window.show_changed = e.shown_as && *e.shown_as != e.window.show;
            e.shown_as = e.window.show;
        }
        const bool changed = st.m_active != st.m_reported;
        // (a change made in this build: a press, a new child, a command queued; one made between frames was
        // given to the keyboard at the frame's start)
        const bool built_change = st.m_active != st.m_synced;
        if (changed) {
            // It became the active one: its event
            st.m_reported = st.m_active;
            if (!st.m_active.empty()) {
                st.window(st.m_active).activated = true;
            }
        }
        st.m_bar_indent = st.maximized().empty() ? 0 : st.m_bar_indent_now;
        st.m_last.swap(st.m_now);
        st.m_now.clear();
        // The keyboard's window in this one. With two areas in one window, the one whose active child
        // changed or was pressed (the keyboard's is the last one used)
        window_tracker& tr = internal::windows(m_ui);
        const nk_hash parent = building_window(ctx)->name;
        const nk_hash current = tr.active_child(parent);
        const window_tracker::record* cur = current != 0 ? tr.find_child(current) : nullptr;
        const nk_hash active_key = st.m_active.empty() ? 0 : key_of(st.m_active);
        if (st.m_activation > st.m_synced_activation) {
            // An activation of this build (a press, a new child, a command queued): the keyboard's (one made later,
            // in an area built after, is applied after it), from the window's own controls too
            tr.own_keys(parent, false);
            hand_keyboard(m_ui, parent, active_key);
        } else if (built_change || cur == nullptr || cur->owner == fold(m_key)) {
            hand_keyboard(m_ui, parent, active_key);
        }
        st.m_synced = st.m_active; // (the keyboard has it: the next frame's navigate parks the focus left behind)
        st.m_synced_activation = st.m_activation;
    }

    // ------------------------------------------------------------------------------------------------- a child

    child_window::child_window(context& ui, id child, const window_options& options_in)
        : m_ui(ui) {
        nk_context* ctx = ui.native();
        mdi_area* area = internal::building(ui).mdi;
        DEBUG_ENFORCE(area != nullptr && "nkx_ui_child belongs in an nkx_ui_mdi area");
        if (area == nullptr || !area->m_shown) {
            return;
        }
        DEBUG_ENFORCE(internal::building(ui).child_window == 0 &&
                      "nkx_ui_child: no child in a child");
        DEBUG_ENFORCE(!child.empty() && "nkx_ui_child: a child's identity is a key or a name");
        DEBUG_ENFORCE(!options_in.maximize_area && !options_in.on_top && !options_in.menu_bar &&
                      "nkx_ui_child: maximize_area, on_top and menu_bar have no meaning in an area");
        mdi_state& st = *area->m_state;
        DEBUG_ENFORCE(!contains(st.m_built, child) && "nkx_ui_child: a child built twice in one frame");
        if (child.empty() || contains(st.m_built, child)) {
            return;
        }
        if (const mdi_state::entry* closed = st.find_entry(child); closed != nullptr && closed->closed) {
            return; // close()d: nothing until open()
        }
        st.m_built.push_back(child);
        // Built back to front, as the order has them (painting is in build order; covering, in the order's)
        if (const auto at = std::ranges::find(st.m_order, child); at != st.m_order.end()) {
            const std::ptrdiff_t index = at - st.m_order.begin();
            DEBUG_ENFORCE(index > area->m_last_index && "nkx_ui_child: children are built in mdi_state::order()");
            area->m_last_index = index;
        }
        (void)st.make(child);
        mdi_state::entry& e = *st.find_entry(child);
        window_state& state = e.window;
        e.title = options_in.title;
        e.minimize = options_in.minimize;
        state.minimize_requested = state.icon_clicked = false;
        state.menu_command.reset(); // (show_changed is the area's, as `activated`)
        state.closed = false; // (`activated` is the area's: set when it ends)
        if (!visible(state, e.minimize)) {
            // It stays in the order and covers nothing; the tracker knows it, hidden (nothing at a point, nothing snaps
            // to it, no drag of it goes on, the keyboard isn't there), so the keyboard keeps what it remembers of it
            const nk_hash hidden_key = area->key_of(child);
            internal::windows(ui).add({.window = hidden_key, .owner = fold(area->m_key), .parent = building_window(ctx)->name,
                              .bounds = nk_rect(0, 0, 0, 0), .hidden = true});
            // A move or size of it going on is cancelled (a live one goes back to where it started), as a modal
            // cancels one: hidden, it takes no keys and no mouse
            if (window_tracker::drag& d = internal::windows(ui).dragging(); d.window == hidden_key &&
                                                                   d.kind != window_tracker::drag_kind::none) {
                const bool moving = d.kind == window_tracker::drag_kind::move ||
                                    d.kind == window_tracker::drag_kind::keyboard_move;
                if (d.grip == frame_part::system_box && d.kind == window_tracker::drag_kind::move) {
                    state.icon_at = nkx::point(d.start.x, d.start.y); // (an icon's drag moves its place, live)
                } else if (d.kind != window_tracker::drag_kind::button && !d.outline) {
                    if (moving) {
                        state.bounds.x = d.start.x;
                        state.bounds.y = d.start.y;
                    } else {
                        state.bounds = d.start;
                    }
                }
                d = {};
            }
            // Hidden now (laid out last frame), with the keyboard: a raw Nuklear field or property it left active
            // lets go (a property's drag releases the mouse), as it isn't built to see its end
            if (st.last(child) != nullptr && internal::windows(ui).keyboard_child(building_window(ctx)->name) == hidden_key) {
                end_raw_editors(ctx, internal::windows(ui), ctx->current, hidden_key);
            }
            return;
        }
        // An icon from now (it wasn't when the area last ended) goes back to its place while no other icon has it,
        // else to the first free slot, as a desktop icon does; one already an icon stays where it is
        const bool becomes_icon = e.shown_as != show_state::minimized;
        if (state.show == show_state::minimized && options_in.minimize == on_minimize::icon &&
            (!state.icon_at || (becomes_icon && st.icon_taken(child, *state.icon_at)))) {
            state.icon_at = st.free_slot(child); // (shown in the area wherever it is: the frame engine)
        }
        window_options options = options_in;
        if (options.kind == frame_kind::window) {
            options.kind = frame_kind::child;
        }

        const nk_hash key = area->key_of(child);
        area->m_child = child;
        const nk_hash owner = fold(area->m_key);
        m_outer_child = internal::building(ui).child_window;
        internal::building(ui).child_window = key; // the logical window from here
        m_entered = true;
        ui.push_whole_id_scope(child_identity(area->m_key, child));
        m_scoped = true;

        // Input isolation: a child first built this frame takes no input; while a press is held, only the
        // child it began in sees the mouse; else a child sees it where no sibling above covers it
        window_tracker& tr = internal::windows(ui);
        const struct nk_window* root = building_window(ctx);
        const struct nk_vec2 p = ctx->input.mouse.pos;
        const struct nk_vec2 local = nk_vec2(p.x - area->m_bounds.x, p.y - area->m_bounds.y);
        const bool fresh = st.last(child) == nullptr; // (not laid out last frame: new, or shown again)
        const window_tracker::drag& d = tr.dragging();
        // (its own drag of the frame, a keyboard move's too: the mouse moves it, a click ends it)
        const bool own_drag = d.window == key && d.kind != window_tracker::drag_kind::none;
        bool hide = false;
        if (fresh) {
            hide = true;
        } else if (!own_drag && st.m_captured) {
            hide = st.m_capture != child;
        } else if (!own_drag) {
            const auto self = std::ranges::find(st.m_order, child);
            for (auto it = self + 1; it != st.m_order.end() && !hide; ++it) {
                const mdi_state::placed* pl = st.last(*it);
                hide = pl != nullptr && inside(pl->bounds, local);
            }
        }
        const auto hide_mouse = [&] {
            struct nk_mouse& m = ctx->input.mouse;
            m_saved.pos = m.pos;
            m_saved.prev = m.prev;
            m_saved.delta = m.delta;
            m_saved.scroll = m.scroll_delta;
            m.pos = m.prev = away;
            m.delta = m.scroll_delta = nk_vec2(0, 0);
            for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
                m_saved.clicked[b] = m.buttons[b].clicked_pos;
                m.buttons[b].clicked_pos = away;
            }
            m_hidden = true;
        };
        if (hide) {
            hide_mouse();
        }

        // The frame, run in the area's coordinates
        const std::string name = hex_name("##nkx.child.", key);
        const frame_space space{.area = nk_rect(0, 0, area->m_bounds.w, area->m_bounds.h),
                                .origin = nk_vec2(area->m_bounds.x, area->m_bounds.y),
                                .owner = owner,
                                .clip = nkx::rect(area->m_clip),
                                .menu_bar = area->m_options.menu_bar};
        const bool activated = state.activated, show_changed = state.show_changed;
        frame_run run(ui, name, state, options, key, space);
        state.activated = activated; // (the area's events: they stay until the area ends)
        state.show_changed = show_changed;
        run.sets_show_changed = false;
        if (options.title.empty()) {
            run.view.title = {};
        }
        run.set_close_key("Ctrl+F4", "Ctrl+F4");
        run.child_menu = true;
        run.next_enabled = std::ranges::count_if(st.m_order, [&](id k) { return st.shown(k); }) >= 2;
        if (state.show == show_state::maximized && area->m_options.menu_bar) {
            run.set_menu_group(area->m_options.menu_group);
        }
        if (!fresh) {
            const struct nk_vec2 at = ctx->input.mouse.pos;
            const struct nk_window* own_popup = open_popup_of(root);
            // (outside the area nothing of it is there but a maximized child's controls in the bar)
            const bool in_bar = run.view.maximized && run.view.menu_bar && inside(*run.view.menu_bar, at);
            const bool over = (!inside(area->m_clip, at) && !in_bar) || covered_above(ctx, root, at) ||
                              (tr.press_eaten() && tr.dragging().window != key) ||
                              (own_popup != nullptr && inside(own_popup->bounds, at));
            // (each hook captures one pointer: std::function keeps it without allocating)
            struct hooks {
                context& ui;
                mdi_state& st;
                id child;
                nk_hash key;
            } h{ui, st, child, key};
            run.input(over, under_modal(ui, root), [hp = &h]() { return internal::keyboard_of(hp->ui).scope(hp->ui) == hp->key; },
                      [hp = &h]() { hp->st.m_pressed = hp->child; });
            if (run.took_press) {
                tr.frame_took_press(key);
            }
        }
        if ((tr.frame_holds_press(key) || tr.press_eaten()) && !m_hidden) {
            hide_mouse(); // the frame's press: not its body's until it ends (a maximize may move the body under it)
        }
        run.lay_out();
        frame_view& view = run.view;
        const frame_layout& l = run.layout;
        // (the window is the active one, or a modal is over it: a dialog leaves its active child's caption active,
        // the window's own shows the dialog's activation; a core window's parent: Nuklear's active window)
        const bool parent_active = (under_modal(ui, root) && tr.active_before_modal() == root->name) ||
                                   (tr.find(root->name) != nullptr
                                                                 ? tr.active() == root->name
                                                                 : top_level(ctx->active) == root);
        // (a press this frame shows its child active at once, as a top-level window's does)
        view.active = parent_active && (st.m_pressed.empty() ? st.m_active == child : st.m_pressed == child);
        view.system_menu_open = run.system_menu_open();
        // A maximized child's controls in the bar (outside the area): each its own part, the titles between them
        // the window's
        const bool in_bar = view.maximized && view.menu_bar;
        const struct nk_vec2 o = nk_vec2(area->m_bounds.x, area->m_bounds.y);
        std::array<struct nk_rect, 4> bar_parts{};
        if (in_bar) {
            std::size_t n = 0;
            for (const nkx::rect& part : {l.system_box, l.minimize, l.maximize, l.close}) {
                const struct nk_rect r = part;
                if (r.w > 0 && r.h > 0) {
                    bar_parts[n++] = r;
                }
            }
            if (l.system_box.w > 0) {
                st.m_bar_indent_now = l.system_box.x + l.system_box.w - view.menu_bar->x;
            }
        }
        {
            // (the bar: in the window, wherever its body's clip is; an icon: its title under it, in the area)
            const nkx::canvas c(ui.ref());
            const struct nk_rect clip_rect = in_bar ? intersect(*view.menu_bar, root->bounds)
                                             : view.iconic ? area->m_clip
                                                           : intersect(view.bounds, area->m_clip);
            const auto clip = c.clip(clip_rect);
            paint_frame(ui.current_window_painter(), c, view, l, ui.current_theme());
        }
        // Where it takes the mouse, in the area's visible part (an icon: its bounds and its box, which a painter may
        // inset, with any buttons it gives it; its title under it doesn't)
        struct nk_rect taking = view.bounds;
        if (view.iconic && l.system_box.w > 0) {
            const struct nk_rect box = l.system_box;
            const float x0 = std::min(taking.x, box.x), y0 = std::min(taking.y, box.y);
            const float x1 = std::max(taking.x + taking.w, box.x + box.w), y1 = std::max(taking.y + taking.h, box.y + box.h);
            taking = nk_rect(x0, y0, x1 - x0, y1 - y0);
        }
        const struct nk_rect laid = intersect(taking, area->m_clip);
        tr.add({.window = key, .owner = owner, .parent = root->name, .bounds = laid, .system_box = l.system_box,
                .outline = options.move == move_mode::outline, .sizable = view.sizable, .movable = options.movable,
                .maximized = state.show == show_state::maximized});
        mdi_state::placed placed{child, key, nk_rect(laid.x - o.x, laid.y - o.y, laid.w, laid.h), {}};
        for (std::size_t i = 0; i < bar_parts.size(); ++i) {
            const struct nk_rect r = bar_parts[i];
            if (r.w > 0) {
                tr.add({.window = key, .owner = key, .parent = root->name, .bounds = r});
                placed.bar[i] = nk_rect(r.x - o.x, r.y - o.y, r.w, r.h);
            }
        }
        st.m_now.push_back(placed);
        e.system_box = l.system_box;
        run.system_menu(key);
        if (run.next_chosen) {
            st.next(); // (applied when the area ends)
        }
        if (view.collapsed || view.iconic) {
            return;
        }

        // Nuklear numbers a window's text fields and properties in the order they are built (the active one is kept by
        // its number): each child numbers its own from a base of its own, so that its siblings' order doesn't move
        // the focus from one child's field to another's
        struct nk_window* win = ctx->current;
        m_outer_edit_seq = win->edit.seq;
        m_outer_property_seq = win->property.seq;
        const nk_uint base = tr.numbering_base(root->name, key);
        win->edit.seq = base;
        win->property.seq = base;
        m_numbered = true;

        // The client area: a group at its bounds in the area's row (Nuklear keeps its scroll position)
        const struct nk_rect cl = l.client;
        nk_layout_space_push(ctx, nk_rect(cl.x - area->m_row.x, cl.y - area->m_row.y, cl.w, cl.h));
        if (options.padding) {
            m_outer_padding = ctx->style.window.group_padding;
            ctx->style.window.group_padding = *options.padding;
            m_padded = true;
        }
        const nk_flags flags = options.scrollbars ? 0 : NK_WINDOW_NO_SCROLLBAR;
        m_grouped = nk_group_begin_titled(ctx, name.c_str(), "", flags) != 0;
        m_shown = m_grouped;
    }

    child_window::~child_window() {
        nk_context* ctx = m_ui.native();
        if (m_grouped) {
            nk_group_end(ctx);
        }
        if (m_numbered) {
            ctx->current->edit.seq = m_outer_edit_seq;
            ctx->current->property.seq = m_outer_property_seq;
        }
        if (m_scoped) {
            m_ui.pop_id_scope();
            m_scoped = false;
        }
        if (m_padded) {
            ctx->style.window.group_padding = m_outer_padding;
        }
        if (m_hidden) {
            struct nk_mouse& m = ctx->input.mouse;
            m.pos = m_saved.pos;
            m.prev = m_saved.prev;
            m.delta = m_saved.delta;
            m.scroll_delta = m_saved.scroll;
            for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
                m.buttons[b].clicked_pos = m_saved.clicked[b];
            }
        }
        if (m_entered) {
            internal::building(m_ui).child_window = m_outer_child;
            internal::building(m_ui).mdi->m_child = {};
        }
    }
}
