#pragma once

/**
 * @file string_list.hh
 * @brief nkx::ui::string_list: one parameter type for a list of strings, read in place without copying.
 *
 * Toolkit functions that take a list of strings (combo boxes, tab bars, list rows, dialog buttons, property grid
 * choices) take a string_list. A braced list of literals, a `std::vector<std::string>`, a
 * `std::span<const std::string_view>` or a `std::array<const char*, N>` all convert to it, and none is copied:
 * the list reads the caller's strings where they are.
 *
 * @code
 * nkx::ui::combo_box(ui, "size", size, {"Small", "Medium", "Large"});   // a braced list
 * std::vector<std::string> fonts = list_fonts();
 * nkx::ui::combo_box(ui, "font", font, fonts);                          // a vector, not copied
 * @endcode
 */

#include <nuklearpp/detail/string.hh>

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <string_view>
#include <type_traits>

namespace nkx::ui {
    class string_list;

    namespace detail {
        /// A range string_list can read in place: a random-access, sized range whose elements are lvalue strings
        /// or string_view / const char* values (nothing made on the fly), convertible to string_view.
        template<typename R>
        concept string_source = nkx::detail::in_place_text_range<R> &&
                                std::is_convertible_v<std::ranges::range_reference_t<const R>, std::string_view>;

        /// A range a string_list is made from: a string_source that is neither a string_list nor one string.
        template<typename R>
        concept list_source = string_source<R> && !std::same_as<std::remove_cvref_t<R>, string_list> &&
                              !std::is_convertible_v<const R&, std::string_view>;

        /// A source whose strings outlive the range object: a borrowed contiguous range (a span, a ref_view), which
        /// string_list reads through its elements.
        template<typename R>
        concept strings_outlive_range = std::ranges::contiguous_range<const R> && std::ranges::borrowed_range<R>;
    }

#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::lifetimebound)
/// Marks a parameter whose referent the result refers to (Clang's lifetimebound, where available), so the compiler
/// can warn when a string_list outlives a temporary it was made from.
#define NKX_UI_LIFETIMEBOUND [[clang::lifetimebound]]
#endif
#endif
#ifndef NKX_UI_LIFETIMEBOUND
// Empty where the attribute isn't available
#define NKX_UI_LIFETIMEBOUND
#endif

    /**
     * @brief A non-owning, non-allocating view of a list of strings: valid while the strings are, as a string_view
     * is. `{"OK", "Cancel"}`, a `std::vector<std::string>`, a `std::span<const std::string_view>`, a
     * `std::array<const char*, N>` all convert to it.
     *
     * It holds a pointer to where it reads, the count, and a function that reads element *i* as a string_view.
     *
     * A contiguous range is read through its elements, so a list made from a temporary span of a vector stays valid
     * while the vector does. A non-contiguous one (a deque, a view) is read through the range object itself, which
     * must outlive the list. A braced list lives until the end of the full expression: pass it to a call, don't
     * keep it (`string_list l = {"a", "b"};` dangles, as a string_view of a temporary would). With Clang, a list kept
     * from a temporary its strings die with (a braced list, a vector, a deque) warns; one kept from a temporary span
     * doesn't.
     *
     * Its iterators read the strings, not the list object, so they stay valid after a temporary list ends (it is a
     * borrowed range).
     */
    class string_list {
        public:
            /// The function that reads element `i` of the source as a string_view.
            using accessor = std::string_view (*)(const void*, std::size_t);

            /// Makes an empty list.
            string_list() noexcept = default;

            /**
             * @brief Views a braced list, `{"OK", "Cancel"}`.
             *
             * It keeps the list's underlying array, not the initializer_list object (which ends with this
             * constructor); the array lives until the end of the full expression the braces are in.
             * @param items The strings.
             */
            // NOLINTNEXTLINE(google-explicit-constructor)
            string_list(std::initializer_list<std::string_view> items NKX_UI_LIFETIMEBOUND) noexcept
                : m_source(items.begin()),
                  m_size(items.size()),
                  m_at(&view_at) {
            }

            /**
             * @brief Views a range of strings, read in place (a span: the overload below).
             *
             * A contiguous range (a vector, an array, a C array) is read through its elements; they are the range's
             * own, so a list made from a temporary one is valid only to the end of the full expression (with Clang,
             * one kept from it warns). Any other random-access, sized range (a deque, a view) is read through the
             * range object, which must outlive the list. Elements are read as const.
             * @tparam R A random-access, sized range whose elements are lvalues convertible to string_view, or
             * string_view or const char* values; not itself convertible to string_view (a single string is not a
             * list).
             * @param range The strings; they must outlive the list.
             */
            template<typename R>
                requires(detail::list_source<R> && !detail::strings_outlive_range<R>)
            string_list(const R& range NKX_UI_LIFETIMEBOUND) noexcept // NOLINT(google-explicit-constructor)
                : string_list(from_range{}, range) {
            }

            /**
             * @brief Views a span of strings, or another borrowed contiguous range (a `ref_view`), read through its
             * elements.
             *
             * The strings outlive the range object, so it may be a temporary: the list isn't bound to it (with
             * Clang, a list kept from a temporary vector or array warns; one kept from a temporary span doesn't).
             * @tparam R A borrowed contiguous range whose elements are convertible to string_view.
             * @param range The strings' range; the strings must outlive the list.
             */
            template<typename R>
                requires(detail::list_source<R> && detail::strings_outlive_range<R>)
            string_list(const R& range) noexcept // NOLINT(google-explicit-constructor)
                : string_list(from_range{}, range) {
            }

