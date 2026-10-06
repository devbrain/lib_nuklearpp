#pragma once

/**
 * @file string_list.hh
 * @brief A list of strings as a parameter: a braced list of literals, a vector of strings, a span of string views,
 * an array of C strings, read in place (docs/design/toolkit.md §14.2)
 */

#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <string_view>
#include <type_traits>

namespace nkx::ui {
    namespace detail {
        /// A range string_list can read in place: random access and sized, its elements lvalues that convert to
        /// string_view, or string_view / C string values (a range of strings by value would leave a view dangling)
        template<typename R>
        concept string_source =
            std::ranges::random_access_range<const R> && std::ranges::sized_range<const R> &&
            (std::is_lvalue_reference_v<std::ranges::range_reference_t<const R>>
                 ? std::is_convertible_v<std::ranges::range_reference_t<const R>, std::string_view>
                 : (std::same_as<std::remove_cv_t<std::ranges::range_reference_t<const R>>, std::string_view> ||
                    std::same_as<std::remove_cv_t<std::ranges::range_reference_t<const R>>, const char*>));
    }

#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::lifetimebound)
#define NKX_UI_LIFETIMEBOUND [[clang::lifetimebound]]
#endif
#endif
#ifndef NKX_UI_LIFETIMEBOUND
#define NKX_UI_LIFETIMEBOUND
#endif

    /**
     * @brief A non-owning, non-allocating view of a list of strings: valid while the strings are, as a string_view
     * is. `{"OK", "Cancel"}`, a `std::vector<std::string>`, a `std::span<const std::string_view>`, a
     * `std::array<const char*, N>` all convert to it.
     *
     * A contiguous range is read through its elements, so a list made from a temporary span of a vector stays valid
     * while the vector does. A non-contiguous one (a deque, a view) is read through the range object itself, which
     * must outlive the list. A braced list lives until the end of the full expression: pass it to a call, don't
     * keep it (`string_list l = {"a", "b"};` dangles, as a string_view of a temporary would).
     */
    class string_list {
        public:
            using accessor = std::string_view (*)(const void*, std::size_t);

            string_list() noexcept = default;

            /// A braced list: its array (the list object itself ends with this constructor)
            // NOLINTNEXTLINE(google-explicit-constructor)
            string_list(std::initializer_list<std::string_view> items NKX_UI_LIFETIMEBOUND) noexcept
                : m_source(items.begin()),
                  m_size(items.size()),
                  m_at(&view_at) {
            }

            /// A range of strings, read in place
            template<typename R>
                requires(detail::string_source<R> && !std::same_as<std::remove_cvref_t<R>, string_list> &&
                         !std::is_convertible_v<const R&, std::string_view>)
            string_list(const R& range NKX_UI_LIFETIMEBOUND) noexcept // NOLINT(google-explicit-constructor)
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

            [[nodiscard]] std::size_t size() const noexcept { return m_size; }
            [[nodiscard]] bool empty() const noexcept { return m_size == 0; }
            [[nodiscard]] std::string_view operator[](std::size_t i) const { return m_at(m_source, i); }

            /// Iteration: the elements as string_views (random access; an iterator outlives its list object)
            class iterator {
                public:
                    using value_type = std::string_view;
                    using difference_type = std::ptrdiff_t;
                    using iterator_category = std::input_iterator_tag; // yields values (C++17's categories)
                    using iterator_concept = std::random_access_iterator_tag;

                    iterator() noexcept = default;
                    iterator(const void* source, accessor at, std::size_t i) noexcept
                        : m_source(source),
                          m_at(at),
                          m_i(static_cast<difference_type>(i)) {
                    }
                    [[nodiscard]] std::string_view operator*() const {
                        return m_at(m_source, static_cast<std::size_t>(m_i));
                    }
                    [[nodiscard]] std::string_view operator[](difference_type n) const {
                        return m_at(m_source, static_cast<std::size_t>(m_i + n));
                    }
                    iterator& operator++() noexcept { ++m_i; return *this; }
                    iterator operator++(int) noexcept { iterator before = *this; ++m_i; return before; }
                    iterator& operator--() noexcept { --m_i; return *this; }
                    iterator operator--(int) noexcept { iterator before = *this; --m_i; return before; }
                    iterator& operator+=(difference_type n) noexcept { m_i += n; return *this; }
                    iterator& operator-=(difference_type n) noexcept { m_i -= n; return *this; }
                    [[nodiscard]] friend iterator operator+(iterator it, difference_type n) noexcept { return it += n; }
                    [[nodiscard]] friend iterator operator+(difference_type n, iterator it) noexcept { return it += n; }
                    [[nodiscard]] friend iterator operator-(iterator it, difference_type n) noexcept { return it -= n; }
                    [[nodiscard]] friend difference_type operator-(const iterator& a, const iterator& b) noexcept {
                        return a.m_i - b.m_i;
                    }
                    [[nodiscard]] friend bool operator==(const iterator& a, const iterator& b) noexcept {
                        return a.m_i == b.m_i;
                    }
                    [[nodiscard]] friend auto operator<=>(const iterator& a, const iterator& b) noexcept {
                        return a.m_i <=> b.m_i;
                    }

                private:
                    const void* m_source{nullptr};
                    accessor m_at{nullptr};
                    difference_type m_i{0};
            };
            [[nodiscard]] iterator begin() const noexcept { return {m_source, m_at, 0}; }
            [[nodiscard]] iterator end() const noexcept { return {m_source, m_at, m_size}; }

        private:
            static std::string_view view_at(const void* source, std::size_t i) noexcept {
                return static_cast<const std::string_view*>(source)[i];
            }

            const void* m_source{nullptr};
            std::size_t m_size{0};
            accessor m_at{&view_at};
    };
}

/// Its iterators read the strings, not the list object: they outlive a temporary list
template<>
inline constexpr bool std::ranges::enable_borrowed_range<nkx::ui::string_list> = true;
