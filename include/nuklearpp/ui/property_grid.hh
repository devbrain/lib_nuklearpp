#pragma once

/**
 * @file property_grid.hh
 * @brief A property grid (docs/design/toolkit.md §7.4): name and value rows in a scrolling panel, in collapsible
 * sections; each value a typed editor (text, check box, number, choice) or read-only text
 *
 * The application declares its properties every frame, with its own variables; a row's function tells when the
 * value changed. Names are the rows' identities in the grid: unique in a section.
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/widgets.hh>

#include <nuklearpp_ui_export.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>

namespace nkx::ui {
    struct property_grid_options {
        float height{0};       ///< 0: the rest of the window
        float name_ratio{0.4f}; ///< the names' column, of the width
        float row_height{0};   ///< 0: from the font
    };

    /// A property grid's state: the sections closed (kept by name in the window, or the caller's)
    struct property_grid_state {
        std::unordered_set<std::uint64_t> closed;
    };

    /// nkx_ui_property_grid's scope
    class NKX_UI_EXPORT [[nodiscard]] property_grid {
        public:
            property_grid(context& ui, std::string_view name, const property_grid_options& options = {});
            property_grid(context& ui, property_grid_state& state, std::string_view name,
                          const property_grid_options& options = {});
            ~property_grid();
            property_grid(const property_grid&) = delete;
            property_grid& operator=(const property_grid&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

            // For the rows (internal)
            [[nodiscard]] property_grid_state& state() noexcept { return *m_state; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            [[nodiscard]] float name_ratio() const noexcept { return m_ratios[0]; }
            /// The two columns' ratios (Nuklear keeps a pointer to them while a row is laid out)
            [[nodiscard]] const float* ratios() const noexcept { return m_ratios.data(); }
            [[nodiscard]] const std::string& name() const noexcept { return m_name; }
            std::string& section() noexcept { return m_section; }
            [[nodiscard]] const std::string& section() const noexcept { return m_section; }

        private:
            void start(std::string_view name, const property_grid_options& options);

            context& m_ui;
            property_grid_state* m_state;
            std::string m_name;
            std::string m_section;  ///< the section being built ("" outside one)
            float m_row_height{0};
            std::array<float, 2> m_ratios{0.4f, 0.6f};
            bool m_open{false};
            property_grid* m_outer{nullptr};
    };

    /// nkx_ui_property_section's scope: a header row; its body (the section's rows) runs while it is open
    class NKX_UI_EXPORT [[nodiscard]] property_section {
        public:
            property_section(context& ui, std::string_view title);
            ~property_section();
            property_section(const property_section&) = delete;
            property_section& operator=(const property_section&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            property_grid* m_grid{nullptr};
            bool m_open{false};
    };

    template<typename T>
    struct number_range {
        T min;
        T max;
        T step{1};
    };

    // The rows (inside nkx_ui_property_grid): true when the value changed
    NKX_UI_EXPORT bool property_row(context& ui, std::string_view name, std::string& value);
    NKX_UI_EXPORT bool property_row(context& ui, std::string_view name, bool& value);
    NKX_UI_EXPORT bool property_row(context& ui, std::string_view name, int& value, number_range<int> range);
    NKX_UI_EXPORT bool property_row(context& ui, std::string_view name, float& value, number_range<float> range);
    /// A choice among `choices` (a drop-down list); `value` is the index chosen
    NKX_UI_EXPORT bool property_row(context& ui, std::string_view name, int& value, string_list choices);
    /// Read-only text
    NKX_UI_EXPORT void property_row(context& ui, std::string_view name, std::string_view text);

    /// A named property grid's state (outside its scope)
    [[nodiscard]] NKX_UI_EXPORT property_grid_state& property_grid_state_of(context& ui, std::string_view name);
}

/**
 * @brief A property grid. Form: `nkx_ui_property_grid(ui, "props") { nkx_ui_property_section(ui, "Window") {
 * nkx::ui::property_row(ui, "Title", title); nkx::ui::property_row(ui, "Width", w, {0, 4096, 1}); } }`
 */
#define nkx_ui_property_grid(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::property_grid, nkx_ui_property_grid_, toolkit, __VA_ARGS__)

/// @brief A collapsible section of the enclosing property grid
#define nkx_ui_property_section(toolkit, title) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::property_section, nkx_ui_property_section_, toolkit, title)
