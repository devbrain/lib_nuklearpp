#pragma once

/**
 * @file property_grid.hh
 * @brief A property grid (docs/design/toolkit.md §7.4): name and value rows in a scrolling panel, in collapsible
 * sections; each value a typed editor (text, check box, number, choice) or read-only text
 *
 * The application declares its properties every frame, with its own variables; a row's function tells when the
 * value changed. Names are the rows' identities in the grid: unique in a section.
 */

#include <nuklearpp/widget.hh>
#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/string_list.hh>
#include <nuklearpp/ui/widgets.hh>

#include <nuklearpp_ui_export.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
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
            property_grid(context& ui, id name, const property_grid_options& options = {});
            property_grid(context& ui, id name, property_grid_state& state,
                          const property_grid_options& options = {});
            ~property_grid();
            property_grid(const property_grid&) = delete;
            property_grid& operator=(const property_grid&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_open; }

        private:
            friend struct internal_access; // the rows reach the grid's parts (§29.7)
            friend class property_section;

            [[nodiscard]] property_grid_state& state() noexcept { return *m_state; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            [[nodiscard]] float name_ratio() const noexcept { return m_ratios[0]; }
            /// The two columns' ratios (Nuklear keeps a pointer to them while a row is laid out)
            [[nodiscard]] const float* ratios() const noexcept { return m_ratios.data(); }
            [[nodiscard]] const std::string& name() const noexcept { return m_name; }
            std::string& section() noexcept { return m_section; }
            [[nodiscard]] const std::string& section() const noexcept { return m_section; }

            void start(id name, const property_grid_options& options);

            context& m_ui;
            property_grid_state* m_state;
            std::string m_name; ///< its identity as a string (its values' Nuklear names start with it)
            id m_id;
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

    // The rows (inside nkx_ui_property_grid): each tests as changed, and reports the mouse over its value's cell
    // (the value column, not the name) and that cell's bounds
    // (§21.4)
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, std::string& value);
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, bool& value);
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, int& value, number_range<int> range);
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, float& value, number_range<float> range);
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, double& value, number_range<double> range);
    /// A choice among `choices` (a drop-down list); `value` is the index chosen
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, int& value, string_list choices);

    namespace detail {
        /// A number property_row edits through its int or double row (not bool, not a character type)
        template<typename T>
        concept property_number =
            (std::integral<T> || std::floating_point<T>) && !std::same_as<T, int> && !std::same_as<T, float> &&
            !std::same_as<T, double> && !std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, wchar_t> &&
            !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>;
    }

    /**
     * A number row for any other integral or floating-point type: integers through the int row (a value outside
     * int's range shows clamped, and an edit writes the clamped value back), floating-point types through the double
     * row (a long double at a double's precision, clamped to its range) (docs/design/toolkit.md §15.7, §16.6)
     */
    template<detail::property_number T>
    nkx::widget_result property_row(context& ui, std::string_view name, T& value,
                                    std::type_identity_t<number_range<T>> range) {
        if constexpr (std::integral<T>) {
            const auto to_int = [](T v) {
                return static_cast<int>(std::clamp<long double>(static_cast<long double>(v),
                                                                std::numeric_limits<int>::min(),
                                                                std::numeric_limits<int>::max()));
            };
            int v = to_int(value);
            const nkx::widget_result r =
                property_row(ui, name, v, number_range<int>{to_int(range.min), to_int(range.max), to_int(range.step)});
            if (r.changed) {
                value = static_cast<T>(v);
            }
            return r;
        } else {
            const auto to_double = [](T x) {
                return static_cast<double>(std::clamp<T>(x, static_cast<T>(std::numeric_limits<double>::lowest()),
                                                         static_cast<T>(std::numeric_limits<double>::max())));
            };
            double v = to_double(value);
            // A step too small for a double stays positive (the double row needs one)
            const double step =
                range.step > 0 ? std::max(to_double(range.step), std::numeric_limits<double>::min()) : to_double(range.step);
            const nkx::widget_result r =
                property_row(ui, name, v, number_range<double>{to_double(range.min), to_double(range.max), step});
            if (r.changed) {
                value = static_cast<T>(v);
            }
            return r;
        }
    }
    /// A read-only text row: its own name, so a const string given to property_row doesn't become read-only by
    /// mistake (it doesn't compile there: §29.8)
    NKX_UI_EXPORT nkx::widget_result property_text(context& ui, std::string_view name, std::string_view text);

    /// A named property grid's state (outside its scope; inside the window, within the same identity scope)
    [[nodiscard]] NKX_UI_EXPORT property_grid_state& property_grid_state_of(context& ui, id name);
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
