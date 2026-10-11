#pragma once

/**
 * @file window_frame.hh
 * @brief A framed window's begin and end (internal): nkx_ui_window's, and the modals'; and the frame's behaviour they
 * share with child windows
 */

#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/window.hh>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace nkx::ui {
    struct frame_begin {
        bool begun{false};  ///< a Nuklear window was begun (nk_end is due)
        bool pushed{false}; ///< the frame's style pushes are due to be popped
        bool shown{false};  ///< the client area is to be built
        struct nk_rect bounds{};
    };

    /// Where a frame lives: a top-level window's is the viewport; a child window's, its area
    struct frame_space {
        struct nk_rect area{0, 0, 1.0e6f, 1.0e6f}; ///< where it moves, what it fills maximized (state coordinates)
        struct nk_vec2 origin{0, 0};               ///< the state coordinates' origin on the screen
        nk_hash owner{0};                          ///< whose frames it snaps to: 0 the top-level ones, else an area's
        nkx::optional<nkx::rect> clip{};           ///< the outline's clip on the screen (default: none)
        nkx::optional<nkx::rect> menu_bar{};       ///< maximized, its controls go in this bar (a child's)
        nkx::optional<nkx::rect> fill{};           ///< what it fills maximized (default: `area`; a window's work area)
    };

    /**
     * One frame's behaviour, whatever holds it: its layout for the state now, its caption buttons, its move
     * and size drags and keyboard moves, the cursor, Alt+F4, its system menu. The adapter around it (a top-level
     * window's: nk_begin, the frame's style; a child's: a panel in an area) begins what holds the frame and paints it.
     */
    /// The painter's layout for the view's mode: an icon's, a maximized child's bar controls', or a frame's
    [[nodiscard]] frame_layout lay_out_frame(const window_painter& painter, const frame_view& v, const resolved_theme& t);
    /// The painter's drawing for the view's mode, as lay_out_frame chooses
    void paint_frame(const window_painter& painter, const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                     const resolved_theme& t);

    class frame_run {
        public:
            /// `key`: the frame's identity in the window tracker (a window's name, a child's key); `space`: where
            /// it is (the state's bounds are in its coordinates). Clears the state's one-frame events
            frame_run(context& ui, std::string_view name, window_state& state, const window_options& options,
                      nk_hash key, const frame_space& space);
            /// Sets the state's show_changed: `show` isn't what it was when the frame began (unless the frame's owner
            /// sets it: an MDI area, when it ends)
            ~frame_run();
            frame_run(const frame_run&) = delete;
            frame_run& operator=(const frame_run&) = delete;

            /// The frame's layout for its state now (in `view`): maximized, the space (or the options' area);
            /// collapsed, the caption and the bottom border
            void lay_out();
            /// A caption button's action (close, minimize, maximize)
            void act(frame_part p);
            /**
             * The mouse and the keys on a frame that has had input (an existing window): its drag goes on, a press
             * on a part starts one (`activate` makes it the active one then), the cursor, the hovered and pressed
             * parts, Alt+F4 when `active()` says so (asked after a press could activate it). `over`: something above
             * it covers the mouse. `blocked`: a modal is over it (its drag is cancelled)
             */
            void input(bool over, bool blocked, const std::function<bool()>& active,
                       const std::function<void()>& activate);
            /// The system menu at the system box (unless the application has its own); `window`: the Nuklear
            /// window's name, a keyboard move's key
            void system_menu(nk_hash window);
            /// The keys that close it when active (and its system menu's Close says): a window's Alt+F4, a child's
            /// Ctrl+F4
            void set_close_key(const keys& k, std::string_view label) {
                m_close_key = k;
                m_close_label = label;
            }
            /// The group its system menu's title joins (a maximized child's: the menu bar's)
            void set_menu_group(std::string_view group) { m_menu_group = group; }
            /// Its system menu is open (the application's: lit), from the box or an icon: view.system_menu_open
            [[nodiscard]] bool system_menu_open() const;
            /// The frame's bounds now in the state's coordinates
            [[nodiscard]] struct nk_rect local() const noexcept;

            frame_view view{};
            frame_layout layout{};
            float caption_h{0}; ///< the caption's height (a move keeps it reachable)
            bool took_press{false}; ///< a press this frame was the frame's (its body doesn't see it)
            bool child_menu{false}; ///< its system menu is a child's: it has Next (Ctrl+F6)
            bool next_chosen{false}; ///< its system menu's Next was chosen (the adapter acts on it)
            bool next_enabled{true}; ///< there is a next child (two shown at least)
            bool sets_show_changed{true}; ///< false: the owner sets show_changed (an MDI child's area)
            std::string sys_title;

        private:
            context& m_ui;
            nk_context* m_ctx;
            resolved_theme m_theme; ///< resolved once for the frame's layouts
            window_state& m_state;
            show_state m_show_before;
            const window_options& m_options;
            nk_hash m_key;
            frame_space m_space;
            keys m_close_key{"Alt+F4"};
            std::string_view m_close_label{"Alt+F4"};
            std::string_view m_menu_group{};

            /// The bounds a drag gives, in the state (a move keeps the size: a collapsed frame's is its caption's)
            void place(struct nk_rect r, bool move) noexcept;
    };

    /// How the `bool& open` form builds a window
    enum class open_form : std::uint8_t {
        none,     ///< not that form, or open as it was
        closed,   ///< hidden by its flag: not a window of window_list's
        reopened, ///< shown again by its flag: as a new window, active and on top, with its initial focus
    };

    /// Runs the frame's behavior and begins its Nuklear window (with the frame drawn): the top-level adapter
    [[nodiscard]] frame_begin begin_window_frame(context& ui, std::string_view name, window_state& state,
                                                 const window_options& options, open_form form = open_form::none);
    void end_window_frame(context& ui, const frame_begin& begun);
}
