#pragma once

/**
 * @file property_grid.hh
 * @brief A property grid: name and value rows in a scrolling panel, in collapsible sections; each value is a typed
 * editor (text, check box, number, choice) or read-only text.
 *
 * The application declares its properties every frame, with its own variables, inside nkx_ui_property_grid; each
 * row's function edits the variable in place and tests true in the frame the user changes it. A row is two columns:
 * the name (property_grid_options::name_ratio of the width) and the value's editor. Every editor is a toolkit
 * control, so Tab and the keys reach it.
 *
 * A row's identity in the window combines the grid's name, the enclosing section's title and the row's name, so
 * names need be unique only within their section. The sections closed are kept in a property_grid_state, by name
 * in the window or the caller's own. The widget painter draws the name cells (widget_painter::property_name) and
 * the section headers (widget_painter::property_section).
 *
 * @code
 * nkx_ui_property_grid(ui, "props") {
 *     nkx_ui_property_section(ui, "Window") {
 *         if (nkx::ui::property_row(ui, "Title", title)) retitle();   // std::string: a text field
 *         nkx::ui::property_row(ui, "Visible", visible);              // bool: a check box
 *         nkx::ui::property_row(ui, "Width", width, {0, 4096, 1});    // a number field
 *         nkx::ui::property_row(ui, "Kind", kind, {"Normal", "Tool"}); // a choice: a drop-down list
 *         nkx::ui::property_text(ui, "Version", "1.0");               // read-only text
 *     }
 * }
 * @endcode
 */

#include <nuklearpp/combo.hh>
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
#include <unordered_map>
#include <unordered_set>

namespace nkx::ui {
    /// How a property grid is laid out.
    struct property_grid_options {
        float height{0};       ///< The grid's height in pixels; 0 takes the rest of the window.
        /// The names' column, as a fraction of the grid's width; clamped to [0.1, 0.9]. The values take the rest.
        float name_ratio{0.4f};
        /// A row's height in pixels; 0 derives it from the font (its height, a text field's padding and 4 pixels).
        float row_height{0};
    };

    /// A property grid's state: the sections closed. The toolkit keeps one by the grid's name in the window, or the
    /// caller passes its own.
    struct property_grid_state {
        /// The sections closed, by their keys (a section is open unless its key is here): a title's hash, mixed with
        /// its count for a repeated title (see property_section). A click on a section's header toggles it.
        std::unordered_set<std::uint64_t> closed;
    };

    /**
     * @brief The scope of nkx_ui_property_grid: a bordered, scrolling panel the rows go in.
     *
     * It lays out one row of the window (property_grid_options::height tall, as wide as the content) and opens a
     * Nuklear group in it; the rows, sections and their functions find the grid being built through the context.
     * Grids may nest (a grid inside another's row); the inner one is current until it ends.
     */
    class NKX_UI_EXPORT [[nodiscard]] property_grid {
        public:
            /**
             * @brief Opens a grid whose state the toolkit keeps under `name` in the current window.
             * @param ui The toolkit context.
             * @param name The grid's name: its identity in the window, its kept state's key and part of its rows'
             * identities.
             * @param options The grid's layout.
             * @pre A window is being built: a debug build fails a check; a release build makes a closed scope.
             */
            property_grid(context& ui, id name, const property_grid_options& options = {});
            /**
             * @brief Opens a grid with the caller's state.
             * @param ui The toolkit context.
             * @param name The grid's name: its identity in the window and part of its rows' identities.
             * @param state The sections closed; kept by the caller, it must outlive the scope.
             * @param options The grid's layout.
             * @pre A window is being built: a debug build fails a check; a release build makes a closed scope.
             */
            property_grid(context& ui, id name, property_grid_state& state,
                          const property_grid_options& options = {});
            /// Ends the grid's panel, if it was opened.
            ~property_grid();
            property_grid(const property_grid&) = delete;
            property_grid& operator=(const property_grid&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// Returns true if the grid's panel is open (it shows): its rows are to be built.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            friend struct internal_access; // the rows reach the grid's parts through the toolkit's internal access
            friend class property_section;

            [[nodiscard]] property_grid_state& state() noexcept { return *m_state; }
            [[nodiscard]] float row_height() const noexcept { return m_row_height; }
            [[nodiscard]] float name_ratio() const noexcept { return m_ratios[0]; }
            /// The two columns' ratios (Nuklear keeps a pointer to them while a row is laid out)
            [[nodiscard]] const float* ratios() const noexcept { return m_ratios.data(); }
            [[nodiscard]] id identity() const noexcept { return m_id; }
            /// The section being built: its key (also its rows' identity part) and how deep it is (0: none)
            [[nodiscard]] std::uint64_t section_key() const noexcept { return m_section_key; }
            [[nodiscard]] int section_depth() const noexcept { return m_section_depth; }

            void start(id name, const property_grid_options& options);

            context& m_ui;
            property_grid_state* m_state;
            id m_id;
            std::uint64_t m_section_key{0}; ///< the section being built (outside one: the empty title's hash)
            int m_section_depth{0};         ///< sections open around the rows being built
            /// How many sections of each title (by hash) were built so far in this build: a repeated title's key
            /// takes its count, so the sections are apart
            std::unordered_map<std::uint64_t, int> m_titles;
            float m_row_height{0};
            std::array<float, 2> m_ratios{0.4f, 0.6f};
            bool m_open{false};
            property_grid* m_outer{nullptr};
    };

