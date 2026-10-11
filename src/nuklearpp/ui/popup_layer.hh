#pragma once

/**
 * @file popup_layer.hh
 * @brief The toolkit's popup layer (internal): menu tracking and recording, application popups, the popup
 * windows drawn above everything, and the input the toolkit consumes (docs/design/toolkit.md §3.3, §5)
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/menu.hh>
#include <nuklearpp/ui/string_list.hh>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nkx::ui {
    class popup_layer {
        public:
            // ------------------------------------------------------------------------------------------- frames

            /// First in a frame: last frame's modals become the ones open (the tracker and the keyboard ask: §17.7)
            void refresh_modals();
            /// Tracks this frame's input against last frame's record, then masks the input the toolkit consumes
            void begin_frame(context& ui);
            /// Lays out and draws the open menus, then unmasks the input
            void end_frame(context& ui);

            // ------------------------------------------------------------------------------------------- hashes

            [[nodiscard]] static std::uint64_t title_id(std::string_view group, std::string_view title) noexcept;

            // ------------------------------------------------------------------------------------ menus: titles

            /// Records a title for next frame's tracking
            void add_title(std::uint64_t id, std::uint64_t group, struct nk_rect hot, struct nk_vec2 below, float above_y,
                           bool opens_on_press = true, std::string_view text = {}, nk_hash window = 0,
                           bool system = false, bool in_popup = false, nk_hash logical = 0);
            /// `in_popup`: declared in the window's open Nuklear popup; `logical`: the logical window (0: `window`)
            void add_trigger(std::uint64_t id, struct nk_rect trigger, nk_hash window, bool in_popup,
                             nk_hash logical = 0);

            /// Begins building menu `path` at chain level `depth` if it is open (or closing); false if not. `style`:
            /// its popup's
            bool push_menu(std::uint64_t path, std::size_t depth, const popup_style& style = {});
            void pop_menu();
            /// The open menu being built: its path and level, or nullopt outside open menus
            struct building {
                std::uint64_t path;
                std::size_t level;
            };
            [[nodiscard]] std::optional<building> current() const noexcept;

            /// Records an item of the menu being built; true if it was chosen
            bool add_item(std::uint64_t item, std::string_view text, menu_item_kind kind, const menu_item_options& options,
                          std::uint64_t sub_path = 0);

            [[nodiscard]] bool is_open(std::uint64_t title) const noexcept;
            /// Open, or highlighted by the keyboard (Alt pressed: the menu bar's title, its menu closed)
            [[nodiscard]] bool is_lit(std::uint64_t title) const noexcept {
                return is_open(title) || (m_chain.empty() && m_kbd_bar && m_kbd_title == title);
            }
            void open_clicked(std::uint64_t title, std::uint64_t group);
            /// Opens context menu `id` at `at`, as a right click in its trigger does (§25.10)
            void open_context(std::uint64_t id, struct nk_vec2 at);
            [[nodiscard]] bool double_clicked(std::uint64_t title) const noexcept { return m_double_clicked == title; }
            [[nodiscard]] bool menu_active() const noexcept { return !m_chain.empty(); }

            // ---------------------------------------------------------------------------------- menus: the bar

            /// The menu bar being built: its titles' group, the next title's x, the titles' top and height, where
            /// their menus drop (the bar's bottom, its line included); `placed`: at the application's rectangle
            /// (screen coordinates), else in the window's menu bar (its layout space)
            struct bar_state {
                std::uint64_t group{0};
                float x{0};
                float y{0};
                float height{0};
                float line{0};
                float bottom{0};
                bool placed{false};
            };
            void begin_bar(const bar_state& b) { m_bar = b; }
            void end_bar() { m_bar.reset(); }
            [[nodiscard]] std::optional<bar_state>& bar() noexcept { return m_bar; }

            // ------------------------------------------------------------------------------------- modals, keys

            /// Records a modal window shown this frame (in the order shown: the last is on top)
            void add_modal(std::uint64_t id, struct nk_rect bounds, nk_hash window, bool escapes) {
                m_modals.push_back({id, bounds, window, escapes});
            }
            void push_modal(std::uint64_t id) { m_modal_building.push_back(id); }
            /// Brings this frame's modals above the other windows, in their order (the last on top)
            void raise_modals(nk_context* ctx) const;
            /// Records application popup `id`'s window, shown this frame
            void add_popup_window(std::uint64_t id, nk_hash window) {
                m_popup_windows.push_back(window);
                for (app_popup& p : m_popups) {
                    if (p.id == id) {
                        p.window = window;
                    }
                }
            }
            /// The window of the innermost open application popup, which has the keyboard (docs/design/toolkit.md
            /// §16.1); 0 if none. Every open popup is over the top modal (or there is none): §31.1
            [[nodiscard]] nk_hash keyboard_popup() const noexcept {
                for (auto it = m_popups.rbegin(); it != m_popups.rend(); ++it) {
                    if (it->window != 0) {
                        return it->window;
                    }
                }
                return 0;
            }
            /// `window` is an open application popup's: its keys aren't blocked under a modal (§21.5), as every open
            /// popup is over the top modal (§31.1)
            [[nodiscard]] bool open_popup_window(nk_hash window) const noexcept {
                return std::ranges::any_of(m_popups, [&](const app_popup& p) { return p.window == window; });
            }
            /// Brings this frame's application popups above the other windows (not focusing them)
            void raise_popups(nk_context* ctx);
            /// `window` is a modal's (this frame's or the last)
            [[nodiscard]] bool modal_window(nk_hash window) const noexcept {
                const auto mine = [&](const modal_rec& m) { return m.window == window; };
                return std::ranges::any_of(m_modals, mine) || std::ranges::any_of(m_prev_modals, mine);
            }
            /// `window` is an application popup's (shown this frame or the last)
            [[nodiscard]] bool popup_window(nk_hash window) const noexcept {
                return std::ranges::find(m_popup_windows, window) != m_popup_windows.end() ||
                       std::ranges::find(m_prev_popup_windows, window) != m_prev_popup_windows.end();
            }
            void pop_modal() {
                if (!m_modal_building.empty()) {
                    m_modal_building.pop_back();
                }
            }
            /// Whether named modal `id` is open (the name form: open_modal, nkx_ui_modal without a bool): the flag
            /// the modal reads and its close button and Escape clear (§21.7); a reference that stays valid
            [[nodiscard]] bool& modal_open(std::uint64_t id) { return m_modal_open[id]; }
            [[nodiscard]] bool is_modal_open(std::uint64_t id) const noexcept {
                const auto it = m_modal_open.find(id);
                return it != m_modal_open.end() && it->second;
            }
            /// The modal being built, or 0
            [[nodiscard]] std::uint64_t current_modal() const noexcept {
                return m_modal_building.empty() ? 0 : m_modal_building.back();
            }
            /// A modal is open as the frame goes: one shown so far this frame, else (none built yet) the last frame's;
            /// between frames, the last frame's (§32.5)
            [[nodiscard]] bool any_modal() const noexcept {
                return !m_modals.empty() || (m_in_frame && !m_prev_modals.empty());
            }
            /// The modal on top as the frame began (the one that gets input), or 0
            [[nodiscard]] std::uint64_t top_modal() const noexcept {
                return m_prev_modals.empty() ? 0 : m_prev_modals.back().id;
            }
            /// The top modal's Nuklear window (its name's hash), or 0
            [[nodiscard]] nk_hash top_modal_window() const noexcept {
                return m_prev_modals.empty() ? 0 : m_prev_modals.back().window;
            }
            /// True once, in the frame Escape went to modal `id` (it then closes, or a dialog cancels)
            [[nodiscard]] bool escaped(std::uint64_t id) const noexcept { return id != 0 && m_escaped_modal == id; }
            /// escaped(id), then used up: one taker answers it (§29.8)
            [[nodiscard]] bool take_escaped(std::uint64_t id) noexcept {
                const bool e = escaped(id);
                if (e) {
                    m_escaped_modal = 0;
                }
                return e;
            }

            void key_escape() noexcept { m_escape_pending = true; }
            /// Something Escape closes is open: a menu, an application popup, a modal
            [[nodiscard]] bool wants_escape() const noexcept {
                // (a menu bar lit by Alt too: Escape leaves it)
                // (a modal that isn't closable too: it swallows Escape, which closes nothing: §24.2)
                return !m_chain.empty() || !m_popups.empty() || !m_modals.empty() || m_drop.has_value() || m_kbd_bar;
            }

            // ------------------------------------------------------------------------------- application popups

            void open_popup(std::uint64_t id, struct nk_rect anchor);
            /// The mouse may reach the windows under it: no modal, or over the top modal or a popup above it
            [[nodiscard]] bool allowed(struct nk_vec2 p) const;
            void close_popup(std::uint64_t id);
            [[nodiscard]] bool popup_open(std::uint64_t id) const noexcept;
            /// The popup's rectangle this frame (below its anchor, in the viewport), and remembers it
            [[nodiscard]] struct nk_rect place_popup(std::uint64_t id, struct nk_vec2 size, struct nk_rect viewport);

            // ----------------------------------------------------------------- drop-down lists (combo boxes)

            struct dropdown_desc {
                struct nk_rect anchor{};      ///< the combo box
                string_list items;
                float row_height{0};
                int rows{8};                  ///< at most
                const struct nk_user_font* font{nullptr};
            };
            /// Drops combo box `id`'s list down, `selected` highlighted; `held`: the button that opened it is down
            void open_dropdown(std::uint64_t id, int selected, bool held);
            void close_dropdown() noexcept { m_drop.reset(); }
            [[nodiscard]] bool dropdown_open(std::uint64_t id) const noexcept { return m_drop && m_drop->id == id; }
            /// The open list's items and place, this frame (its combo box declares it while it is down)
            void declare_dropdown(std::uint64_t id, const dropdown_desc& d, struct nk_rect viewport);
            /// The keyboard in the open list: the highlight moves; Enter chooses it
            void dropdown_step(std::uint64_t id, int delta);
            void dropdown_choose(std::uint64_t id);
            /// The item chosen in combo box `id`'s list since it last asked, if any
            [[nodiscard]] std::optional<int> take_dropdown_choice(std::uint64_t id);

        private:
            struct dropdown {
                std::uint64_t id{0};
                struct nk_rect anchor{};
                struct nk_rect bounds{};
                std::vector<std::string> items;
                float row_height{0};
                int rows{0};
                const struct nk_user_font* font{nullptr};
                int highlighted{-1};
                int first{0};
                bool held{false};     ///< the button is down since it opened, or since a press in the list
                bool declared{false}; ///< its combo box declared it this frame
            };
            /// The mouse on the open list (at begin_frame)
            void track_dropdown(nk_context* ctx);
            void draw_dropdown(context& ui);
            void scroll_to_highlight();

            std::optional<dropdown> m_drop;
            std::optional<std::pair<std::uint64_t, int>> m_drop_choice;

            struct item_rec {
                std::uint64_t id{0};
                std::string label;
                std::string shortcut;
                menu_item_kind kind{menu_item_kind::command};
                bool grayed{false};
                bool checked{false};
                bool radio{false};
                std::uint64_t sub_path{0};
                std::optional<struct nk_image> icon;
            };

            struct title_rec {
                std::uint64_t id{0};
                std::uint64_t group{0};
                struct nk_rect hot{};
                struct nk_vec2 below{};
                float above_y{0};
                bool opens_on_press{true};
                std::string text;     ///< with `&` marks (for mnemonics)
                nk_hash window{0};    ///< the window it was declared in (0: none: any window's)
                bool system{false};   ///< a system menu box (Alt+Space; not Alt's first title)
                bool in_popup{false}; ///< declared in its window's open Nuklear popup
                nk_hash logical{0};   ///< the logical window it was declared in (a child's: §27.5), else `window`
            };

            struct trigger_rec {
                std::uint64_t id{0};
                struct nk_rect rect{};
                nk_hash window{0}; ///< the window it was declared in (0: none)
                bool in_popup{false};
                nk_hash logical{0}; ///< the logical window it was declared in, else `window`
            };

            /// One open popup of the chain: a title's menu, then its open submenus
            struct level {
                std::uint64_t path{0};
                int highlighted{-1};
            };

            /// An open popup as last laid out and drawn
            struct level_layout {
                std::uint64_t path{0};
                struct nk_rect bounds{};
                float label_x{0};
                float shortcut_x{0};
                std::vector<nkx::rect> items;
                std::vector<item_rec> recs;
                menu_metrics metrics;   ///< its style's
            };

            struct app_popup {
                std::uint64_t id{0};
                struct nk_rect anchor{};
                struct nk_rect bounds{}; ///< last placed
                nk_hash modal{0};        ///< the top modal when it opened
                nk_hash window{0};       ///< its window, once shown
            };

            void track(context& ui);
            /// The keyboard: Alt and F10, the bar's titles, the open menu's items, mnemonics
            void menu_keys(context& ui);
            /// The scope window's titles of `group`, in order
            [[nodiscard]] std::vector<const title_rec*> group_titles(std::uint64_t group) const;
            void open_by_keyboard(const title_rec& t);
            void choose(std::size_t level, const item_rec& item);
            void track_popups(context& ui, bool pressed, struct nk_vec2 p);
            void open_title(const title_rec& t, bool held);
            void close() noexcept;
            /// Last frame's title at `p`, its window not covered there (the hit test: docs/design/toolkit.md §17.1)
            [[nodiscard]] const title_rec* title_at(const nk_context* ctx, const window_tracker& tr,
                                                    struct nk_vec2 p) const;
            [[nodiscard]] const title_rec* chain_title() const;
            /// The deepest open popup's item under `p`: level and index, or {-1, -1}
            [[nodiscard]] std::pair<int, int> item_at(struct nk_vec2 p) const;
            [[nodiscard]] bool in_any_popup(struct nk_vec2 p) const;
            void lay_out(context& ui, const menu_painter& painter, const menu_metrics& m);
            void draw(context& ui, const menu_painter& painter);
            void mask(nk_context* ctx);
            void unmask(nk_context* ctx);
            void hide_mouse(nk_context* ctx);
            void take_escape();

            // The record: last frame's (tracked against) and this frame's
            std::vector<title_rec> m_titles, m_prev_titles;
            std::vector<trigger_rec> m_triggers, m_prev_triggers;

            // The open chain
            std::uint64_t m_group{0};
            std::vector<level> m_chain;
            bool m_context{false};          ///< level 0 is a context menu, at m_context_at
            struct nk_vec2 m_context_at{};
            bool m_held{false};             ///< the button that opened or chose is still down
            bool m_kbd_bar{false};          ///< a menu bar title is highlighted by the keyboard (Alt), its menu closed
            std::uint64_t m_kbd_title{0};
            bool m_kbd_first{false};        ///< highlight the deepest popup's first item once it is laid out
            std::size_t m_opened_levels{0}; ///< chain levels open when the frame began (others may lack items)
            std::vector<level_layout> m_layouts;
            std::vector<std::vector<item_rec>> m_items; ///< recorded this frame, per chain level
            std::vector<popup_style> m_styles;          ///< this frame's, per chain level

            // Building
            std::vector<building> m_building;

            // The closing pass
            std::vector<std::uint64_t> m_closing;
            std::uint64_t m_chosen_path{0};
            std::uint64_t m_chosen_item{0};
            std::uint64_t m_double_clicked{0};

            std::optional<bar_state> m_bar;

            // Application popups, in the order opened
            std::vector<app_popup> m_popups;
            bool m_in_frame{false}; ///< between begin_frame and end_frame

            // Modals: this frame's and last frame's (input goes to the top one), being built
            struct modal_rec {
                std::uint64_t id{0};
                struct nk_rect bounds{};
                nk_hash window{0};
                bool escapes{true}; ///< Escape is its: a closable modal's close, a dialog's cancel (§24.2)
            };
            std::vector<modal_rec> m_modals, m_prev_modals;
            std::vector<nk_hash> m_popup_windows, m_prev_popup_windows;
            std::unordered_map<std::uint64_t, bool> m_modal_open; ///< named modals' flags (node-based: stable)
            std::vector<std::uint64_t> m_modal_building;
            bool m_escape_pending{false};
            std::uint64_t m_escaped_modal{0};

            // Consumed input
            bool m_pending{false};          ///< a consumed press whose release hasn't come
            bool m_masked{false};
            std::array<nk_bool, NK_BUTTON_MAX> m_saved_down{};
            bool m_hidden{false};
            struct nk_vec2 m_saved_pos{};
            struct nk_vec2 m_saved_prev{};
    };
}