            /// Returns the number of strings.
            [[nodiscard]] std::size_t size() const noexcept { return m_size; }
            /// Returns true if the list has no strings.
            [[nodiscard]] bool empty() const noexcept { return m_size == 0; }
            /**
             * @brief Returns string `i`.
             * @pre `i < size()`; it is not checked.
             */
            [[nodiscard]] std::string_view operator[](std::size_t i) const { return m_at(m_source, i); }

            /**
             * @brief A random-access iterator over the list's strings, yielding them as string_view values.
             *
             * It refers to the strings, not to the list object, so it outlives the list it came from. Iterators
             * compare by index: compare only iterators of the same list.
             */
            class iterator {
                public:
                    using value_type = std::string_view;      ///< The type of the strings yielded.
                    using difference_type = std::ptrdiff_t;   ///< The distance between two iterators.
                    /// Input only by C++17's categories, since dereferencing yields a value, not a reference.
                    using iterator_category = std::input_iterator_tag; // yields values (C++17's categories)
                    using iterator_concept = std::random_access_iterator_tag; ///< Random access by C++20's concepts.

                    /// Makes a singular iterator, usable only to be assigned to.
                    iterator() noexcept = default;
                    /**
                     * @brief Makes an iterator at element `i` of a source.
                     * @param source Where the strings are read from (as string_list keeps it).
                     * @param at The function reading an element of `source`.
                     * @param i The element's index (the size for the end).
                     */
                    iterator(const void* source, accessor at, std::size_t i) noexcept
                        : m_source(source),
                          m_at(at),
                          m_i(static_cast<difference_type>(i)) {
                    }
                    /// Returns the string at the iterator.
                    [[nodiscard]] std::string_view operator*() const {
                        return m_at(m_source, static_cast<std::size_t>(m_i));
                    }
                    /// Returns the string `n` elements from the iterator.
                    [[nodiscard]] std::string_view operator[](difference_type n) const {
                        return m_at(m_source, static_cast<std::size_t>(m_i + n));
                    }
                    /// Moves to the next string.
                    iterator& operator++() noexcept { ++m_i; return *this; }
                    /// Moves to the next string; returns the iterator as it was.
                    iterator operator++(int) noexcept { iterator before = *this; ++m_i; return before; }
                    /// Moves to the previous string.
                    iterator& operator--() noexcept { --m_i; return *this; }
                    /// Moves to the previous string; returns the iterator as it was.
                    iterator operator--(int) noexcept { iterator before = *this; --m_i; return before; }
                    /// Moves `n` strings forward (negative: back).
                    iterator& operator+=(difference_type n) noexcept { m_i += n; return *this; }
                    /// Moves `n` strings back (negative: forward).
                    iterator& operator-=(difference_type n) noexcept { m_i -= n; return *this; }
                    /// Returns an iterator `n` strings after `it`.
                    [[nodiscard]] friend iterator operator+(iterator it, difference_type n) noexcept { return it += n; }
                    /// Returns an iterator `n` strings after `it`.
                    [[nodiscard]] friend iterator operator+(difference_type n, iterator it) noexcept { return it += n; }
                    /// Returns an iterator `n` strings before `it`.
                    [[nodiscard]] friend iterator operator-(iterator it, difference_type n) noexcept { return it -= n; }
                    /// Returns the number of strings from `b` to `a`.
                    [[nodiscard]] friend difference_type operator-(const iterator& a, const iterator& b) noexcept {
                        return a.m_i - b.m_i;
                    }
                    /// Returns true if both iterators are at the same index.
                    [[nodiscard]] friend bool operator==(const iterator& a, const iterator& b) noexcept {
                        return a.m_i == b.m_i;
                    }
                    /// Orders iterators by index.
                    [[nodiscard]] friend auto operator<=>(const iterator& a, const iterator& b) noexcept {
                        return a.m_i <=> b.m_i;
                    }

                private:
                    const void* m_source{nullptr};
                    accessor m_at{nullptr};
                    difference_type m_i{0};
            };
            /// Returns an iterator at the first string.
            [[nodiscard]] iterator begin() const noexcept { return {m_source, m_at, 0}; }
            /// Returns an iterator past the last string.
            [[nodiscard]] iterator end() const noexcept { return {m_source, m_at, m_size}; }

        private:
            /// Selects the constructor both range constructors delegate to.
            struct from_range {};

            /// Views a range: through its elements if it is contiguous, else through the range object.
            template<typename R>
            string_list(from_range, const R& range) noexcept
                : m_size(static_cast<std::size_t>(std::ranges::size(range))) {
                if constexpr (std::ranges::contiguous_range<const R>) {
                    // Its elements, not the range: a span or view object may be a temporary. Read as const: a span's
                    // constness is shallow (std::span<std::string>'s elements are mutable)
                    using element = std::remove_cvref_t<std::ranges::range_reference_t<const R>>;
                    m_source = std::ranges::data(range);
                    m_at = [](const void* source, std::size_t i) -> std::string_view {
                        return std::string_view(static_cast<const element*>(source)[i]);
                    };
                } else {
                    m_source = &range;
                    m_at = [](const void* source, std::size_t i) -> std::string_view {
                        const R& r = *static_cast<const R*>(source);
                        return std::string_view(
                            std::ranges::begin(r)[static_cast<std::ranges::range_difference_t<const R>>(i)]);
                    };
                }
            }

            static std::string_view view_at(const void* source, std::size_t i) noexcept {
                return static_cast<const std::string_view*>(source)[i];
            }

            const void* m_source{nullptr};
            std::size_t m_size{0};
            accessor m_at{&view_at};
    };
}

// string_list is a borrowed range: its iterators read the strings, not the list object, so they outlive a
// temporary list. (Hidden from Doxygen, which can't place a specialization in namespace std.)
/// @cond NKX_STD_SPECIALIZATIONS
template<>
inline constexpr bool std::ranges::enable_borrowed_range<nkx::ui::string_list> = true;
/// @endcond