    /**
     * @brief The scope of nkx_ui_property_section: a collapsible header row in the enclosing grid; its body (the
     * section's rows) runs while it is open.
     *
     * A left click on the header toggles the section (not while disabled). A section is open unless its key is in
     * property_grid_state::closed: its title's hash, or, for the n-th section (n > 0) built with a title already
     * used in the grid, that hash mixed with n, so sections with the same title open and close on their own. The
     * rows inside are indented in the names' column, one step per enclosing section; a section may hold another.
     */
    class NKX_UI_EXPORT [[nodiscard]] property_section {
        public:
            /**
             * @brief Builds the section's header row.
             * @param ui The toolkit context.
             * @param title The header's text; also the section's key in the grid's state and part of its rows'
             * identities.
             * @pre Inside nkx_ui_property_grid: a debug build fails a check; a release build makes a closed scope.
             */
            property_section(context& ui, std::string_view title);
            /// Ends the section: the rows after it belong to the enclosing section, or to none.
            ~property_section();
            property_section(const property_section&) = delete;
            property_section& operator=(const property_section&) = delete;
            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// Returns true if the section is open: its rows are to be built.
            explicit operator bool() const & noexcept { return m_open; }

        private:
            context& m_ui;
            property_grid* m_grid{nullptr};
            bool m_open{false};
            std::uint64_t m_outer_key{0}; ///< the enclosing section's key, restored at the end
    };

    /**
     * @brief The range of a number row: `{min, max, step}`.
     * @tparam T The number type.
     */
    template<typename T>
    struct number_range {
        T min;        ///< The smallest value; not more than `max`.
        T max;        ///< The largest value.
        T step{1};    ///< What an arrow click or key moves the value by, and the drag speed; positive.
    };

    /**
     * @brief A text row: the value in a text field.
     *
     * Like every row, it must be built inside nkx_ui_property_grid (a debug build fails a check outside one; a
     * release build does nothing and returns an empty result). The result's mouse fields and bounds are the value's
     * cell, not the name's.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The text, edited in place.
     * @return The row's result; it tests true in a frame the text changed. `active` is always false.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, std::string& value);
    /**
     * @brief A check box row: the value as a check box without a label.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The value, toggled in place.
     * @return The row's result (the check box's, over the value's cell); it tests true in a frame the value changed.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, bool& value);
    /**
     * @brief An integer row: Nuklear's number field (drag it, click its arrows, or click to type).
     *
     * The field takes the keyboard's focus as the other rows do (Tab, a click); focused and not being typed into,
     * Up and Right step the value forward and Down and Left back, within the range.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The value, edited in place.
     * @param range The range and step.
     * @return The row's result; it tests true in a frame the value changed.
     * @pre `range.min <= range.max` and `range.step > 0`: a debug build fails a check otherwise.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, int& value, number_range<int> range);
    /**
     * @brief As above, for a float.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The value, edited in place. A NaN that stays NaN is not reported changed.
     * @param range The range and step.
     * @return The row's result; it tests true in a frame the value changed.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, float& value, number_range<float> range);
    /**
     * @brief As above, for a double, edited at a double's precision.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The value, edited in place. A NaN that stays NaN is not reported changed.
     * @param range The range and step.
     * @return The row's result; it tests true in a frame the value changed.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, double& value, number_range<double> range);
    /**
     * @brief A choice row: a drop-down list (combo box) of `choices`.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The index of the choice made, in `choices`.
     * @param choices The choices' texts.
     * @return The row's result; it tests true in a frame the choice changed.
     */
    NKX_UI_EXPORT nkx::widget_result property_row(context& ui, std::string_view name, int& value, string_list choices);

