#pragma once

/**
 * @file window_tracker.hh
 * @brief Framed windows (internal): which is active, the drag going on, the move outline, the cursor hint; the
 * windows kept on top and those a press doesn't activate
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/window.hh>
#include <nuklearpp/widget.hh>

#include "common.hh"

#include <algorithm>
#include <array>
#include <memory>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nkx::ui {
    class mdi_state;

    /// A window above `win` covers `p`. From the window itself: a lookup by name fails for a name longer than
    /// Nuklear keeps (NK_WINDOW_MAX_NAME)
    [[nodiscard]] bool covered_above(const nk_context* ctx, const struct nk_window* win, struct nk_vec2 p) noexcept;
    /// A window's open Nuklear popup (a core combo's list, a contextual menu, nk_popup_begin's), as Nuklear's own
    /// hover test counts it; or null
    [[nodiscard]] const struct nk_window* open_popup_of(const struct nk_window* w) noexcept;
    /// The topmost shown window at `p` (its bounds, a minimized window's title bar, or its open Nuklear popup), windows
    /// without input included; null over none
    [[nodiscard]] const struct nk_window* window_at(const nk_context* ctx, struct nk_vec2 p) noexcept;
    /// The toolkit's hit test: `p` is in `r`, in the visible part of the panel being
    /// built (its clip), in a window that takes input, and no window above covers it
    [[nodiscard]] bool hits(const nk_context* ctx, struct nk_rect r, struct nk_vec2 p) noexcept;
    /// The mouse over `r`, as core's results report it: in the window's visible part, not under another window
    /// (a menu, a drop-down list, a window above); `active`, a press that began on it still held. Nothing when
    /// `off` (a disabled control). The toolkit's controls and tool buttons report it
    [[nodiscard]] nkx::widget_result observed(const context& ui, struct nk_rect r, bool off);

    /// Moves `win` to the top of Nuklear's stacking order without focusing it (Nuklear's own way, as
    /// nk_window_set_focus does, also makes it the window Nuklear's input goes to)
    void raise_window(nk_context* ctx, struct nk_window* win) noexcept;

    namespace detail {
        /// What the tracker knows of a built mdi_state: the state (null once it is gone or moved)
        struct mdi_link {
            mdi_state* state{nullptr};
        };
    }

    class window_tracker {
        public:
            /// The MDI states built (each once), for sync_mdi_activations; links whose state is gone are dropped
            void link_mdi(const std::shared_ptr<detail::mdi_link>& link) {
                if (std::ranges::find(m_mdi_links, link) == m_mdi_links.end()) {
                    m_mdi_links.push_back(link);
                }
            }
            [[nodiscard]] std::vector<std::shared_ptr<detail::mdi_link>>& mdi_links() noexcept { return m_mdi_links; }

            /// Saves the style a frame changes (set directly, never on Nuklear's fixed-depth style stacks);
            /// restore_frame_style puts it back after its nk_end. Frames are top-level only, so one is saved at a time
            void save_frame_style(const nk_context* ctx) {
                DEBUG_ENFORCE(!m_frame_style && "nkx::ui: a frame's style saved twice (a frame left unended)");
                const struct nk_style_window& w = ctx->style.window;
                m_frame_style = frame_style{w.padding, w.header.padding, w.header.label_padding, w.header.normal,
                                            w.header.hover, w.header.active, w.fixed_background};
            }
            /// `style` as it was before the frame being built replaced its parts (as it is, outside a frame): what the
            /// theme is resolved from, so a frame's hidden header doesn't make the caption colors transparent
            void unframed_style(struct nk_style& style) const noexcept {
                if (!m_frame_style) {
                    return;
                }
                const frame_style& f = *m_frame_style;
                struct nk_style_window& w = style.window;
                w.padding = f.padding;
                w.header.padding = f.header_padding;
                w.header.label_padding = f.label_padding;
                w.header.normal = f.normal;
                w.header.hover = f.hover;
                w.header.active = f.active;
                w.fixed_background = f.background;
            }
            void restore_frame_style(nk_context* ctx) noexcept {
                DEBUG_ENFORCE(m_frame_style && "nkx::ui: a frame's style restored but never saved");
                if (!m_frame_style) {
                    return;
                }
                const frame_style& f = *m_frame_style;
                struct nk_style_window& w = ctx->style.window;
                w.padding = f.padding;
                w.header.padding = f.header_padding;
                w.header.label_padding = f.label_padding;
                w.header.normal = f.normal;
                w.header.hover = f.hover;
                w.header.active = f.active;
                w.fixed_background = f.background;
                m_frame_style.reset();
            }

            /// Before the popup layer: a keyboard move or size takes Escape; the active window is kept valid
            void begin_frame(context& ui);
            /// Draws the outline of an outline drag
            void end_frame(context& ui);

            struct record {
                nk_hash window{0};
                nk_hash owner{0};  ///< whose frames it snaps to: 0 the top-level ones, else its area's
                nk_hash parent{0}; ///< a child window's Nuklear window (0: it is a top-level window)
                struct nk_rect bounds{}; ///< on the screen
                struct nk_rect system_box{};
                bool outline{false}; ///< it moves by an outline
                bool sizable{false};
                bool movable{false};
                bool maximized{false}; ///< a keyboard move doesn't apply (system_command_enabled)
                bool hidden{false};  ///< a child built hidden: known (its keyboard memory stays), not there
                bool iconic{false};  ///< a top-level window minimized to an icon on the desktop: `bounds`
                frame_layout layout{}; ///< a top-level window's frame as laid out (window_frame_layout)
            };
            /// Records a framed window shown this frame
            void add(const record& r) { m_frames.push_back(r); }

            /// A framed window built (hidden too), for window_list: what a taskbar shows of it
            struct listed {
                nk_hash window{0};
                std::string name{};
                std::string title{};
                nkx::optional<struct nk_image> icon{};
                show_state show{show_state::normal};
                std::uint64_t first{0}; ///< the frame it was first built in
                std::uint64_t last{0};  ///< the frame it was last built in
            };
            /// Window `window` built in frame `frame` (kept while it is built every frame)
            void list(nk_hash window, std::string_view name, std::string_view title, nkx::optional<struct nk_image> icon,
                      show_state show, std::uint64_t frame) {
                auto it = std::ranges::find(m_listed, window, &listed::window);
                if (it == m_listed.end()) {
                    m_listed.push_back({.window = window, .name = std::string(name), .first = frame});
                    it = m_listed.end() - 1;
                }
                it->title.assign(title);
                it->icon = icon;
                it->show = show;
                it->last = frame;
            }
            /// The `bool& open` form: window `window` hidden by its flag (`closed`), or shown again; true when it was
            /// hidden by it (shown again: reopened)
            bool flag_hidden(nk_hash window, bool closed) {
                const bool was = std::ranges::find(m_flag_hidden, window) != m_flag_hidden.end();
                if (closed && !was) {
                    m_flag_hidden.push_back(window);
                } else if (!closed && was) {
                    std::erase(m_flag_hidden, window);
                }
                return was;
            }
            /// Window `window` closed: off the list at once (not kept through the next frame)
            void unlist(nk_hash window) {
                std::erase_if(m_listed, [&](const listed& l) { return l.window == window; });
            }
            /// The windows built this frame or the last, in the order they were first built
            [[nodiscard]] std::vector<const listed*> listed_windows(std::uint64_t frame) const {
                std::vector<const listed*> out;
                for (const listed& l : m_listed) {
                    if (l.last + 1 >= frame) {
                        out.push_back(&l);
                    }
                }
                return out;
            }
            /// Drops the windows not built in the last frame (closed: the application stopped building them)
            void prune_listed(std::uint64_t frame) {
                std::erase_if(m_listed, [&](const listed& l) { return l.last + 1 < frame; });
            }
            /// This frame's record of top-level window `window`, else last frame's, or null (children aren't windows
            /// there: their keys are the keyboard's, never the active window)
            [[nodiscard]] const record* find(nk_hash window) const noexcept { return lookup(window, false); }
            /// This frame's record of child window `key`, else last frame's, or null
            [[nodiscard]] const record* find_child(nk_hash key) const noexcept { return lookup(key, true); }
            /// The Nuklear window a logical window is in: a child's parent, else itself
            [[nodiscard]] nk_hash native_of(nk_hash window) const noexcept {
                const record* r = find_child(window);
                return r != nullptr ? r->parent : window;
            }
            /// The topmost child of Nuklear window `parent` at `p`, as last laid out (its frame, a maximized one's
            /// controls in the bar, an icon), or 0
            [[nodiscard]] nk_hash child_at(nk_hash parent, struct nk_vec2 p) const noexcept {
                nk_hash at = 0;
                for (const record& r : m_prev_frames) {
                    if (r.parent == parent && parent != 0 && inside(r.bounds, p)) {
                        at = r.window; // (in build order: back to front)
                    }
                }
                return at;
            }
            /// Nuklear window `parent`'s active child (its area reports it when it ends), if it is still laid out
            [[nodiscard]] nk_hash active_child(nk_hash parent) const noexcept {
                // (not a hidden one: the keyboard is the window's then)
                const auto it = m_active_child.find(parent);
                const record* r = it != m_active_child.end() ? find_child(it->second) : nullptr;
                return r != nullptr && !r->hidden ? it->second : 0;
            }
            void set_active_child(nk_hash parent, nk_hash child) { m_active_child[parent] = child; }
            /// The child last given the keyboard in `parent`, hidden or not (active_child skips a hidden one)
            [[nodiscard]] nk_hash keyboard_child(nk_hash parent) const noexcept {
                const auto it = m_active_child.find(parent);
                return it != m_active_child.end() ? it->second : 0;
            }

            /// A press this frame went to `child` of `parent` though nothing else saw it (a menu title of the child's
            /// took it): the area applies it as a press (its caller hands the keyboard over: hand_keyboard)
            void press_child(nk_hash parent, nk_hash child) {
                m_pressed_parent = parent;
                m_pressed_child = child;
            }
            [[nodiscard]] nk_hash pressed_child(nk_hash parent) const noexcept {
                return parent == m_pressed_parent ? m_pressed_child : 0;
            }
            /// The press held now (its release frame included) was taken by frame `key` (a window's or a child's):
            /// its body sees no mouse until it ends (a maximize may have moved the body under it)
            void frame_took_press(nk_hash key) noexcept { m_frame_press = key; }
            /// A top-level icon other than `self`'s is at `at`: this frame's, or last frame's of a window not built yet
            /// (it keeps its place), unless they are being arranged
            [[nodiscard]] bool icon_at(struct nk_vec2 at, nk_hash self) const noexcept {
                const auto here = [&](const record& r) {
                    return r.iconic && r.parent == 0 && r.window != self && r.bounds.x == at.x && r.bounds.y == at.y;
                };
                const auto built = [&](const record& r) {
                    return std::ranges::any_of(m_frames, [&](const record& n) { return n.window == r.window; });
                };
                return std::ranges::any_of(m_frames, here) ||
                       (!m_arranging &&
                        std::ranges::any_of(m_prev_frames, [&](const record& r) { return here(r) && !built(r); }));
            }
            /// arrange_window_icons: the icons take their slots afresh as they are built next frame
            void request_icon_arrange() noexcept { m_arrange_requested = true; }
            [[nodiscard]] bool arranging_icons() const noexcept { return m_arranging; }
            /// next_cascade_position's count: each call the next
            [[nodiscard]] int next_cascade() noexcept { return m_cascade++; }
            /// Where child `child` of Nuklear window `window` numbers its Nuklear text fields and properties from: a
            /// range of 4096 of its own in the window (above the window's own numbers), given at first use
            [[nodiscard]] nk_uint numbering_base(nk_hash window, nk_hash child) {
                auto& children = m_numbering[window];
                auto it = children.find(child);
                if (it == children.end()) {
                    DEBUG_ENFORCE(children.size() < 0x7FFFF && "nkx::ui: too many child windows in one window");
                    it = children.emplace(child, static_cast<nk_uint>(children.size())).first;
                }
                return 0x80000000u | ((it->second & 0x7FFFFu) << 12);
            }
            /// The press held now ends a keyboard move or size (its frame's): nothing else sees it, as Windows eats it
            [[nodiscard]] bool press_eaten() const noexcept { return m_press_eaten; }
            [[nodiscard]] bool frame_holds_press(nk_hash key) const noexcept { return key != 0 && m_frame_press == key; }
            /// The logical window keys go to in Nuklear window `window`: its active child, else itself; itself
            /// while its own controls have the keyboard
            [[nodiscard]] nk_hash logical_of(nk_hash window) const noexcept {
                const nk_hash child = m_own_keys.contains(window) ? 0 : active_child(window);
                return child != 0 ? child : window;
            }
            /// Nuklear window `window`'s own controls (outside its MDI areas) have the keyboard, its active child
            /// staying the active one: a press on one of them; a child's activation gives it back
            void own_keys(nk_hash window, bool own) {
                if (own) {
                    m_own_keys.insert(window);
                } else {
                    m_own_keys.erase(window);
                }
            }
            /// Last frame's framed windows (snapping targets: those of one owner)
            [[nodiscard]] const std::vector<record>& previous() const noexcept { return m_prev_frames; }

            /// Records a window shown this frame above the others (`on_top`), or that a press doesn't make active
            /// (`activates` false), or both
            void add_layered(nk_hash window, bool on_top, bool activates) {
                m_layered.push_back({window, on_top, activates});
            }
            /// `window` is kept on top (this frame or last)
            [[nodiscard]] bool on_top(nk_hash window) const noexcept;
            /// A press on `window` leaves the active window active (this frame or last)
            [[nodiscard]] bool activates(nk_hash window) const noexcept;
            /// No window above `win` but bars and windows kept on top (and hidden ones): Nuklear's read-only mark,
            /// which it puts on every window under the top one, comes only from them
            [[nodiscard]] bool under_layered_only(const struct nk_window* win) const noexcept;
            /// Takes Nuklear's read-only mark off `win` (being begun, under layered windows only), and hides from its
            /// widgets the mouse where a window above covers it (the pointer, a held button's press) until
            /// unmask_covered: a click on a bar doesn't reach the window under it
            void unmark_covered(nk_context* ctx, struct nk_window* win);
            /// Hides this frame's press (the pointer and the press points) from the window being built, until
            /// unmask_covered: its frame took it
            void hide_press(nk_context* ctx);
            void unmask_covered(nk_context* ctx) noexcept;
            /// Brings this frame's on-top windows above the others, in the order shown; Nuklear's input focus goes
            /// back to the active window if a window that doesn't activate took it
            void raise_on_top(nk_context* ctx) const;

            [[nodiscard]] nk_hash active() const noexcept { return m_active; }
            /// The window activated while hidden (activate_window): it becomes the active one when next shown
            void set_pending_activation(nk_hash window) noexcept { m_pending_activation = window; }
            [[nodiscard]] nk_hash pending_activation() const noexcept { return m_pending_activation; }
            /// The window activate_window made the active one, until this frame ends: a new window coming up doesn't
            /// take activation from it
            void set_requested_active(nk_hash window) noexcept { m_requested_active = window; }
            [[nodiscard]] nk_hash requested_active() const noexcept { return m_requested_active; }
            /// The window last told it became active (its `activated` event)
            [[nodiscard]] nk_hash reported_active() const noexcept { return m_reported_active; }
            void set_reported_active(nk_hash window) noexcept { m_reported_active = window; }
            /// The window active when no modal was up (the one a modal now open came up over)
            [[nodiscard]] nk_hash active_before_modal() const noexcept { return m_active_before_modal; }
            void set_active(nk_hash window) noexcept { m_active = window; }

            enum class drag_kind : std::uint8_t { none, move, size, button, keyboard_move, keyboard_size };
            struct drag {
                drag_kind kind{drag_kind::none};
                nk_hash window{0};
                frame_part grip{frame_part::none}; ///< the border sized, or the button pressed
                struct nk_rect start{};            ///< the bounds at the press (the state's coordinates)
                struct nk_vec2 press{};            ///< the mouse at the press
                struct nk_rect current{};          ///< where the drag has the window now (the state's coordinates)
                struct nk_vec2 origin{};           ///< the state's coordinates' origin on the screen
                nkx::optional<nkx::rect> clip{};   ///< the outline's clip (a child's area)
                bool inside{false};                ///< a button drag: the mouse is over the button
                bool outline{false};               ///< the window waits for the release; an outline shows `current`
                struct nk_vec2 last_mouse{};       ///< keyboard moves: the mouse moves it too
            };
            [[nodiscard]] drag& dragging() noexcept { return m_drag; }
            /// Escape was pressed during a keyboard move or size (it cancels)
            [[nodiscard]] bool cancelled() const noexcept { return m_cancelled; }

            void set_cursor(cursor_shape c) noexcept { m_cursor = c; }
            [[nodiscard]] cursor_shape cursor() const noexcept { return m_cursor; }

        private:
            [[nodiscard]] const record* lookup(nk_hash window, bool child) const noexcept {
                for (const auto* list : {&m_frames, &m_prev_frames}) {
                    for (const record& r : *list) {
                        if (r.window == window && (r.parent != 0) == child) {
                            return &r;
                        }
                    }
                }
                return nullptr;
            }

            struct layered {
                nk_hash window{0};
                bool on_top{false};
                bool activates{true};
            };
            [[nodiscard]] const layered* find_layered(nk_hash window) const noexcept;

            /// The mouse as it was before unmark_covered hid parts of it
            struct saved_mouse {
                struct nk_vec2 pos{}, prev{};
                bool pos_hidden{false};
                std::array<struct nk_vec2, NK_BUTTON_MAX> clicked{};
                std::array<bool, NK_BUTTON_MAX> clicked_hidden{};
            };
            std::optional<saved_mouse> m_saved_mouse;
            /// The style a frame changes, saved to be restored after its nk_end (one at a time: frames are top-level
            /// only)
            struct frame_style {
                struct nk_vec2 padding, header_padding, label_padding;
                struct nk_style_item normal, hover, active;
                struct nk_style_item background;
            };
            std::optional<frame_style> m_frame_style;
            nk_hash m_capture{0}; ///< the window a held left press began in (it keeps the mouse until the release)
            bool m_capture_held{false}; ///< the left button was down last frame

            std::vector<record> m_frames, m_prev_frames;
            std::unordered_map<nk_hash, nk_hash> m_active_child; ///< per Nuklear window with an MDI area
            std::vector<listed> m_listed;                        ///< in the order first built (window_list)
            std::vector<nk_hash> m_flag_hidden;                  ///< windows the open form hides
            std::unordered_set<nk_hash> m_own_keys;              ///< windows whose own controls have the keyboard

            nk_hash m_pressed_parent{0}, m_pressed_child{0};     ///< this frame's (press_child)
            nk_hash m_frame_press{0};                            ///< frame_took_press's
            int m_cascade{0};
            bool m_arrange_requested{false}, m_arranging{false};
            bool m_press_eaten{false};
            std::vector<std::shared_ptr<detail::mdi_link>> m_mdi_links;
            std::unordered_map<nk_hash, std::unordered_map<nk_hash, nk_uint>> m_numbering; ///< numbering_base's
            std::vector<layered> m_layered, m_prev_layered;
            nk_hash m_active{0};
            nk_hash m_pending_activation{0};
            nk_hash m_requested_active{0};
            nk_hash m_reported_active{0};
            nk_hash m_active_before_modal{0};
            drag m_drag;
            bool m_cancelled{false};
            cursor_shape m_cursor{cursor_shape::arrow};
    };
}
