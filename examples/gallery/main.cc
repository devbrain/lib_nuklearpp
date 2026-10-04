/**
 * @file main.cc
 * @brief Widget gallery: Nuklear's official demos (demo/common, v4.13.3) ported to nuklearpp
 *
 * - "Overview" (overview.c): the sections follow overview.c, all of them ported.
 * - "Canvas" (canvas.c): every nk::canvas shape in one nk::custom_widget.
 * - "Calculator" (calculator.c): the four-function calculator, its state in a struct instead of statics.
 * - "Button Demo" and "Basic Demo" (example/extended.c): images in menus, buttons, combos, context menus and a
 *   pie menu; the icons are loaded from the fetched Nuklear sources with nk::sdl3::texture.
 * - "File Browser" (file_browser.c): std::filesystem listings, with the same icons.
 * - "Node Editor" (node_editor.c): nodes are groups placed in an nk::space, dragged by their title bar (an
 *   nk::custom_widget), linked by dragging from an output connector to an input; right-click for the menu,
 *   middle-drag to pan.
 *
 * Overview's Window section also picks one of style.c's themes (nk::set_theme) for all windows.
 * Canvas, Calculator and Node Editor close with their close button; Overview's Window section reopens them.
 */

#define SDL_MAIN_USE_CALLBACKS 1
#include <nuklearpp/backend/sdl3_main.hh>

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/backend/sdl3.hh>

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
    enum class option { a, b, c };
    enum class menu_section { none, file, edit, view, chart };
    enum class color_mode { rgb, hsv };

    constexpr std::array<const char*, 5> weapons{"Fist", "Pistol", "Shotgun", "Plasma", "BFG"};

    /// The angle step of overview.c's sine and cosine charts: 32 points over a full turn
    constexpr float chart_step = 2.0f * 3.141592654f / 32.0f;

    [[nodiscard]] float sine_at(std::size_t i) { return std::sin(static_cast<float>(i) * chart_step); }
    [[nodiscard]] float cosine_at(std::size_t i) { return std::cos(static_cast<float>(i) * chart_step); }
    [[nodiscard]] float abs_sine_at(std::size_t i) { return std::abs(sine_at(i)); }
    [[nodiscard]] float abs_cosine_at(std::size_t i) { return std::abs(cosine_at(i)); }

    // Node editor (node_editor.c)
    struct node {
        int id;
        std::string key;  ///< the group's identity: unique, unlike the names
        std::string name; ///< shown in the title bar
        struct nk_rect bounds; ///< in editor coordinates (before panning)
        struct nk_color color;
        int inputs;
        int outputs;
    };

    struct node_link {
        int from_node;
        int from_slot; ///< an output of from_node
        int to_node;
        int to_slot;   ///< an input of to_node
    };

    struct connector {
        int node;
        int slot;
    };

    struct node_editor_state {
        std::vector<node> nodes; ///< in drawing order: the last one is on top
        std::vector<node_link> links{{0, 0, 2, 0}, {1, 0, 2, 1}};
        int next_id{0};
        bool show_grid{true};
        struct nk_vec2 panning{0, 0};
        int dragging{-1};                ///< the node dragged by its title bar
        std::optional<connector> linking; ///< the output a link is being dragged from

        node_editor_state() {
            add("Source", nk_rect(40, 10, 180, 220), nk_rgb(255, 0, 0), 0, 1);
            add("Source", nk_rect(40, 260, 180, 220), nk_rgb(0, 255, 0), 0, 1);
            add("Combine", nk_rect(400, 100, 180, 220), nk_rgb(0, 0, 255), 2, 2);
        }

        void add(const char* name, struct nk_rect bounds, struct nk_color color, int inputs, int outputs) {
            const int id = next_id++;
            nodes.push_back({id, "node" + std::to_string(id), name, bounds, color, inputs, outputs});
        }

        [[nodiscard]] const node* find(int id) const {
            const auto it = std::ranges::find(nodes, id, &node::id);
            return it == nodes.end() ? nullptr : &*it;
        }
    };

    // Calculator (calculator.c): two operands and the pending operator
    struct calculator_state {
        double a{0};
        double b{0};
        bool editing_b{false}; ///< digits go to b (after an operator), else to a
        bool op_pressed{false}; ///< an operator was the last key
        char op{0};             ///< the pending operator, 0 for none
        std::string display{"0.00"};

        [[nodiscard]] double& current() { return editing_b ? b : a; }

        void press(char key) {
            if (key >= '0' && key <= '9') {
                current() = current() * 10.0 + (key - '0');
                op_pressed = false;
            } else if (key == 'C') {
                *this = calculator_state{};
            } else if (key == '=') {
                const char pending = op;
                op = 0;
                solve(pending);
            } else { // + - * /
                const char pending = op;
                bool chained = false;
                if (!op_pressed) {
                    chained = editing_b; // a second operator applies the first one
                    editing_b = true;
                }
                op = key;
                op_pressed = true;
                if (chained) {
                    solve(pending);
                }
            }
        }

        void solve(char pending) {
            switch (pending) {
                case '+': a += b; break;
                case '-': a -= b; break;
                case '*': a *= b; break;
                case '/': a /= b; break;
                default: break;
            }
            editing_b = op_pressed;
            b = 0;
            op_pressed = false;
        }
    };

    // Images of example/extended.c, loaded once the renderer exists
    struct extended_media {
        nk::sdl3::texture unchecked, checked, rocket, cloud, pen, play, pause, stop, prev, next, tools, dir, copy,
            convert, del, edit;
        nk::sdl3::texture home, desktop, computer, default_file, text_file, music_file, font_file, img_file,
            movie_file; ///< file_browser.c
        std::array<nk::sdl3::texture, 9> images;
        std::array<nk::sdl3::texture, 6> menu;
        std::string error; ///< why loading failed (the first file that failed), empty when all loaded

        [[nodiscard]] bool ready() const { return error.empty(); }

        void load(SDL_Renderer* renderer) {
            const std::filesystem::path root = NUKLEARPP_NUKLEAR_EXAMPLE_DIR;
            const auto file = [&](nk::sdl3::texture& texture, const std::filesystem::path& path) {
                if (!error.empty()) {
                    return;
                }
                if (auto loaded = nk::sdl3::texture::load(renderer, (root / path).string())) {
                    texture = std::move(*loaded);
                } else {
                    error = loaded.error();
                }
            };
            const std::pair<nk::sdl3::texture*, const char*> icons[] = {
                {&unchecked, "unchecked"}, {&checked, "checked"}, {&rocket, "rocket"}, {&cloud, "cloud"},
                {&pen, "pen"}, {&play, "play"}, {&pause, "pause"}, {&stop, "stop"}, {&prev, "prev"},
                {&next, "next"}, {&tools, "tools"}, {&dir, "directory"}, {&copy, "copy"}, {&convert, "export"},
                {&del, "delete"}, {&edit, "edit"}, {&menu[0], "home"}, {&menu[1], "phone"}, {&menu[2], "plane"},
                {&menu[3], "wifi"}, {&menu[4], "settings"}, {&menu[5], "volume"},
                {&home, "home"}, {&desktop, "desktop"}, {&computer, "computer"}, {&default_file, "default"},
                {&text_file, "text"}, {&music_file, "music"}, {&font_file, "font"}, {&img_file, "img"},
                {&movie_file, "movie"},
            };
            for (const auto& [texture, name] : icons) {
                file(*texture, std::filesystem::path("icon") / (std::string(name) + ".png"));
            }
            for (std::size_t i = 0; i < images.size(); ++i) {
                file(images[i], std::filesystem::path("images") / ("image" + std::to_string(i + 1) + ".png"));
            }
        }
    };

    // Button Demo and Basic Demo (extended.c)
    struct extended_state {
        int option{1};
        std::array<bool, 3> toggles{true, false, true};
        std::string last_action{"(none)"};

        bool image_active{false};
        std::size_t selected_image{3};
        std::size_t selected_item{0};
        std::size_t selected_icon{0};
        bool check0{true};
        bool check1{false};
        std::size_t progress{80};
        bool piemenu_active{false};
        struct nk_vec2 piemenu_pos{0, 0};
        std::optional<int> piemenu_picked;
    };

    // File Browser (file_browser.c)
    struct file_browser_state {
        std::filesystem::path home;
        std::filesystem::path desktop;
        std::filesystem::path directory;
        std::vector<std::string> directories; ///< names in `directory`, sorted ignoring case
        std::vector<std::string> files;
        std::filesystem::path selected;       ///< the file clicked last
        std::string status;

        file_browser_state() {
            const char* env = std::getenv("HOME");
            if (env == nullptr) {
                env = std::getenv("USERPROFILE");
            }
            home = env != nullptr ? std::filesystem::path(env) : std::filesystem::current_path();
            desktop = home / "Desktop";
            open(home);
        }

        /// Lists `path`; unreadable entries (or a directory that can't be read) are left out
        void open(const std::filesystem::path& path) {
            directory = path;
            directories.clear();
            files.clear();
            std::error_code error;
            std::filesystem::directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied,
                                                   error);
            for (; !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
                std::error_code type_error;
                (it->is_directory(type_error) ? directories : files).push_back(it->path().filename().string());
            }
            status = error ? "Can't read " + path.string() + ": " + error.message() : std::string{};
            const auto by_name = [](const std::string& a, const std::string& b) {
                return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
                    return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
                });
            };
            std::ranges::sort(directories, by_name);
            std::ranges::sort(files, by_name);
        }
    };

    struct AppState {
        SDL_Window* window{nullptr};
        SDL_Renderer* renderer{nullptr};
        struct nk_context* ctx{nullptr}; // owned by the SDL3 backend (nk_sdl_init / nk_sdl_shutdown)
        std::unique_ptr<nk::sdl3::system_cursors> cursors; ///< I-beam, move and resize cursors where Nuklear asks
        struct nk_colorf background{0.10f, 0.18f, 0.24f, 1.0f};

        node_editor_state node_editor;
        calculator_state calculator;
        extended_media media;
        extended_state extended;
        file_browser_state browser;
        bool show_file_browser{false};
        bool show_button_demo{false};
        bool show_basic_demo{false};
        nk::theme theme{nk::theme::standard};

        // Layout / List View (not in overview.c)
        std::size_t list_view_selected{0};
        std::pair<std::size_t, std::size_t> list_view_shown{0, 0}; ///< first row and count built last frame
        std::string list_view_status{"Double-click or right-click a row"};
        bool show_canvas{true};
        bool show_calculator{true};
        bool show_node_editor{true};

        // Menubar
        bool show_menu{true};
        bool show_app_about{false};
        std::size_t menu_prog{40};
        int menu_slider{10};
        bool menu_check{true};
        menu_section advanced{menu_section::none};
        std::size_t mprog{60};
        int mslider{10};
        bool mcheck{true};

        // Popup
        std::size_t context_prog{40};
        int context_slider{10};
        std::array<bool, 4> context_select{};
        struct nk_color color{255, 0, 0, 255};
        bool popup_active{false};
        double magic_time{0.0};
        nk::tooltip_anchor custom_anchor{nk::tooltip_anchor::top_left};
        struct nk_vec2 custom_offset{0, 0};
        std::string custom_text{"you can customize this!"};

        // Window
        nk::flags<nk::window_flags> window_flags = nk::window_flags::title | nk::window_flags::border |
                                                   nk::window_flags::scalable | nk::window_flags::movable |
                                                   nk::window_flags::minimizable |
                                                   nk::window_flags::scroll_auto_hide;
        bool disable_widgets{false};

        // Widgets / Basic
        bool check_left_left{false};
        bool check_left_right{false};
        bool check_right_left{false};
        bool check_right_right{false};
        option option_left{option::a};
        option option_right{option::a};
        int int_slider{5};
        float float_slider{2.5f};
        int int_knob{5};
        float float_knob{2.5f};
        std::size_t prog_value{40};
        float property_float{2};
        int property_int{10};
        int property_neg{10};
        float range_float_min{0};
        float range_float_max{100};
        float range_float_value{50};
        int range_int_min{0};
        int range_int_value{2048};
        int range_int_max{4096};
        int range_int_value_hidden{2048};

        // Widgets / Combo
        int current_weapon{0};
        struct nk_color combo_color{130, 50, 50, 255};
        struct nk_colorf combo_color2{0.509f, 0.705f, 0.2f, 1.0f};
        color_mode combo_color_mode{color_mode::rgb};
        std::size_t prog_a{20}, prog_b{40}, prog_c{10}, prog_d{90};
        std::array<bool, 5> check_values{};
        std::array<float, 3> position{};
        float chart_selection{8.0f};
        bool time_selected{false};
        bool date_selected{false};
        std::tm sel_time{};
        std::tm sel_date{};

        // Chart
        bool show_markers{true};
        std::optional<std::size_t> line_index{};
        std::optional<std::size_t> column_index{};

        // Widgets / Input
        std::array<std::string, 6> input_texts{};
        std::string password;
        std::string field;
        std::string field2;
        std::string box;
        std::string submit;

        // Widgets / Inactive
        bool inactive{true};

        // Widgets / Selectable
        std::array<bool, 4> list_selected{false, false, true, false};
        std::array<bool, 16> grid_selected{true, false, false, false, false, true, false, false,
                                           false, false, true, false, false, false, false, true};

        // Layout / Group
        bool group_titlebar{false};
        bool group_border{true};
        bool group_no_scrollbar{false};
        int group_width{320};
        int group_height{200};
        std::array<bool, 16> group_selected{};

        // Layout / Tree
        bool root_selected{false};
        std::array<bool, 8> tree_selected{};
        std::array<bool, 4> node_selected{};

        // Layout / Notebook
        std::size_t current_tab{0};

        // Layout / Complex
        std::array<bool, 32> complex_left{};
        std::array<bool, 4> complex_top{};
        std::array<bool, 4> complex_center{};
        std::array<bool, 4> complex_bottom{};

        // Layout / Splitter
        float vertical_a{100}, vertical_b{100}, vertical_c{100};
        float horizontal_a{100}, horizontal_b{100}, horizontal_c{100};
    };

    std::string zero_padded(int value, std::size_t width) {
        std::string text = std::to_string(value);
        if (text.size() < width) {
            text.insert(0, width - text.size(), '0');
        }
        return text;
    }

    void six_buttons(nk::context_ref ctx) {
        for (const char* name : {"#FFAA", "#FFBB", "#FFCC", "#FFDD", "#FFEE", "#FFFF"}) {
            (void)nk::button(ctx, name);
        }
    }

    // =========================================================================
    // Menubar
    // =========================================================================

    /// One section of the ADVANCED menu's accordion: open while it is the current section
    template<typename Body>
    void accordion_section(nk::context_ref ctx, menu_section& current, menu_section section, const char* title,
                           Body&& body) {
        bool open = current == section;
        nk_tree_state(ctx, nk::tree_kind::tab, open, title) {
            current = section;
            body();
        }
        if (!open && current == section) {
            current = menu_section::none;
        }
    }

    void menubar(nk::context_ref ctx, AppState& app) {
        if (!app.show_menu) {
            return;
        }
        nk_menubar(ctx) {
            nk_row(ctx, 25, nk::px(45), nk::px(80), nk::px(70), nk::px(70), nk::px(70)) {
                nk_menu(ctx, "MENU", {120, 200}) {
                    nk_grid(ctx, 25, 1) {
                        if (nk::menu_item(ctx, "Hide")) {
                            app.show_menu = false;
                        }
                        if (nk::menu_item(ctx, "About")) {
                            app.show_app_about = true;
                        }
                        nk::progress(ctx, {.editable = true}, app.menu_prog, 100);
                        nk::slider(ctx, app.menu_slider, 0, 16, 1);
                        nk::checkbox(ctx, app.menu_check, "check");
                    }
                }

                nk_menu(ctx, "ADVANCED", {200, 600}) {
                    auto items = [&ctx](std::initializer_list<const char*> names) {
                        nk_grid(ctx, 0, 1) {
                            for (const char* name : names) {
                                (void)nk::menu_item(ctx, name);
                            }
                        }
                    };
                    accordion_section(ctx, app.advanced, menu_section::file, "FILE", [&] {
                        items({"New", "Open", "Save", "Close", "Exit"});
                    });
                    accordion_section(ctx, app.advanced, menu_section::edit, "EDIT", [&] {
                        items({"Copy", "Delete", "Cut", "Paste"});
                    });
                    accordion_section(ctx, app.advanced, menu_section::view, "VIEW", [&] {
                        items({"About", "Options", "Customize"});
                    });
                    accordion_section(ctx, app.advanced, menu_section::chart, "CHART", [&] {
                        static constexpr std::array values{26.0f, 13.0f, 30.0f, 15.0f, 25.0f, 10.0f,
                                                           20.0f, 40.0f, 12.0f, 8.0f, 22.0f, 28.0f};
                        nk_row(ctx, 150, 1) {
                            nk::chart(ctx, nk::columns(values, {.min = 0, .max = 50}));
                        }
                    });
                }

                nk::progress(ctx, {.editable = true}, app.mprog, 100);
                nk::slider(ctx, app.mslider, 0, 16, 1);
                nk::checkbox(ctx, app.mcheck, "check");
            }
        }
    }

    void about_popup(nk::context_ref ctx, AppState& app) {
        const nk::popup_options options{.flags = nk::popup_flags::title | nk::popup_flags::closable};
        nk_popup(ctx, options, app.show_app_about, "About", {20, 100, 300, 190}) {
            nk_grid(ctx, 20, 1) {
                nk::label(ctx, "Nuklear");
                nk::label(ctx, "By Micha Mettke");
                nk::label(ctx, "nuklear is licensed under the public domain License.");
            }
        }
    }

    // =========================================================================
    // Window
    // =========================================================================

    void window_section(nk::context_ref ctx, AppState& app) {
        using nk::window_flags;
        nk_tree(ctx, nk::tree_kind::tab, "Window") {
            nk_grid(ctx, 30, 2) {
                nk::checkbox(ctx, app.show_menu, "Menu");
                nk::checkbox(ctx, app.window_flags, window_flags::title, "Titlebar");
                nk::checkbox(ctx, app.window_flags, window_flags::border, "Border");
                nk::checkbox(ctx, app.window_flags, window_flags::scalable, "Resizable");
                nk::checkbox(ctx, app.window_flags, window_flags::movable, "Movable");
                nk::checkbox(ctx, app.window_flags, window_flags::no_scrollbar, "No Scrollbar");
                nk::checkbox(ctx, app.window_flags, window_flags::minimizable, "Minimizable");
                nk::checkbox(ctx, app.window_flags, window_flags::scale_left, "Scale Left");
                nk::checkbox(ctx, app.disable_widgets, "Disable widgets");
            }
            nk_row(ctx, 20, 1) {
                nk::label(ctx, "Demo windows:");
            }
            nk_grid(ctx, 30, 3) {
                nk::checkbox(ctx, app.show_canvas, "Canvas");
                nk::checkbox(ctx, app.show_calculator, "Calculator");
                nk::checkbox(ctx, app.show_node_editor, "Node Editor");
                nk::checkbox(ctx, app.show_button_demo, "Button Demo");
                nk::checkbox(ctx, app.show_basic_demo, "Basic Demo");
                nk::checkbox(ctx, app.show_file_browser, "File Browser");
            }
            // style.c's themes, for every window (a theme rebuilds the whole style, so no overrides are active here)
            nk_row(ctx, 25, nk::px(60), nk::fill) {
                nk::label(ctx, "Theme:");
                using nk::theme;
                if (nk::combo(ctx, {.size = {200, 300}}, app.theme, {
                        {theme::standard, "Standard"}, {theme::white, "White"}, {theme::red, "Red"},
                        {theme::blue, "Blue"}, {theme::dark, "Dark"}, {theme::dracula, "Dracula"},
                        {theme::catppuccin_latte, "Catppuccin Latte"},
                        {theme::catppuccin_frappe, "Catppuccin Frappe"},
                        {theme::catppuccin_macchiato, "Catppuccin Macchiato"},
                        {theme::catppuccin_mocha, "Catppuccin Mocha"},
                    })) {
                    nk::set_theme(ctx, app.theme);
                }
            }
        }
    }

    // =========================================================================
    // Widgets
    // =========================================================================

    void text_section(nk::context_ref ctx) {
        nk_tree(ctx, nk::tree_kind::node, "Text") {
            nk_grid(ctx, 20, 1) {
                nk::label(ctx, "Label aligned left");
                nk::label(ctx, {.align = nk::align::center | nk::align::middle}, "Label aligned centered");
                nk::label(ctx, {.align = nk::align::right}, "Label aligned right");
                nk::label(ctx, {.color = nk_rgb(0, 0, 255)}, "Blue text");
                nk::label(ctx, {.color = nk_rgb(255, 255, 0)}, "Yellow text");
                nk::label(ctx, {.align = nk::align::right}, std::string_view("Text without /0 terminator", 15));
            }
            nk_row(ctx, 100, 1, 200.0f) {
                nk::label_wrap(ctx, "This is a very long line to hopefully get this text to be wrapped into "
                                    "multiple lines to show line wrapping");
            }
            nk_row(ctx, 100, 1) {
                nk::label_wrap(ctx, "This is another long text to show dynamic window changes on multiline text");
            }
        }
    }

    void button_section(nk::context_ref ctx) {
        nk_tree(ctx, nk::tree_kind::node, "Button") {
            nk_row(ctx, 30, 3, 100.0f) {
                if (nk::button(ctx, "Button")) {
                    SDL_Log("Button pressed!");
                }
                if (nk::button(ctx, {.repeat = true}, "Repeater")) {
                    SDL_Log("Repeater is being pressed!");
                }
                (void)nk::color_button(ctx, nk_rgb(0, 0, 255));
            }

            nk_grid(ctx, 25, 8, 25.0f) {
                using nk::symbol;
                for (const symbol s : {symbol::circle_solid, symbol::circle_outline, symbol::rect_solid,
                                       symbol::rect_outline, symbol::triangle_up, symbol::triangle_up_outline,
                                       symbol::triangle_down, symbol::triangle_down_outline, symbol::triangle_left,
                                       symbol::triangle_left_outline, symbol::triangle_right,
                                       symbol::triangle_right_outline}) {
                    (void)nk::button(ctx, s);
                }
            }

            nk_row(ctx, 30, 2, 100.0f) {
                (void)nk::button(ctx, nk::symbol::triangle_left, "prev");
                (void)nk::button(ctx, "next", nk::symbol::triangle_right);
            }
        }
    }

    void basic_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Basic") {
            nk_grid(ctx, 0, 1) {
                nk::checkbox(ctx, app.check_left_left, "CheckLeft TextLeft");
                nk::checkbox(ctx, {.align = nk::align::right}, app.check_left_right, "CheckLeft TextRight");
                nk::checkbox(ctx, {.box_right = true}, app.check_right_left, "CheckRight TextLeft");
                nk::checkbox(ctx, {.align = nk::align::right, .box_right = true}, app.check_right_right,
                             "CheckRight TextRight");
            }

            nk_row(ctx, 30, 3, 80.0f) {
                nk::radio(ctx, app.option_left, option::a, "optionA");
                nk::radio(ctx, app.option_left, option::b, "optionB");
                nk::radio(ctx, app.option_left, option::c, "optionC");
            }
            nk_row(ctx, 30, 3, 80.0f) {
                const nk::toggle_options right{.align = nk::align::right, .box_right = true};
                nk::radio(ctx, right, app.option_right, option::a, "optionA");
                nk::radio(ctx, right, app.option_right, option::b, "optionB");
                nk::radio(ctx, right, app.option_right, option::c, "optionC");
            }

            nk_grid(ctx, 30, nk::px(120), nk::px(150)) {
                nk::label(ctx, "Slider int");
                nk::slider(ctx, app.int_slider, 0, 10, 1);
                nk::label(ctx, "Slider float");
                nk::slider(ctx, app.float_slider, 0, 5, 0.5f);
                nk::label(ctx, "Progressbar: ", app.prog_value);
                nk::progress(ctx, {.editable = true}, app.prog_value, 100);
            }

            nk_grid(ctx, 40, nk::px(120), nk::px(150)) {
                const nk::knob_options knob{.zero = nk::heading::down, .dead_zone = 60.0f};
                nk::label(ctx, "Knob int: ", app.int_knob);
                nk::knob(ctx, knob, app.int_knob, 0, 10, 1);
                nk::label(ctx, "Knob float: ", nk::fixed(app.float_knob, 2));
                nk::knob(ctx, knob, app.float_knob, 0, 5, 0.5f);
            }

            nk_grid(ctx, 25, nk::px(120), nk::px(150)) {
                nk::label(ctx, "Property float:");
                nk::property(ctx, {.drag_speed = 0.2f}, "Float:", app.property_float, 0, 64, 0.1f);
                nk::label(ctx, "Property int:");
                nk::property(ctx, {.drag_speed = 1.0f}, "Int:", app.property_int, 0, 100, 1);
                nk::label(ctx, "Property neg:");
                nk::property(ctx, {.drag_speed = 1.0f}, "Neg:", app.property_neg, -10, 10, 1);
            }

            nk_row(ctx, 25, 1) {
                nk::label(ctx, "Range:");
            }
            nk_grid(ctx, 25, 3) {
                const nk::property_options slow{.drag_speed = 0.2f};
                nk::property(ctx, slow, "#min:", app.range_float_min, 0, app.range_float_max, 1.0f);
                nk::property(ctx, slow, "#float:", app.range_float_value, app.range_float_min, app.range_float_max, 1.0f);
                nk::property(ctx, slow, "#max:", app.range_float_max, app.range_float_min, 100, 1.0f);

                const nk::property_options fast{.drag_speed = 10.0f};
                nk::property(ctx, fast, "#min:", app.range_int_min, INT_MIN, app.range_int_max, 1);
                nk::property(ctx, fast, "#neg:", app.range_int_value, app.range_int_min, app.range_int_max, 1);
                nk::property(ctx, fast, "#max:", app.range_int_max, app.range_int_min, INT_MAX, 1);
            }

            nk_row(ctx, 2) {
                nk::label(ctx, "Hidden Label:");
                nk::property(ctx, {.drag_speed = 10.0f}, "##Hidden Label", app.range_int_value_hidden,
                             app.range_int_min, INT_MAX, 1);
            }
        }
    }

    /// A slider editing one byte of a color, after its label
    void color_slider(nk::context_ref ctx, const char* label, nk_byte& channel) {
        nk::label(ctx, label);
        int value = channel;
        if (nk::slider(ctx, value, 0, 255, 5)) {
            channel = static_cast<nk_byte>(value);
        }
    }

    void date_picker(nk::context_ref ctx, AppState& app) {
        static constexpr std::array<const char*, 12> months{"January", "February", "March", "April", "May", "June",
                                                            "July", "August", "September", "October", "November",
                                                            "December"};
        static constexpr std::array<const char*, 7> week_days{"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        static constexpr std::array<int, 12> month_days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

        std::tm& date = app.sel_date;
        const std::string header = zero_padded(date.tm_mday, 2) + "-" + zero_padded(date.tm_mon + 1, 2) + "-" +
                                   std::to_string(date.tm_year + 1900);
        nk_dropdown(ctx, {350, 400}, header) {
            app.date_selected = true;
            const int year = date.tm_year + 1900;
            const bool leap_year = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
            const auto month = static_cast<std::size_t>(date.tm_mon);
            const int days = month_days[month] + ((month == 1 && leap_year) ? 1 : 0);

            // Header: month and year between two arrows
            nk_row(ctx, 20, 3) {
                nk_width(ctx, nk::ratio(0.05f)) {
                    if (nk::button(ctx, nk::symbol::triangle_left)) {
                        if (date.tm_mon == 0) {
                            date.tm_mon = 11;
                            date.tm_year = std::max(0, date.tm_year - 1);
                        } else {
                            --date.tm_mon;
                        }
                    }
                }
                nk_width(ctx, nk::ratio(0.9f)) nk::label(ctx, {.align = nk::align::center | nk::align::middle}, months[month], " ", year);
                nk_width(ctx, nk::ratio(0.05f)) {
                    if (nk::button(ctx, nk::symbol::triangle_right)) {
                        if (date.tm_mon == 11) {
                            date.tm_mon = 0;
                            ++date.tm_year;
                        } else {
                            ++date.tm_mon;
                        }
                    }
                }
            }

            // The weekday of the 1st (good old formula)
            const int year_n = date.tm_mon < 2 ? year - 1 : year;
            const int y = year_n % 100;
            const int c = year_n / 100;
            const int m = static_cast<int>(2.6 * static_cast<double>(((date.tm_mon + 10) % 12) + 1) - 0.2);
            const int week_day = (((1 + m + y + y / 4 + c / 4 - 2 * c) % 7) + 7) % 7;

            nk_grid(ctx, 35, 7) {
                for (const char* name : week_days) {
                    nk::label(ctx, {.align = nk::align::center | nk::align::middle}, name);
                }
                if (week_day > 0) {
                    nk::spacing(ctx, week_day);
                }
                for (int day = 1; day <= days; ++day) {
                    if (nk::button(ctx, day)) {
                        date.tm_mday = day;
                        nk::menu_close(ctx);
                    }
                }
            }
        }
    }

    void combo_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Combo") {
            // Combos here are not only lists: a header shows a value, and a popup holds whatever changes it
            if (!app.time_selected || !app.date_selected) {
                // keep time and date current until the user picks one
                const std::time_t now = std::time(nullptr);
                const std::tm* local = std::localtime(&now);
                if (!app.time_selected) app.sel_time = *local;
                if (!app.date_selected) app.sel_date = *local;
            }

            nk_grid(ctx, 25, 1, 200.0f) {
                nk::combo(ctx, {.size = {200, 200}, .item_height = 25}, app.current_weapon, weapons);

                // a color edited with sliders
                nk_dropdown(ctx, {200, 200}, app.combo_color) {
                    nk_grid(ctx, 30, nk::ratio(0.15f), nk::ratio(0.85f)) {
                        color_slider(ctx, "R:", app.combo_color.r);
                        color_slider(ctx, "G:", app.combo_color.g);
                        color_slider(ctx, "B:", app.combo_color.b);
                        color_slider(ctx, "A:", app.combo_color.a);
                    }
                }

                // a color edited with a color picker, as RGB or as HSV
                nk_dropdown(ctx, {200, 400}, app.combo_color2) {
                    nk_row(ctx, 120, 1) {
                        nk::color_picker(ctx, app.combo_color2);
                    }
                    nk_row(ctx, 25, 2) {
                        nk::radio(ctx, app.combo_color_mode, color_mode::rgb, "RGB");
                        nk::radio(ctx, app.combo_color_mode, color_mode::hsv, "HSV");
                    }
                    nk_grid(ctx, 25, 1) {
                        struct nk_colorf& color = app.combo_color2;
                        if (app.combo_color_mode == color_mode::rgb) {
                            const nk::property_options fine{.drag_speed = 0.005f};
                            nk::property(ctx, fine, "#R:", color.r, 0, 1, 0.01f);
                            nk::property(ctx, fine, "#G:", color.g, 0, 1, 0.01f);
                            nk::property(ctx, fine, "#B:", color.b, 0, 1, 0.01f);
                            nk::property(ctx, fine, "#A:", color.a, 0, 1, 0.01f);
                        } else {
                            std::array<float, 4> hsva{};
                            nk_colorf_hsva_fv(hsva.data(), color);
                            const nk::property_options coarse{.drag_speed = 0.05f};
                            nk::property(ctx, coarse, "#H:", hsva[0], 0, 1, 0.01f);
                            nk::property(ctx, coarse, "#S:", hsva[1], 0, 1, 0.01f);
                            nk::property(ctx, coarse, "#V:", hsva[2], 0, 1, 0.01f);
                            nk::property(ctx, coarse, "#A:", hsva[3], 0, 1, 0.01f);
                            color = nk_hsva_colorfv(hsva.data());
                        }
                    }
                }

                // progress bars, with their total in the header
                nk_dropdown(ctx, {200, 200}, app.prog_a + app.prog_b + app.prog_c + app.prog_d) {
                    nk_grid(ctx, 30, 1) {
                        for (std::size_t* p : {&app.prog_a, &app.prog_b, &app.prog_c, &app.prog_d}) {
                            nk::progress(ctx, {.editable = true}, *p, 100);
                        }
                    }
                }

                // checkboxes, with the number checked in the header
                std::size_t checked = 0;
                for (const bool value : app.check_values) {
                    checked += value ? 1 : 0;
                }
                nk_dropdown(ctx, {200, 200}, checked) {
                    nk_grid(ctx, 30, 1) {
                        for (std::size_t i = 0; i < 4; ++i) {
                            nk::checkbox(ctx, app.check_values[i], weapons[i]);
                        }
                    }
                }

                // a position, shown as text
                nk_dropdown(ctx, {200, 200}, nk::fixed(app.position[0], 2), ", ", nk::fixed(app.position[1], 2), ", ",
                            nk::fixed(app.position[2], 2)) {
                    nk_grid(ctx, 25, 1) {
                        const nk::property_options half{.drag_speed = 0.5f};
                        nk::property(ctx, half, "#X:", app.position[0], -1024, 1024, 1);
                        nk::property(ctx, half, "#Y:", app.position[1], -1024, 1024, 1);
                        nk::property(ctx, half, "#Z:", app.position[2], -1024, 1024, 1);
                    }
                }

                // a value picked from a chart
                nk_dropdown(ctx, {200, 250}, nk::fixed(app.chart_selection, 1)) {
                    static constexpr std::array values{26.0f, 13.0f, 30.0f, 15.0f, 25.0f, 10.0f, 20.0f,
                                                       40.0f, 12.0f, 8.0f, 22.0f, 28.0f, 5.0f};
                    nk_row(ctx, 150, 1) {
                        if (const auto r = nk::chart(ctx, nk::columns(values, {.min = 0, .max = 50}))) {
                            app.chart_selection = r.clicked->value;
                            nk::menu_close(ctx);
                        }
                    }
                }

                // time
                std::tm& time = app.sel_time;
                nk_dropdown(ctx, {200, 250}, zero_padded(time.tm_hour, 2), ":", zero_padded(time.tm_min, 2), ":",
                            zero_padded(time.tm_sec, 2)) {
                    app.time_selected = true;
                    nk_grid(ctx, 25, 1) {
                        const nk::property_options one{.drag_speed = 1.0f};
                        nk::property(ctx, one, "#S:", time.tm_sec, 0, 60, 1);
                        nk::property(ctx, one, "#M:", time.tm_min, 0, 60, 1);
                        nk::property(ctx, one, "#H:", time.tm_hour, 0, 23, 1);
                    }
                }

                // date: a calendar
                date_picker(ctx, app);
            }
        }
    }

    void input_section_widgets(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Input") {
            constexpr std::size_t field_length = 63;
            nk_grid(ctx, 25, nk::px(120), nk::px(150)) {
                const std::array<std::pair<const char*, nk_plugin_filter>, 6> fields{{
                    {"Default:", nk::filter::any}, {"Int:", nk::filter::decimal}, {"Float:", nk::filter::floating},
                    {"Hex:", nk::filter::hex}, {"Octal:", nk::filter::oct}, {"Binary:", nk::filter::binary},
                }};
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    nk::label(ctx, fields[i].first);
                    nk::edit(ctx, {.flags = nk::edit_simple, .filter = fields[i].second, .max_length = field_length},
                             app.input_texts[i]);
                }

                nk::label(ctx, "Password:");
                nk::edit(ctx, {.max_length = field_length, .password = true}, app.password);

                nk::label(ctx, "Field:");
                nk::edit(ctx, {.max_length = field_length}, app.field);

                nk::label(ctx, "Field 2:");
                nk::edit(ctx, {.flags = nk::edit_flags::selectable | nk::edit_flags::clipboard,
                               .max_length = field_length}, app.field2);

                nk::label(ctx, "Box:");
            }
            nk_row(ctx, 180, 1, 278.0f) {
                nk::edit(ctx, {.flags = nk::edit_box, .max_length = 511}, app.box);
            }

            nk_row(ctx, 25, nk::px(120), nk::px(150)) {
                const auto submit = nk::edit(ctx, {.flags = nk::edit_field | nk::edit_flags::commit_on_enter,
                                                   .filter = nk::filter::ascii, .max_length = field_length},
                                             app.submit);
                if (nk::button(ctx, "Submit") || submit.committed) {
                    app.box += app.submit;
                    app.box += '\n';
                    app.submit.clear();
                }
            }
        }
    }

    void rule_section(nk::context_ref ctx) {
        nk_tree(ctx, nk::tree_kind::node, "Horizontal Rule") {
            nk_row(ctx, 12, 1) {
                nk::label(ctx, "Use this to subdivide spaces visually");
            }
            nk_row(ctx, 4, 1) {
                nk::rule(ctx, {.color = nk_rgb(255, 255, 255), .rounded = true});
            }
            nk_row(ctx, 75, 1) {
                nk::label_wrap(ctx, "Best used in 'Card'-like layouts, with a bigger title font on top. Takes on the "
                                    "size of the previous layout definition. Rounding optional.");
            }
        }
    }

    void inactive_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Inactive") {
            nk_row(ctx, 30, 1) {
                nk::checkbox(ctx, app.inactive, "Inactive");
            }
            nk_row(ctx, 30, 1, 80.0f) {
                nk_disabled(ctx, app.inactive) {
                    if (nk::button(ctx, "button")) {
                        SDL_Log("button pressed");
                    }
                }
            }
        }
    }

    void selectable_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Selectable") {
            nk_tree(ctx, nk::tree_kind::node, "List") {
                nk_grid(ctx, 18, 1, 100.0f) {
                    nk::selectable(ctx, app.list_selected[0], "Selectable");
                    nk::selectable(ctx, app.list_selected[1], "Selectable");
                    nk::label(ctx, "Not Selectable");
                    nk::selectable(ctx, app.list_selected[2], "Selectable");
                    nk::selectable(ctx, app.list_selected[3], "Selectable");
                }
            }
            nk_tree(ctx, nk::tree_kind::node, "Grid") {
                nk_grid(ctx, 50, 4, 50.0f) {
                    auto& cells = app.grid_selected;
                    for (std::size_t i = 0; i < cells.size(); ++i) {
                        if (nk::selectable(ctx, {.align = nk::align::center | nk::align::middle}, cells[i], "Z")) {
                            const std::size_t x = i % 4;
                            const std::size_t y = i / 4;
                            if (x > 0) cells[i - 1] = !cells[i - 1];
                            if (x < 3) cells[i + 1] = !cells[i + 1];
                            if (y > 0) cells[i - 4] = !cells[i - 4];
                            if (y < 3) cells[i + 4] = !cells[i + 4];
                        }
                    }
                }
            }
        }
    }

    void widgets_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::tab, "Widgets") {
            text_section(ctx);
            button_section(ctx);
            basic_section(ctx, app);
            inactive_section(ctx, app);
            selectable_section(ctx, app);
            combo_section(ctx, app);
            input_section_widgets(ctx, app);
            rule_section(ctx);
        }
    }

    // =========================================================================
    // Chart
    // =========================================================================

    void chart_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::tab, "Chart") {
            // Two simple charts, lines and columns; a value under the mouse shows in a tooltip, a click selects it
            nk_row(ctx, 15, 1) {
                nk::checkbox(ctx, app.show_markers, "Show markers");
            }
            const nk::chart_options options{.markers = app.show_markers};
            const nk::series_options unit{.min = -1, .max = 1};

            // line chart
            nk_row(ctx, 100, 1) {
                const auto r = nk::chart(ctx, options, nk::lines(32, cosine_at, unit));
                if (r.hovered) {
                    nk::tooltip(ctx, "Value: ", nk::fixed(r.hovered->value, 2));
                }
                if (r) {
                    app.line_index = r.clicked->index;
                }
            }
            if (app.line_index) {
                nk_row(ctx, 20, 1) {
                    nk::label(ctx, "Selected value: ", nk::fixed(cosine_at(*app.line_index), 2));
                }
            }

            // column chart
            nk_row(ctx, 100, 1) {
                const auto r = nk::chart(ctx, options, nk::columns(32, abs_sine_at, {.min = 0, .max = 1}));
                if (r.hovered) {
                    nk::tooltip(ctx, "Value: ", nk::fixed(r.hovered->value, 2));
                }
                if (r) {
                    app.column_index = r.clicked->index;
                }
            }
            if (app.column_index) {
                nk_row(ctx, 20, 1) {
                    nk::label(ctx, "Selected value: ", nk::fixed(abs_sine_at(*app.column_index), 2));
                }
            }

            // mixed chart
            nk_row(ctx, 100, 1) {
                nk::chart(ctx, options, nk::columns(32, abs_sine_at, {.min = 0, .max = 1}),
                          nk::lines(32, cosine_at, unit), nk::lines(32, sine_at, unit));
            }

            // mixed colored chart
            nk_row(ctx, 100, 1) {
                nk::chart(ctx, options,
                          nk::lines(32, abs_sine_at, {.min = 0, .max = 1, .color = nk_rgb(255, 0, 0),
                                                      .highlight = nk_rgb(150, 0, 0)}),
                          nk::lines(32, cosine_at, {.min = -1, .max = 1, .color = nk_rgb(0, 0, 255),
                                                    .highlight = nk_rgb(0, 0, 150)}),
                          nk::lines(32, sine_at, {.min = -1, .max = 1, .color = nk_rgb(0, 255, 0),
                                                  .highlight = nk_rgb(0, 150, 0)}));
            }
        }
    }

    // =========================================================================
    // Popup
    // =========================================================================

    /// An int property editing one byte of a color
    void color_channel(nk::context_ref ctx, const char* name, nk_byte& channel) {
        int value = channel;
        if (nk::property(ctx, {.drag_speed = 1.0f}, name, value, 0, 255, 1)) {
            channel = static_cast<nk_byte>(value);
        }
    }

    void popup_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::tab, "Popup") {
            // Context menu
            struct nk_rect trigger{};
            nk_row(ctx, 30, 1, 200.0f) {
                trigger = nk::label(ctx, "Right click me for menu").bounds;
            }
            nk_context_menu(ctx, trigger, {100, 300}) {
                nk_grid(ctx, 25, 1) {
                    nk::checkbox(ctx, app.show_menu, "Menu");
                    nk::progress(ctx, {.editable = true}, app.context_prog, 100);
                    nk::slider(ctx, app.context_slider, 0, 16, 1);
                    if (nk::menu_item(ctx, {.align = nk::align::center | nk::align::middle}, "About")) {
                        app.show_app_about = true;
                    }
                    for (bool& selected : app.context_select) {
                        nk::selectable(ctx, selected, selected ? "Unselect" : "Select");
                    }
                }
            }

            // Color context menu
            nk_row(ctx, 30, nk::px(120), nk::px(50)) {
                nk::label(ctx, "Right Click here:");
                trigger = nk::color_button(ctx, app.color).bounds;
            }
            nk_context_menu(ctx, trigger, {350, 60}) {
                nk_grid(ctx, 30, 4) {
                    color_channel(ctx, "#r", app.color.r);
                    color_channel(ctx, "#g", app.color.g);
                    color_channel(ctx, "#b", app.color.b);
                    color_channel(ctx, "#a", app.color.a);
                }
            }

            // Popup
            nk_row(ctx, 30, nk::px(120), nk::px(50)) {
                nk::label(ctx, "Popup:");
                if (nk::button(ctx, "Popup")) {
                    app.popup_active = true;
                }
            }
            nk_popup(ctx, app.popup_active, "Error", {20, 100, 220, 90}) {
                nk_row(ctx, 25, 1) {
                    nk::label(ctx, "A terrible error as occurred");
                }
                nk_row(ctx, 25, 2) {
                    if (nk::button(ctx, "OK")) {
                        app.popup_active = false;
                    }
                    if (nk::button(ctx, "Cancel")) {
                        app.popup_active = false;
                    }
                }
            }

            // Tooltips
            nk_grid(ctx, 30, 1, 400.0f) {
                if (nk::label(ctx, "Hover for default tooltip").hovered) {
                    nk::tooltip(ctx, "This is a default tooltip");
                }
                if (nk::label(ctx, "Hover for Gnome-like tooltip").hovered) {
                    nk::tooltip(ctx, {.anchor = nk::tooltip_anchor::bottom_center, .offset = nk_vec2(0, -15)},
                                "Gnome bottom centers plus a -y offset");
                }
                if (nk::label(ctx, "Hover for a bottom left tooltip").hovered) {
                    nk::tooltip(ctx, {.anchor = nk::tooltip_anchor::bottom_left, .offset = nk_vec2(0, 0)},
                                "Bottom left positioning");
                }
                if (nk::label(ctx, "Hover for MAGIC!").hovered) {
                    constexpr double speed = 3.0;
                    constexpr double radius = 50.0;
                    const auto x = static_cast<float>(radius * std::cos(app.magic_time * speed));
                    const auto y = static_cast<float>(radius * std::sin(app.magic_time * speed));
                    nk::tooltip(ctx, {.anchor = nk::tooltip_anchor::middle_center, .offset = nk_vec2(x, y)}, "WOW!");
                    app.magic_time += static_cast<double>(ctx.native()->delta_time_seconds);
                }
                if (nk::label(ctx, "Hover for custom tooltip (you can customize it below)").hovered) {
                    nk::tooltip(ctx, {.anchor = app.custom_anchor, .offset = app.custom_offset}, app.custom_text);
                }
            }

            // Custom tooltip editor
            nk_row(ctx, 1, 1) {
                nk::rule(ctx, {.color = nk_rgb(255, 255, 255), .rounded = true});
            }
            nk_row(ctx, 30, 2) {
                nk::label(ctx, "custom tooltip text:");
                nk::edit(ctx, {.max_length = 63}, app.custom_text);
            }
            nk_row(ctx, 30, 1) {
                using nk::tooltip_anchor;
                nk::combo(ctx, {.size = {200, 200}, .item_height = 25}, app.custom_anchor, {
                    {tooltip_anchor::top_left, "TOP_LEFT"}, {tooltip_anchor::top_center, "TOP_CENTER"},
                    {tooltip_anchor::top_right, "TOP_RIGHT"}, {tooltip_anchor::middle_left, "MIDDLE_LEFT"},
                    {tooltip_anchor::middle_center, "MIDDLE_CENTER"}, {tooltip_anchor::middle_right, "MIDDLE_RIGHT"},
                    {tooltip_anchor::bottom_left, "BOTTOM_LEFT"}, {tooltip_anchor::bottom_center, "BOTTOM_CENTER"},
                    {tooltip_anchor::bottom_right, "BOTTOM_RIGHT"},
                });
            }
            nk_grid(ctx, 30, 2) {
                nk::label(ctx, "custom tooltip offset");
                nk::property(ctx, {.drag_speed = 0.5f}, "x", app.custom_offset.x, -100, 100, 5);
                nk::label(ctx, "custom tooltip offset");
                nk::property(ctx, {.drag_speed = 0.5f}, "y", app.custom_offset.y, -100, 100, 5);
            }
        }
    }

    // =========================================================================
    // Layout
    // =========================================================================

    void layout_widget_section(nk::context_ref ctx) {
        auto caption = [&ctx](const char* text) {
            nk_row(ctx, 30, 1) { nk::label(ctx, text); }
        };
        auto three_buttons = [&ctx] {
            for (int i = 0; i < 3; ++i) {
                (void)nk::button(ctx, "button");
            }
        };

        nk_tree(ctx, nk::tree_kind::node, "Widget") {
            caption("Dynamic fixed column layout with generated position and size:");
            nk_row(ctx, 30, 3) { three_buttons(); }

            caption("static fixed column layout with generated position and size:");
            nk_row(ctx, 30, 3, 100.0f) { three_buttons(); }

            caption("Dynamic array-based custom column layout with generated position and custom size:");
            nk_row(ctx, 30, nk::ratio(0.2f), nk::ratio(0.6f), nk::ratio(0.2f)) { three_buttons(); }

            caption("Static array-based custom column layout with generated position and custom size:");
            nk_row(ctx, 30, nk::px(100), nk::px(200), nk::px(50)) { three_buttons(); }

            caption("Dynamic immediate mode custom column layout with generated position and custom size:");
            nk_row(ctx, 30, 3) {
                nk_width(ctx, nk::ratio(0.2f)) (void)nk::button(ctx, "button");
                nk_width(ctx, nk::ratio(0.6f)) (void)nk::button(ctx, "button");
                nk_width(ctx, nk::ratio(0.2f)) (void)nk::button(ctx, "button");
            }

            caption("Static immediate mode custom column layout with generated position and custom size:");
            nk_row(ctx, 30, 3, 100.0f) {
                (void)nk::button(ctx, "button");
                nk_width(ctx, nk::px(200)) (void)nk::button(ctx, "button");
                nk_width(ctx, nk::px(50)) (void)nk::button(ctx, "button");
            }

            caption("Static free space with custom position and custom size:");
            nk_space(ctx, 60) {
                nk_at(ctx, nk_rect(100, 0, 100, 30)) (void)nk::button(ctx, "button");
                nk_at(ctx, nk_rect(0, 15, 100, 30)) (void)nk::button(ctx, "button");
                nk_at(ctx, nk_rect(200, 15, 100, 30)) (void)nk::button(ctx, "button");
                nk_at(ctx, nk_rect(100, 30, 100, 30)) (void)nk::button(ctx, "button");
            }

            caption("Row template:");
            nk_row(ctx, 30, nk::fill, nk::fill(80), nk::px(80)) { three_buttons(); }
        }
    }

    void layout_group_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Group") {
            nk_row(ctx, 30, 3) {
                nk::checkbox(ctx, app.group_titlebar, "Titlebar");
                nk::checkbox(ctx, app.group_border, "Border");
                nk::checkbox(ctx, app.group_no_scrollbar, "No Scrollbar");
            }

            nk_row(ctx, 22, nk::px(50), nk::px(130), nk::px(130)) {
                nk::label(ctx, "size:");
                nk::property(ctx, {.drag_speed = 1.0f}, "#Width:", app.group_width, 100, 500, 10);
                nk::property(ctx, {.drag_speed = 1.0f}, "#Height:", app.group_height, 100, 500, 10);
            }

            nk::flags<nk::group_flags> flags;
            if (app.group_border) flags |= nk::group_flags::border;
            if (app.group_no_scrollbar) flags |= nk::group_flags::no_scrollbar;
            if (app.group_titlebar) flags |= nk::group_flags::title;

            nk_row(ctx, static_cast<float>(app.group_height), 2, static_cast<float>(app.group_width)) {
                nk_group(ctx, "Group", flags) {
                    nk_grid(ctx, 18, 1, 100.0f) {
                        for (bool& selected : app.group_selected) {
                            nk::selectable(ctx, {.align = nk::align::center | nk::align::middle}, selected,
                                           selected ? "Selected" : "Unselected");
                        }
                    }
                }
            }
        }
    }

    void layout_tree_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "Tree") {
            bool root = app.root_selected;
            nk_tree_element(ctx, nk::tree_kind::node, root, "Root") {
                if (root != app.root_selected) {
                    app.root_selected = root;
                    app.tree_selected.fill(root);
                }
                bool node = app.tree_selected[0];
                nk_tree_element(ctx, nk::tree_kind::node, node, "Node") {
                    if (node != app.tree_selected[0]) {
                        app.tree_selected[0] = node;
                        app.node_selected.fill(node);
                    }
                    nk_grid(ctx, 18, 1, 120.0f) { // overview.c: 100 px, too narrow for the debug font
                        for (bool& selected : app.node_selected) {
                            nk::selectable(ctx, selected, nk::symbol::circle_solid,
                                           selected ? "Selected" : "Unselected");
                        }
                    }
                }
                nk_grid(ctx, 18, 1, 120.0f) { // overview.c: 100 px, too narrow for the debug font
                    for (std::size_t i = 1; i < app.tree_selected.size(); ++i) {
                        nk::selectable(ctx, app.tree_selected[i], nk::symbol::circle_solid,
                                       app.tree_selected[i] ? "Selected" : "Unselected");
                    }
                }
            }
        }
    }

    void layout_notebook_section(nk::context_ref ctx, AppState& app) {
        static constexpr std::array<const char*, 3> names{"Lines", "Columns", "Mixed"};

        nk_tree(ctx, nk::tree_kind::node, "Notebook") {
            auto& style = nk::style(ctx);
            const struct nk_vec2 spacing = style.window.spacing;

            // Tabs touch each other and the page below them; the page itself keeps the normal spacing
            nk::style_override no_spacing(style.window.spacing, nk_vec2(0, 0));

            // Header: square buttons that fit their text, the current one drawn as pressed
            {
                nk::style_override square(style.button.rounding, 0.0f);
                const struct nk_user_font* font = style.font;
                std::array<float, names.size()> widths{};
                for (std::size_t i = 0; i < names.size(); ++i) {
                    const int length = static_cast<int>(std::strlen(names[i]));
                    widths[i] = font->width(font->userdata, font->height, names[i], length) +
                                3 * style.button.padding.x;
                }
                nk_row(ctx, 20, nk::px(widths[0]), nk::px(widths[1]), nk::px(widths[2])) {
                    for (std::size_t i = 0; i < names.size(); ++i) {
                        nk::style_scope current;
                        current.set_if(app.current_tab == i, style.button.normal, style.button.active);
                        if (nk::button(ctx, names[i])) {
                            app.current_tab = i;
                        }
                    }
                }
            }

            // Page
            nk_row(ctx, 140, 1) {
                nk_group(ctx, "Notebook", nk::group_flags::border) {
                    nk::style_override normal_spacing(style.window.spacing, spacing);
                    const nk::series_options red{.min = 0, .max = 1, .color = nk_rgb(255, 0, 0),
                                                 .highlight = nk_rgb(150, 0, 0)};
                    const nk::series_options blue{.min = -1, .max = 1, .color = nk_rgb(0, 0, 255),
                                                  .highlight = nk_rgb(0, 0, 150)};
                    const nk::series_options green{.min = 0, .max = 1, .color = nk_rgb(0, 255, 0),
                                                   .highlight = nk_rgb(0, 150, 0)};
                    nk_row(ctx, 100, 1) {
                        switch (app.current_tab) {
                            case 0:
                                nk::chart(ctx, nk::lines(32, abs_sine_at, red), nk::lines(32, cosine_at, blue));
                                break;
                            case 1:
                                nk::chart(ctx, nk::columns(32, abs_sine_at, red));
                                break;
                            default:
                                nk::chart(ctx, nk::lines(32, abs_sine_at, red), nk::lines(32, abs_cosine_at, blue),
                                          nk::columns(32, abs_sine_at, green));
                                break;
                        }
                    }
                }
            }
        }
    }

    void layout_simple_section(nk::context_ref ctx) {
        nk_tree(ctx, nk::tree_kind::node, "Simple") {
            nk_row(ctx, 300, 2) {
                nk_group(ctx, "Group_Without_Border") {
                    nk_grid(ctx, 18, 1, 150.0f) {
                        for (int i = 0; i < 64; ++i) {
                            nk::label(ctx, failsafe::detail::hex(i, 2), ": scrollable region");
                        }
                    }
                }
                nk_group(ctx, "Group_With_Border", nk::group_flags::border) {
                    nk_grid(ctx, 25, 2) {
                        for (int i = 0; i < 64; ++i) {
                            (void)nk::button(ctx, zero_padded((((i % 7) * 10) ^ 32) + (64 + (i % 2) * 2), 8));
                        }
                    }
                }
            }
        }
    }

    void layout_complex_section(nk::context_ref ctx, AppState& app) {
        auto selectables = [&ctx](auto& selected) {
            nk_grid(ctx, 18, 1, 100.0f) {
                for (bool& s : selected) {
                    nk::selectable(ctx, {.align = nk::align::center | nk::align::middle}, s, s ? "Selected" : "Unselected");
                }
            }
        };
        auto buttons = [&ctx] {
            nk_grid(ctx, 25, 1) { six_buttons(ctx); }
        };
        constexpr auto border = nk::group_flags::border;

        nk_tree(ctx, nk::tree_kind::node, "Complex") {
            nk_space(ctx, 500) {
                nk_at(ctx, nk_rect(0, 0, 150, 500)) {
                    nk_group(ctx, "Group_left", border) { selectables(app.complex_left); }
                }
                nk_at(ctx, nk_rect(160, 0, 150, 240)) {
                    nk_group(ctx, "Group_top", border) { buttons(); }
                }
                nk_at(ctx, nk_rect(160, 250, 150, 250)) {
                    nk_group(ctx, "Group_buttom", border) { buttons(); }
                }
                nk_at(ctx, nk_rect(320, 0, 150, 150)) {
                    nk_group(ctx, "Group_right_top", border) { selectables(app.complex_top); }
                }
                nk_at(ctx, nk_rect(320, 160, 150, 150)) {
                    nk_group(ctx, "Group_right_center", border) { selectables(app.complex_center); }
                }
                nk_at(ctx, nk_rect(320, 320, 150, 150)) {
                    nk_group(ctx, "Group_right_bottom", border) { selectables(app.complex_bottom); }
                }
            }
        }
    }

    /// True while the left mouse button is held over `bounds` (or was over it last frame, so a fast drag holds)
    bool dragging(nk::context_ref ctx, struct nk_rect bounds) {
        const auto in = nk::input(ctx);
        return (in.hovering(bounds) || in.was_hovering(bounds)) &&
               in.down(nk::mouse_button::left);
    }

    /// Moves `delta` from `shrink` to `grow`, keeping both at least 10 pixels
    void move_size(float& grow, float& shrink, float delta) {
        const float total = grow + shrink;
        grow = NK_CLAMP(10.0f, grow + delta, total - 10.0f);
        shrink = total - grow;
    }

    void layout_splitter_section(nk::context_ref ctx, AppState& app) {
        constexpr auto tile = nk::group_flags::border | nk::group_flags::no_scrollbar;

        nk_tree(ctx, nk::tree_kind::node, "Splitter") {
            const float dx = nk::input(ctx).mouse_delta().x;
            const float dy = nk::input(ctx).mouse_delta().y;
            nk_grid(ctx, 20, 1, 320.0f) {
                nk::label(ctx, "Use slider and spinner to change tile size");
                nk::label(ctx, "Drag the space between tiles to change tile ratio");
            }

            nk_tree(ctx, nk::tree_kind::node, "Vertical") {
                float& a = app.vertical_a;
                float& b = app.vertical_b;
                float& c = app.vertical_c;
                nk_grid(ctx, 30, 2, 100.0f) {
                    nk::label(ctx, "left:");
                    nk::slider(ctx, a, 10, 200, 10);
                    nk::label(ctx, "middle:");
                    nk::slider(ctx, b, 10, 200, 10);
                    nk::label(ctx, "right:");
                    nk::slider(ctx, c, 10, 200, 10);
                }

                nk_row(ctx, 200, nk::px(a), nk::px(8), nk::px(b), nk::px(8), nk::px(c)) {
                    nk_group(ctx, "left", tile) { nk_grid(ctx, 25, 1) { six_buttons(ctx); } }
                    if (dragging(ctx, nk::next_widget_bounds(ctx))) {
                        move_size(a, b, dx);
                    }
                    nk::spacing(ctx); // the scaler
                    nk_group(ctx, "center", tile) { nk_grid(ctx, 25, 1) { six_buttons(ctx); } }
                    if (dragging(ctx, nk::next_widget_bounds(ctx))) {
                        move_size(b, c, dx);
                    }
                    nk::spacing(ctx);
                    nk_group(ctx, "right", tile) { nk_grid(ctx, 25, 1) { six_buttons(ctx); } }
                }
            }

            nk_tree(ctx, nk::tree_kind::node, "Horizontal") {
                float& a = app.horizontal_a;
                float& b = app.horizontal_b;
                float& c = app.horizontal_c;
                nk_grid(ctx, 30, 2, 100.0f) {
                    nk::label(ctx, "top:");
                    nk::slider(ctx, a, 10, 200, 10);
                    nk::label(ctx, "middle:");
                    nk::slider(ctx, b, 10, 200, 10);
                    nk::label(ctx, "bottom:");
                    nk::slider(ctx, c, 10, 200, 10);
                }

                nk_row(ctx, a, 1) {
                    nk_group(ctx, "top", tile) { nk_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
                nk_row(ctx, 8, 1) {
                    if (dragging(ctx, nk::next_widget_bounds(ctx))) {
                        move_size(a, b, dy);
                    }
                    nk::spacing(ctx);
                }
                nk_row(ctx, b, 1) {
                    nk_group(ctx, "middle", tile) { nk_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
                nk_row(ctx, 8, 1) {
                    if (dragging(ctx, nk::next_widget_bounds(ctx))) {
                        move_size(b, c, dy);
                    }
                    nk::spacing(ctx);
                }
                nk_row(ctx, c, 1) {
                    nk_group(ctx, "bottom", tile) { nk_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
            }
        }
    }

    /// Not in overview.c: nk::list_view over 100,000 rows, with clicks read through nk::clicked
    void layout_list_view_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::node, "List View") {
            constexpr std::size_t rows = 100000;
            const nk::list_view_options options{.row_height = 18, .flags = nk::group_flags::border};
            nk_grid(ctx, 25, 3) {
                if (nk::button(ctx, "Top")) nk::scroll_list_view(ctx, "rows", 0, options);
                if (nk::button(ctx, "Middle")) nk::scroll_list_view(ctx, "rows", rows / 2, options);
                if (nk::button(ctx, "End")) nk::scroll_list_view(ctx, "rows", rows, options);
            }
            nk_row(ctx, 200, 1) {
                nk::list_view view(ctx, "rows", rows, options);
                for (std::size_t i : view) {
                    const auto row = nk::selectable(ctx, app.list_view_selected, i, "Row ", i);
                    if (nk::clicked(ctx, row, nk::mouse_button::double_click)) {
                        app.list_view_status = "Opened row " + std::to_string(i);
                    } else if (nk::clicked(ctx, row, nk::mouse_button::right)) {
                        app.list_view_status = "Right-clicked row " + std::to_string(i);
                    }
                }
                app.list_view_shown = {view.first(), view.count()};
            }
            nk_row(ctx, 20, 1) {
                nk::label(ctx, "Built rows ", app.list_view_shown.first, "..",
                          app.list_view_shown.first + app.list_view_shown.second, " of ", rows);
            }
            nk_row(ctx, 20, 1) { nk::label(ctx, app.list_view_status); }
        }
    }

    void layout_section(nk::context_ref ctx, AppState& app) {
        nk_tree(ctx, nk::tree_kind::tab, "Layout") {
            layout_widget_section(ctx);
            layout_group_section(ctx, app);
            layout_tree_section(ctx, app);
            layout_notebook_section(ctx, app);
            layout_simple_section(ctx);
            layout_complex_section(ctx, app);
            layout_splitter_section(ctx, app);
            layout_list_view_section(ctx, app);
        }
    }

    // =========================================================================
    // Input
    // =========================================================================

    void input_section(nk::context_ref ctx) {
        static constexpr std::array<const char*, nk::mouse_button_count> button_names{
            "Left", "Middle", "Right", "Double Click", "X1", "X2"
        };
        const auto in = nk::input(ctx);

        nk_tree(ctx, nk::tree_kind::tab, "Input") {
            nk_row(ctx, 30, 1) { nk::label(ctx, "Mouse Buttons"); }
            nk_grid(ctx, 20, 2) {
                for (std::size_t i = 0; i < button_names.size(); ++i) {
                    const auto button = static_cast<nk::mouse_button>(i);
                    nk::label(ctx, button_names[i]);
                    if (in.pressed(button)) {
                        nk::label(ctx, "Pressed");
                    } else if (in.down(button)) {
                        nk::label(ctx, "Down");
                    } else if (in.released(button)) {
                        nk::label(ctx, "Released");
                    } else {
                        nk::label(ctx, "Up");
                    }
                }
            }

            nk_row(ctx, 30, 1) { nk::label(ctx, "Mouse Wheel"); }
            nk_row(ctx, 20, 2) {
                nk::label(ctx, "X: ", nk::fixed(in.wheel().x, 2));
                nk::label(ctx, "Y: ", nk::fixed(in.wheel().y, 2));
            }
        }
    }

    // =========================================================================
    // Overview
    // =========================================================================

    void overview(nk::context_ref ctx, AppState& app) {
        auto flags = app.window_flags;
        if (!flags.has(nk::window_flags::title)) {
            flags &= ~(nk::window_flags::minimizable | nk::window_flags::closable);
        }

        if (auto win = nk::window(ctx, "Overview", nk_rect(10, 10, 420, 780), flags)) {
            menubar(ctx, app);
            about_popup(ctx, app);
            window_section(ctx, app);

            nk::disabled disable_all(ctx, app.disable_widgets);
            widgets_section(ctx, app);
            chart_section(ctx, app);
            popup_section(ctx, app);
            layout_section(ctx, app);
            input_section(ctx);
        }
    }

    // =========================================================================
    // Canvas (canvas.c)
    // =========================================================================

    void canvas_window(nk::context_ref ctx, AppState& app) {
        // canvas.c's canvas_begin: no padding or spacing, so one widget fills the window, on a light background
        nk::style_scope s;
        auto& window_style = nk::style(ctx).window;
        s.set(window_style.spacing, nk_vec2(0, 0))
         .set(window_style.padding, nk_vec2(0, 0))
         .set(window_style.fixed_background, nk_rgb(250, 250, 250));

        constexpr auto flags = nk::window_flags::border | nk::window_flags::movable | nk::window_flags::scalable |
                               nk::window_flags::minimizable | nk::window_flags::closable |
                               nk::window_flags::title | nk::window_flags::no_scrollbar;
        if (auto win = nk::window(ctx, app.show_canvas, "Canvas", nk_rect(440, 10, 500, 550), flags)) {
            nk_row(ctx, win.content_region().h, 1) {
                const auto widget = nk::custom_widget(ctx);
                if (!widget.visible) {
                    return;
                }
                const nk::canvas c = widget.canvas(); // coordinates from the widget's top-left corner
                constexpr float pi = 3.141592654f;

                c.fill_rect(nk_rect(15, 15, 210, 210), nk_rgb(247, 230, 154), {.rounding = 5});
                c.fill_rect(nk_rect(20, 20, 200, 200), nk_rgb(188, 174, 118), {.rounding = 5});
                c.text(nk_rect(30, 30, 150, 20), nk_rgb(0, 0, 0), "Text to draw");
                c.fill_rect(nk_rect(250, 20, 100, 100), nk_rgb(0, 0, 255));
                c.fill_circle(nk_vec2(70, 300), 50, nk_rgb(255, 0, 0));
                c.fill_triangle(nk_vec2(250, 250), nk_vec2(350, 250), nk_vec2(300, 350), nk_rgb(0, 255, 0));
                c.fill_arc(nk_vec2(300, 420), 50, 0, pi * 3.0f / 4.0f, nk_rgb(255, 255, 0));

                const std::array<struct nk_vec2, 6> filled{{{200, 250}, {250, 350}, {225, 350},
                                                            {200, 300}, {175, 350}, {150, 350}}};
                c.fill_polygon(filled, nk_rgb(0, 0, 0));
                const std::array<struct nk_vec2, 6> outlined{{{200, 370}, {250, 470}, {225, 470},
                                                              {200, 420}, {175, 470}, {150, 470}}};
                c.stroke_polygon(outlined, nk_rgb(0, 0, 0), 4);
                const std::array<struct nk_vec2, 4> zigzag{{{250, 200}, {275, 220}, {325, 170}, {350, 200}}};
                c.polyline(zigzag, nk_rgb(255, 128, 0), 2);

                c.line(nk_vec2(15, 10), nk_vec2(200, 10), nk_rgb(189, 45, 75), 2);
                c.stroke_rect(nk_rect(370, 20, 100, 100), nk_rgb(0, 0, 255), {.thickness = 3, .rounding = 10});
                c.curve(nk_vec2(380, 200), nk_vec2(405, 270), nk_vec2(455, 120), nk_vec2(480, 200),
                        nk_rgb(0, 150, 220), 2);
                c.stroke_circle(nk_vec2(70, 420), 50, nk_rgb(0, 255, 120), 5);
                c.stroke_triangle(nk_vec2(370, 250), nk_vec2(470, 250), nk_vec2(420, 350), nk_rgb(255, 0, 143), 6);
                c.stroke_arc(nk_vec2(420, 420), 50, 0, pi * 3.0f / 4.0f, nk_rgb(0, 255, 255), 5);
            }
        }
    }

    // =========================================================================
    // Calculator (calculator.c)
    // =========================================================================

    void calculator_window(nk::context_ref ctx, AppState& app) {
        calculator_state& calc = app.calculator;
        constexpr auto flags = nk::window_flags::border | nk::window_flags::movable | nk::window_flags::title |
                               nk::window_flags::closable | nk::window_flags::no_scrollbar;
        if (auto win = nk::window(ctx, app.show_calculator, "Calculator", nk_rect(440, 570, 180, 245), flags)) {
            // The display shows the current operand; typing into it replaces the operand
            nk_row(ctx, 35, 1) {
                const auto field = nk::edit(ctx, {.flags = nk::edit_simple, .filter = nk::filter::floating},
                                            calc.display);
                if (field.changed) {
                    calc.current() = std::strtod(calc.display.c_str(), nullptr);
                }
                if (!field.focused) {
                    std::array<char, 64> text{};
                    std::snprintf(text.data(), text.size(), "%.2f", calc.current());
                    calc.display = text.data();
                }
            }

            static constexpr std::array<std::string_view, 4> keys{"789+", "456-", "123*", "C0=/"};
            nk_grid(ctx, 35, 4) {
                for (const std::string_view row : keys) {
                    for (std::size_t i = 0; i < row.size(); ++i) {
                        if (nk::button(ctx, row.substr(i, 1))) {
                            calc.press(row[i]);
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Button Demo and Basic Demo (example/extended.c)
    // =========================================================================

    constexpr auto extended_flags = nk::window_flags::border | nk::window_flags::movable | nk::window_flags::title |
                                    nk::window_flags::closable;

    /// extended.c's ui_header: a section title
    void extended_header(nk::context_ref ctx, const char* title) {
        nk_row(ctx, 20, 1) { nk::label(ctx, title); }
    }

    /// Shown instead of a demo when its images didn't load
    [[nodiscard]] bool media_missing(nk::context_ref ctx, const extended_media& m) {
        if (m.ready()) {
            return false;
        }
        nk_row(ctx, 1) { nk::label_wrap(ctx, "The images didn't load: ", m.error); }
        return true;
    }

    void button_demo_window(nk::context_ref ctx, AppState& app) {
        const extended_media& m = app.media;
        extended_state& st = app.extended;
        if (auto win = nk::window(ctx, app.show_button_demo, "Button Demo", nk_rect(640, 270, 255, 610),
                                  extended_flags)) {
            if (media_missing(ctx, m)) {
                return;
            }
            // A toolbar: an image menu and three image buttons
            nk_menubar(ctx) {
                nk_row(ctx, 40, 4, 40.0f) {
                    nk_menu(ctx, nk::menu_id{"Music"}, m.play.image(), {110, 120}) {
                        nk_grid(ctx, 25, 1) {
                            const std::pair<const nk::sdl3::texture*, const char*> items[] = {
                                {&m.play, "Play"}, {&m.stop, "Stop"}, {&m.pause, "Pause"},
                                {&m.next, "Next"}, {&m.prev, "Prev"}};
                            for (const auto& [icon, name] : items) {
                                if (nk::menu_item(ctx, icon->image(), name)) {
                                    st.last_action = name;
                                }
                            }
                        }
                    }
                    if (nk::button(ctx, m.tools.image())) st.last_action = "Tools";
                    if (nk::button(ctx, m.cloud.image())) st.last_action = "Cloud";
                    if (nk::button(ctx, m.pen.image())) st.last_action = "Pen";
                }
            }

            // extended.c's ui_widget: an indent, then the widget
            const auto widget_row = [&](float height, auto&& widget) {
                nk_row(ctx, height, nk::ratio(0.15f), nk::ratio(0.85f)) {
                    nk::spacing(ctx);
                    widget();
                }
            };

            extended_header(ctx, "Push buttons");
            widget_row(35, [&] { if (nk::button(ctx, "Push me")) st.last_action = "Pushed"; });
            widget_row(35, [&] { if (nk::button(ctx, m.rocket.image(), "Styled")) st.last_action = "Rocket"; });

            extended_header(ctx, "Repeater");
            widget_row(35, [&] { if (nk::button(ctx, {.repeat = true}, "Press me")) st.last_action = "Repeating"; });

            extended_header(ctx, "Toggle buttons");
            for (bool& toggle : st.toggles) {
                widget_row(35, [&] {
                    if (nk::button(ctx, "Toggle", toggle ? m.checked.image() : m.unchecked.image())) {
                        toggle = !toggle;
                    }
                });
            }

            extended_header(ctx, "Radio buttons");
            for (int i = 0; i < 3; ++i) {
                widget_row(35, [&] {
                    // extended.c's quirk kept: the selected option shows the outline
                    if (nk::button(ctx, "Select", st.option == i ? nk::symbol::circle_outline : nk::symbol::circle_solid)) {
                        st.option = i;
                    }
                });
            }

            nk_row(ctx, 20, 1) { nk::label(ctx, "Last: ", st.last_action); }

            // Right-click anywhere in the window
            nk_context_menu(ctx, win.bounds(), nk_vec2(150, 300)) {
                nk_grid(ctx, 30, 1) {
                    const std::pair<const nk::sdl3::texture*, const char*> items[] = {
                        {&m.copy, "Clone"}, {&m.del, "Delete"}, {&m.convert, "Convert"}, {&m.edit, "Edit"}};
                    for (const auto& [icon, name] : items) {
                        if (nk::menu_item(ctx, icon->image(), name)) {
                            st.last_action = name;
                        }
                    }
                }
            }
        }
    }

    /**
     * extended.c's pie menu: a round popup at `center` (screen coordinates) while the right button is held; the
     * item under the mouse is picked on release. Returns the item picked this frame.
     */
    [[nodiscard]] std::optional<int> pie_menu(nk::context_ref ctx, const nk::window& win, bool& active,
                                              struct nk_vec2 center, float radius,
                                              std::span<const nk::sdl3::texture> icons) {
        constexpr float pi = 3.141592654f;
        // Only the round content shows: no background, border or padding
        nk::style_scope s;
        auto& window_style = nk::style(ctx).window;
        s.set(window_style.fixed_background, nk::item_hide)
         .set(window_style.popup_border_color, nk_rgba(0, 0, 0, 0))
         .set(window_style.popup_padding, nk_vec2(0, 0))
         .set(window_style.spacing, nk_vec2(0, 0));

        const struct nk_rect content = win.content_region();
        const struct nk_rect bounds = nk_rect(center.x - content.x - radius, center.y - content.y - radius,
                                              2 * radius, 2 * radius);
        std::optional<int> picked;
        nk_popup(ctx, {.flags = nk::popup_flags::no_scrollbar}, active, "piemenu", bounds) {
            nk_row(ctx, nk_window_get_content_region(ctx.native()).h, 1) {
                const auto w = nk::custom_widget(ctx);
                const nk::canvas c = w.canvas();
                const float r = w.bounds.w / 2;
                const struct nk_vec2 mid = nk_vec2(r, w.bounds.h / 2);
                const struct nk_vec2 mouse = nk::input(ctx).mouse_position();
                const float step = 2 * pi / static_cast<float>(icons.size());
                float angle = std::atan2(mouse.y - (w.bounds.y + mid.y), mouse.x - (w.bounds.x + mid.x));
                if (angle < 0) {
                    angle += 2 * pi;
                }
                const auto hot = std::min(static_cast<std::size_t>(angle / step), icons.size() - 1);

                c.fill_circle(mid, r, nk_rgb(50, 50, 50));
                for (std::size_t i = 0; i < icons.size(); ++i) {
                    const float from = step * static_cast<float>(i);
                    c.fill_arc(mid, r, from, from + step, i == hot ? nk_rgb(45, 100, 255) : nk_rgb(60, 60, 60));
                    c.line(mid, nk_vec2(mid.x + r * std::cos(from), mid.y + r * std::sin(from)), nk_rgb(50, 50, 50));
                    const float a = from + step / 2;
                    const struct nk_vec2 at = nk_vec2(mid.x + r / 1.25f * std::cos(a), mid.y + r / 1.25f * std::sin(a));
                    c.image(nk_rect(at.x - 15, at.y - 15, 30, 30), icons[i].image());
                }
                c.fill_circle(mid, r / 2, nk_rgb(45, 45, 45));
                c.image(nk_rect(mid.x - r / 4, mid.y - r / 4, r / 2, r / 2), icons[hot].image());

                if (!nk::input(ctx).down(nk::mouse_button::right)) {
                    picked = static_cast<int>(hot);
                    active = false;
                }
            }
        }
        return picked;
    }

    void basic_demo_window(nk::context_ref ctx, AppState& app) {
        const extended_media& m = app.media;
        extended_state& st = app.extended;
        if (auto win = nk::window(ctx, app.show_basic_demo, "Basic Demo", nk_rect(905, 270, 275, 610),
                                  extended_flags)) {
            if (media_missing(ctx, m)) {
                return;
            }
            const auto widget_row = [&](float height, auto&& widget) {
                nk_row(ctx, height, nk::ratio(0.15f), nk::ratio(0.85f)) {
                    nk::spacing(ctx);
                    widget();
                }
            };
            static constexpr std::array<const char*, 3> items{"Item 0", "item 1", "item 2"};

            extended_header(ctx, "Popup & Scrollbar & Images");
            widget_row(35, [&] { if (nk::button(ctx, m.dir.image(), "Images")) st.image_active = !st.image_active; });

            extended_header(ctx, "Selected Image");
            nk_row(ctx, 100, nk::ratio(0.15f), nk::ratio(0.50f), nk::ratio(0.35f)) {
                nk::spacing(ctx);
                nk::image(ctx, m.images[st.selected_image].image());
                nk::spacing(ctx);
            }

            nk_popup(ctx, st.image_active, "Image Popup", {265, 0, 320, 220}) {
                nk_grid(ctx, 82, 3, 82.0f) {
                    for (std::size_t i = 0; i < m.images.size(); ++i) {
                        if (nk::button(ctx, m.images[i].image())) {
                            st.selected_image = i;
                            st.image_active = false;
                        }
                    }
                }
            }

            extended_header(ctx, "Combo box");
            widget_row(40, [&] { nk::combo(ctx, {.size = {0, 200}, .item_height = 35}, st.selected_item, items); });
            widget_row(40, [&] {
                nk_dropdown(ctx, {0, 200}, m.images[st.selected_icon].image(), items[st.selected_icon]) {
                    nk_grid(ctx, 35, 1) {
                        for (std::size_t i = 0; i < items.size(); ++i) {
                            if (nk::menu_item(ctx, m.images[i].image(), items[i])) {
                                st.selected_icon = i;
                            }
                        }
                    }
                }
            });

            extended_header(ctx, "Checkbox");
            widget_row(30, [&] { nk::checkbox(ctx, st.check0, "Flag 1"); });
            widget_row(30, [&] { nk::checkbox(ctx, st.check1, "Flag 2"); });

            extended_header(ctx, "Progressbar");
            widget_row(35, [&] { nk::progress(ctx, {.editable = true}, st.progress, 100); });

            nk_row(ctx, 20, 1) {
                if (st.piemenu_picked) {
                    nk::label(ctx, "Pie menu: item ", *st.piemenu_picked);
                } else {
                    nk::label(ctx, "Right-press: pie menu");
                }
            }

            // Pie menu: opens where the right button goes down over the window
            const auto in = nk::input(ctx);
            if (win.hovered() && in.pressed(nk::mouse_button::right)) {
                st.piemenu_pos = in.mouse_position();
                st.piemenu_active = true;
            }
            if (st.piemenu_active) {
                if (const auto picked = pie_menu(ctx, win, st.piemenu_active, st.piemenu_pos, 140, m.menu)) {
                    st.piemenu_picked = picked;
                }
            }
        }
    }

    // =========================================================================
    // File Browser (file_browser.c)
    // =========================================================================

    /// file_browser.c's file groups: the icon for a file name, by its extension
    [[nodiscard]] const nk::sdl3::texture& file_icon(const extended_media& m, const std::string& name) {
        std::string ext = std::filesystem::path(name).extension().string();
        std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        static constexpr std::array<const char*, 5> text{".txt", ".c", ".cpp", ".h", ".hpp"};
        static constexpr std::array<const char*, 3> music{".mp3", ".wav", ".ogg"};
        static constexpr std::array<const char*, 6> image{".bmp", ".png", ".jpg", ".pcx", ".tga", ".gif"};
        const auto in = [&ext](const auto& list) { return std::ranges::find(list, ext) != list.end(); };
        if (in(text)) return m.text_file;
        if (in(music)) return m.music_file;
        if (ext == ".ttf") return m.font_file;
        if (in(image)) return m.img_file;
        return m.default_file; // file_browser.c defines a movie group but maps no extension to it
    }

    void file_browser_window(nk::context_ref ctx, AppState& app) {
        const extended_media& m = app.media;
        file_browser_state& fb = app.browser;
        constexpr auto flags = nk::window_flags::border | nk::window_flags::movable | nk::window_flags::scalable |
                               nk::window_flags::no_scrollbar | nk::window_flags::closable |
                               nk::window_flags::minimizable | nk::window_flags::title;
        if (auto win = nk::window(ctx, app.show_file_browser, "File Browser", nk_rect(640, 100, 600, 400), flags)) {
            if (media_missing(ctx, m)) {
                return;
            }
            std::optional<std::filesystem::path> go; // a directory to open, after this frame's drawing

            // The path as buttons, one per directory, in the menubar
            nk_menubar(ctx) {
                nk_style_override(nk::style(ctx).window.spacing.x, 0.0f) {
                    nk_grid(ctx, 25, 6) {
                        std::filesystem::path prefix;
                        for (const std::filesystem::path& part : fb.directory) {
                            prefix /= part;
                            if (nk::button(ctx, part.string())) {
                                go = prefix;
                            }
                        }
                    }
                }
            }

            nk_row(ctx, win.content_region().h - 40, nk::ratio(0.25f), nk::fill) {
                nk_group(ctx, "Special", nk::group_flags::no_scrollbar) {
                    nk_grid(ctx, 40, 1) {
                        if (nk::button(ctx, m.home.image(), "home")) go = fb.home;
                        if (nk::button(ctx, m.desktop.image(), "desktop")) go = fb.desktop;
                        if (nk::button(ctx, m.computer.image(), "computer")) go = fb.directory.root_path();
                    }
                }
                nk_group(ctx, "Content", nk::group_flags::border) {
                    nk_grid(ctx, 30, nk::ratio(0.08f), nk::fill) {
                        for (const std::string& name : fb.directories) {
                            if (nk::button(ctx, m.dir.image())) {
                                go = fb.directory / name;
                            }
                            nk::label(ctx, name);
                        }
                        for (const std::string& name : fb.files) {
                            if (nk::button(ctx, file_icon(m, name).image())) {
                                fb.selected = fb.directory / name;
                            }
                            nk::label(ctx, name);
                        }
                    }
                }
            }

            nk_row(ctx, 30, nk::ratio(0.6f), nk::ratio(0.2f), nk::ratio(0.2f)) {
                if (!fb.status.empty()) {
                    nk::label(ctx, fb.status);
                } else {
                    nk::label(ctx, fb.selected.filename().string());
                }
                if (nk::button(ctx, "Cancel")) {
                    app.show_file_browser = false;
                }
                if (nk::button(ctx, "Open") && !fb.selected.empty()) {
                    fb.status = "Open: " + fb.selected.string(); // file_browser.c leaves this to you
                }
            }
            if (go) {
                fb.open(*go);
            }
        }
    }

    // =========================================================================
    // Node Editor (node_editor.c)
    // =========================================================================

    /// A color channel as a property (nk::property works on int, float and double)
    void channel_property(nk::context_ref ctx, const char* name, nk_byte& channel) {
        int value = channel;
        if (nk::property(ctx, name, value, 0, 255, 1)) {
            channel = static_cast<nk_byte>(value);
        }
    }

    /// Where the connectors of a node sit: evenly spread over its height, on its left (inputs) or right (outputs) edge
    [[nodiscard]] struct nk_vec2 connector_at(struct nk_rect bounds, int count, int slot, bool output) {
        const float step = bounds.h / static_cast<float>(count + 1);
        return nk_vec2(output ? bounds.x + bounds.w : bounds.x, bounds.y + step * static_cast<float>(slot + 1));
    }

    /// A link's curve: leaves the output to the right, enters the input from the left
    void draw_link(const nk::canvas& c, struct nk_vec2 from, struct nk_vec2 to) {
        c.curve(from, nk_vec2(from.x + 50, from.y), nk_vec2(to.x - 50, to.y), to, nk_rgb(100, 100, 100));
    }

    void node_editor_window(nk::context_ref ctx, AppState& app) {
        node_editor_state& ed = app.node_editor;
        constexpr auto flags = nk::window_flags::border | nk::window_flags::movable | nk::window_flags::scalable |
                               nk::window_flags::minimizable | nk::window_flags::closable |
                               nk::window_flags::title | nk::window_flags::no_scrollbar;
        if (auto win = nk::window(ctx, app.show_node_editor, "Node Editor", nk_rect(950, 10, 640, 550), flags)) {
            const auto in = nk::input(ctx);
            const struct nk_style& style = nk::style(ctx);
            const float header = style.font->height + 2 * style.window.header.padding.y +
                                 2 * style.window.header.label_padding.y; // a group's title bar, as Nuklear sizes it
            constexpr float connector_radius = 4.0f;
            const struct nk_color connector_color = nk_rgb(100, 100, 100);

            nk::space space(ctx, win.content_region().h);
            const struct nk_rect area = space.bounds();
            const nk::canvas c(ctx, area); // space coordinates
            const auto view = [&](struct nk_rect r) { // editor coordinates to space coordinates
                return nk_rect(r.x - ed.panning.x, r.y - ed.panning.y, r.w, r.h);
            };

            if (ed.show_grid) {
                constexpr float grid = 32.0f;
                const struct nk_color grid_color = nk_rgb(50, 50, 50);
                const auto first = [](float pan) { const float o = std::fmod(-pan, grid); return o < 0 ? o + grid : o; };
                for (float x = first(ed.panning.x); x < area.w; x += grid) {
                    c.line(nk_vec2(x, 0), nk_vec2(x, area.h), grid_color);
                }
                for (float y = first(ed.panning.y); y < area.h; y += grid) {
                    c.line(nk_vec2(0, y), nk_vec2(area.w, y), grid_color);
                }
            }

            for (node& n : ed.nodes) {
                const struct nk_rect r = view(n.bounds);
                nk_at(ctx, r) {
                    nk_group(ctx, n.key, n.name, nk::group_flags::border | nk::group_flags::title |
                                                 nk::group_flags::no_scrollbar) {
                        nk_grid(ctx, 25, 1) {
                            (void)nk::color_button(ctx, n.color);
                            channel_property(ctx, "#R:", n.color.r);
                            channel_property(ctx, "#G:", n.color.g);
                            channel_property(ctx, "#B:", n.color.b);
                            channel_property(ctx, "#A:", n.color.a);
                        }
                    }
                }

                // The title bar drags the node; it keeps hold however far the node moves
                nk_at(ctx, nk_rect(r.x, r.y, r.w, header)) {
                    const bool dragged = ed.dragging == n.id;
                    const auto handle = nk::custom_widget(ctx, {.drag_moves = dragged});
                    if (dragged && handle.active) {
                        n.bounds.x += handle.drag.x;
                        n.bounds.y += handle.drag.y;
                    }
                }

                // Outputs: a press starts a link
                for (int slot = 0; slot < n.outputs; ++slot) {
                    const struct nk_vec2 p = connector_at(r, n.outputs, slot, true);
                    nk_at(ctx, nk_rect(p.x - connector_radius, p.y - connector_radius, 2 * connector_radius,
                                       2 * connector_radius)) {
                        const auto out = nk::custom_widget(ctx);
                        c.fill_circle(p, connector_radius, connector_color);
                        if (out.active && !ed.linking) {
                            ed.linking = connector{n.id, slot};
                        }
                    }
                    if (ed.linking && ed.linking->node == n.id && ed.linking->slot == slot) {
                        draw_link(c, p, space.to_local(in.mouse_position()));
                    }
                }

                // Inputs: a release over one ends the link there
                for (int slot = 0; slot < n.inputs; ++slot) {
                    const struct nk_vec2 p = connector_at(r, n.inputs, slot, false);
                    nk_at(ctx, nk_rect(p.x - connector_radius, p.y - connector_radius, 2 * connector_radius,
                                       2 * connector_radius)) {
                        const auto input = nk::custom_widget(ctx);
                        c.fill_circle(p, connector_radius, connector_color);
                        if (ed.linking && ed.linking->node != n.id && input.hovered &&
                            in.released(nk::mouse_button::left)) {
                            ed.links.push_back({ed.linking->node, ed.linking->slot, n.id, slot});
                            ed.linking.reset();
                        }
                    }
                }
            }
            if (ed.linking && !in.down(nk::mouse_button::left)) {
                ed.linking.reset(); // released elsewhere: no link
            }

            for (const node_link& l : ed.links) {
                const node* from = ed.find(l.from_node);
                const node* to = ed.find(l.to_node);
                if (from && to) {
                    draw_link(c, connector_at(view(from->bounds), from->outputs, l.from_slot, true),
                              connector_at(view(to->bounds), to->inputs, l.to_slot, false));
                }
            }

            // A press brings the topmost node under the mouse to the front, and starts dragging it on its title bar
            if (in.pressed(nk::mouse_button::left) && in.hovering(area)) {
                const struct nk_vec2 mouse = space.to_local(in.mouse_position());
                const auto hit = std::ranges::find_if(ed.nodes.rbegin(), ed.nodes.rend(), [&](const node& n) {
                    return NK_INBOX(mouse.x, mouse.y, n.bounds.x - ed.panning.x, n.bounds.y - ed.panning.y,
                                    n.bounds.w, n.bounds.h);
                });
                ed.dragging = -1;
                if (hit != ed.nodes.rend()) {
                    if (mouse.y < hit->bounds.y - ed.panning.y + header) {
                        ed.dragging = hit->id;
                    }
                    std::rotate(std::prev(hit.base()), hit.base(), ed.nodes.end());
                }
            } else if (!in.down(nk::mouse_button::left)) {
                ed.dragging = -1;
            }

            // Middle-drag pans the view
            if (in.hovering(area) && in.down(nk::mouse_button::middle)) {
                ed.panning.x -= in.mouse_delta().x;
                ed.panning.y -= in.mouse_delta().y;
            }

            nk_context_menu(ctx, area, nk_vec2(100, 220)) {
                nk_grid(ctx, 25, 1) {
                    if (nk::menu_item(ctx, {.align = nk::align::center | nk::align::middle}, "New")) {
                        ed.add("New", nk_rect(400 + ed.panning.x, 260 + ed.panning.y, 180, 220),
                               nk_rgb(255, 255, 255), 1, 2);
                    }
                    if (nk::menu_item(ctx, {.align = nk::align::center | nk::align::middle}, ed.show_grid ? "Hide Grid" : "Show Grid")) {
                        ed.show_grid = !ed.show_grid;
                    }
                }
            }
        }
    }
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    SDL_SetAppMetadata("nuklearpp gallery", "1.0", "org.neutrino.nuklearpp.gallery");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    auto app = std::make_unique<AppState>();

    if (!SDL_CreateWindowAndRenderer("nuklearpp gallery", 1600, 900, SDL_WINDOW_RESIZABLE, &app->window,
                                     &app->renderer)) {
        SDL_Log("Failed to create window and renderer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    app->ctx = nk_sdl_init(app->window, app->renderer, nk_sdl_allocator());
    if (!app->ctx) {
        SDL_Log("Failed to initialize Nuklear SDL3 backend");
        return SDL_APP_FAILURE;
    }

    nk_sdl_style_set_debug_font(app->ctx);
    app->cursors = std::make_unique<nk::sdl3::system_cursors>(nk::context_ref(app->ctx));
    app->media.load(app->renderer);
    if (!app->media.ready()) {
        SDL_Log("%s", app->media.error.c_str());
    }
    nk_input_begin(app->ctx);

    *appstate = app.release();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE) {
        return SDL_APP_SUCCESS;
    }

    SDL_ConvertEventToRenderCoordinates(app->renderer, event);
    nk_sdl_handle_event(app->ctx, event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    auto* app = static_cast<AppState*>(appstate);
    if (!app) return SDL_APP_FAILURE;

    nk_input_end(app->ctx);

    overview(nk::context_ref(app->ctx), *app);
    canvas_window(nk::context_ref(app->ctx), *app);
    calculator_window(nk::context_ref(app->ctx), *app);
    button_demo_window(nk::context_ref(app->ctx), *app);
    basic_demo_window(nk::context_ref(app->ctx), *app);
    file_browser_window(nk::context_ref(app->ctx), *app);
    node_editor_window(nk::context_ref(app->ctx), *app);

    SDL_SetRenderDrawColorFloat(app->renderer, app->background.r, app->background.g, app->background.b,
                                app->background.a);
    SDL_RenderClear(app->renderer);

    app->cursors->apply(nk::context_ref(app->ctx)); // after the UI, before rendering clears the frame
    nk_sdl_render(app->ctx, NK_ANTI_ALIASING_ON);
    nk_sdl_update_TextInput(app->ctx);

    SDL_RenderPresent(app->renderer);

    nk_input_begin(app->ctx);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    if (appstate) {
        auto* app = static_cast<AppState*>(appstate);
        app->cursors.reset(); // unloads its placeholder cursors from the context
        if (app->ctx) {
            nk_input_end(app->ctx);
            nk_sdl_shutdown(app->ctx);
        }
        app->media = extended_media{}; // the textures belong to the renderer: release them before it goes
        if (app->renderer) {
            SDL_DestroyRenderer(app->renderer);
        }
        if (app->window) {
            SDL_DestroyWindow(app->window);
        }
        delete app;
    }
}