    /**
     * @brief A choice row over an enumeration that declares its choices (nkx::choices_for): its editor lists their
     * texts in the declared order and sets `value` to the value of the item chosen.
     *
     * @code
     * nkx::ui::property_row(ui, "Stance", unit.stance);
     * @endcode
     *
     * @param ui The toolkit context.
     * @param name The row's name, unique within its section.
     * @param[in,out] value The chosen value; a value no choice has shows an empty editor.
     * @return The row's result; it tests true in a frame the value changed.
     * @pre The choices' values are distinct, as the list picks by position (a debug build traps otherwise).
     */
    template<nkx::has_choices E>
    nkx::widget_result property_row(context& ui, std::string_view name, E& value) {
        return nkx::detail::choices_hook::pick_by_index(value, [&](int& index, const auto& texts) {
            return property_row(ui, name, index, texts);
        });
    }

    namespace detail {
        /// A number property_row edits through its int or double row (not bool, not a character type)
        template<typename T>
        concept property_number =
            (std::integral<T> || std::floating_point<T>) && !std::same_as<T, int> && !std::same_as<T, float> &&
            !std::same_as<T, double> && !std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, wchar_t> &&
            !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>;
    }

    /**
     * @brief A number row for any other integral or floating-point type (not bool or a character type).
     *
     * Integers go through the int row: a value outside int's range shows clamped to it, and an edit writes the
     * clamped value back. Floating-point types go through the double row: a long double is edited at a double's
     * precision, clamped to a double's range. A positive step too small for a double is raised to the smallest
     * positive double. The variable is written only in a frame the row reports a change.
     * @tparam T An integral or floating-point type other than int, float, double, bool and the character types.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column, and its identity within the section.
     * @param[in,out] value The value, edited in place.
     * @param range The range and step, in `T` (not deduced from it).
     * @return The row's result; it tests true in a frame the value changed.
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
    /**
     * @brief A read-only text row.
     *
     * It has its own name so that a const string never becomes a read-only row by mistake: passing one to
     * property_row does not compile.
     * @param ui The toolkit context.
     * @param name The row's name: shown in the names' column.
     * @param text The value shown.
     * @return The label's result over the value's cell: never changed or active; its hover and bounds.
     */
    NKX_UI_EXPORT nkx::widget_result property_text(context& ui, std::string_view name, std::string_view text);

    /**
     * @brief Returns the state the toolkit keeps for the property grid `name` (its sections closed), to read or
     * change it outside the grid's scope.
     *
     * Call it inside the grid's window, within the same identity scope as the grid. A debug build fails a check
     * outside any window.
     */
    [[nodiscard]] NKX_UI_EXPORT property_grid_state& property_grid_state_of(context& ui, id name);
}

/**
 * @brief Opens a property grid; its body (sections and rows) runs while the grid shows.
 *
 * Forms: `nkx_ui_property_grid(ui, name)`, `nkx_ui_property_grid(ui, name, options)`,
 * `nkx_ui_property_grid(ui, name, state)` and `nkx_ui_property_grid(ui, name, state, options)`, as the
 * nkx::ui::property_grid constructors take them. An `else` after the block doesn't compile.
 * @code
 * nkx_ui_property_grid(ui, "props", {.name_ratio = 0.35f}) {
 *     nkx_ui_property_section(ui, "Window") {
 *         nkx::ui::property_row(ui, "Title", title);
 *         nkx::ui::property_row(ui, "Width", w, {0, 4096, 1});
 *     }
 * }
 * @endcode
 */
#define nkx_ui_property_grid(toolkit, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::property_grid, nkx_ui_property_grid_, toolkit, __VA_ARGS__)

/**
 * @brief A collapsible section of the enclosing nkx_ui_property_grid, titled `title`; its body (the section's rows)
 * runs while it is open.
 * @code
 * nkx_ui_property_section(ui, "Layout") {
 *     nkx::ui::property_row(ui, "Margin", margin, {0, 64, 1});
 * }
 * @endcode
 */
#define nkx_ui_property_section(toolkit, title) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::property_section, nkx_ui_property_section_, toolkit, title)
