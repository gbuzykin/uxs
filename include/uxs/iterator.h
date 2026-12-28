#pragma once

#include "type_traits.h"

#include <cassert>  // IWYU pragma: keep
#include <iterator>
#include <limits>  // IWYU pragma: keep
#include <memory>
#include <utility>

#if UXS_ITERATOR_DEBUG_LEVEL != 0
#    define uxs_iterator_assert(cond) assert(cond)
#else  // UXS_ITERATOR_DEBUG_LEVEL != 0
#    define uxs_iterator_assert(cond) ((void)0)
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0

#if __cplusplus < 201402L && !defined(__cpp_lib_make_reverse_iterator)
namespace std {
template<typename Iter>
std::reverse_iterator<Iter> make_reverse_iterator(Iter it) {
    return std::reverse_iterator<Iter>(it);
}
}  // namespace std
#endif  // make reverse iterator

namespace est {

#if __cplusplus < 201703L
constexpr std::size_t dynamic_extent = ~std::size_t(0);
#else   // __cplusplus < 201703L
constexpr std::size_t dynamic_extent = std::numeric_limits<std::size_t>::max();
#endif  // __cplusplus < 201703L

//-----------------------------------------------------------------------------
// Iterator traits

template<typename Iter>
using is_input_iterator =
    std::is_base_of<std::input_iterator_tag, typename std::iterator_traits<Iter>::iterator_category>;

template<typename Iter>
using is_forward_iterator =
    std::is_base_of<std::forward_iterator_tag, typename std::iterator_traits<Iter>::iterator_category>;

template<typename Iter>
using is_bidirectional_iterator =
    std::is_base_of<std::bidirectional_iterator_tag, typename std::iterator_traits<Iter>::iterator_category>;

template<typename Iter>
using is_random_access_iterator =
    std::is_base_of<std::random_access_iterator_tag, typename std::iterator_traits<Iter>::iterator_category>;

template<typename Iter, typename = void>
struct is_input_or_output_iterator : std::false_type {};
template<typename Iter>
struct is_input_or_output_iterator<Iter, std::void_t<decltype(*std::declval<Iter&>()++)>> : std::true_type {};

template<typename Iter, typename Ty, typename = void>
struct is_output_iterator : std::false_type {};
template<typename Iter, typename Ty>
struct is_output_iterator<Iter, Ty, std::void_t<decltype(*std::declval<Iter&>()++ = std::declval<Ty>())>>
    : std::true_type {};

#if __cplusplus >= 201402L
template<typename Iter>
constexpr bool is_input_iterator_v = is_input_iterator<Iter>::value;
template<typename Iter>
constexpr bool is_forward_iterator_v = is_forward_iterator<Iter>::value;
template<typename Iter>
constexpr bool is_bidirectional_iterator_v = is_bidirectional_iterator<Iter>::value;
template<typename Iter>
constexpr bool is_random_access_iterator_v = is_random_access_iterator<Iter>::value;
template<typename Iter>
constexpr bool is_input_or_output_iterator_v = is_input_or_output_iterator<Iter>::value;
template<typename Iter, typename Ty>
constexpr bool is_output_iterator_v = is_output_iterator<Iter, Ty>::value;
#endif  // __cplusplus >= 201402L

template<typename Iter, typename = void>
struct iterator_value {};
template<typename Iter>
struct iterator_value<Iter, std::void_t<std::remove_cvref_t<decltype(*std::declval<Iter&>())>>> {
    using type = std::remove_cvref_t<decltype(*std::declval<Iter&>())>;
};
template<typename Iter>
using iterator_value_t = typename iterator_value<Iter>::type;

//-----------------------------------------------------------------------------
// Iterator range

template<typename Range, typename = void>
struct range_element {};
template<typename Range>
struct range_element<Range, std::void_t<decltype(*std::end(std::declval<Range&>()))>> {
    using type = std::remove_cvref_t<decltype(*std::end(std::declval<Range&>()))>;
};
template<typename Range>
using range_element_t = typename range_element<Range>::type;

template<typename Range, typename Ty, typename = void>
struct is_contiguous_range : std::false_type {};
#if __cplusplus < 201703L
template<typename Range, typename Ty>
struct is_contiguous_range<Range, Ty,
                           std::enable_if_t<std::is_convertible<
                               decltype(std::declval<Range&>().data() + std::declval<Range&>().size()), Ty*>::value>>
    : std::true_type {};
#else   // __cplusplus < 201703L
template<typename Range, typename Ty>
struct is_contiguous_range<
    Range, Ty,
    std::enable_if_t<
        std::is_convertible<decltype(std::data(std::declval<Range&>()) + std::size(std::declval<Range&>())), Ty*>::value>>
    : std::true_type {};
#endif  // __cplusplus < 201703L

template<typename Iter>
class iterator_range {
 public:
    using iterator = Iter;
    UXS_CONSTEXPR iterator_range(Iter first, Iter last) : first_(first), last_(last) {}
    UXS_CONSTEXPR Iter begin() const { return first_; }
    UXS_CONSTEXPR Iter end() const { return last_; }
    UXS_CONSTEXPR bool empty() const { return first_ == last_; }

 private:
    Iter first_;
    Iter last_;
};

template<typename Iter>
UXS_CONSTEXPR iterator_range<Iter> make_range(Iter first, Iter last) {
    return {first, last};
}

template<typename Iter>
UXS_CONSTEXPR iterator_range<Iter> make_range(const std::pair<Iter, Iter>& p) {
    return {p.first, p.second};
}

template<typename Range>
UXS_CONSTEXPR auto make_range(Range&& r) -> iterator_range<decltype(std::end(r))> {
    return {std::begin(r), std::end(r)};
}

template<typename Iter>
UXS_CONSTEXPR iterator_range<std::reverse_iterator<Iter>> make_reverse_range(Iter first, Iter last) {
    return {std::make_reverse_iterator(last), std::make_reverse_iterator(first)};
}

template<typename Iter>
UXS_CONSTEXPR iterator_range<std::reverse_iterator<Iter>> make_reverse_range(const std::pair<Iter, Iter>& p) {
    return {std::make_reverse_iterator(p.second), std::make_reverse_iterator(p.first)};
}

template<typename Range>
UXS_CONSTEXPR auto make_reverse_range(Range&& r) -> iterator_range<std::reverse_iterator<decltype(std::end(r))>> {
    return {std::make_reverse_iterator(std::end(r)), std::make_reverse_iterator(std::begin(r))};
}

template<typename Iter, typename = std::enable_if_t<is_random_access_iterator<Iter>::value>>
UXS_CONSTEXPR iterator_range<Iter> make_subrange(const std::pair<Iter, Iter>& p, std::size_t offset,
                                                 std::size_t count = dynamic_extent) {
    const std::size_t sz = static_cast<std::size_t>(p.second - p.first);
    offset = offset < sz ? offset : sz;
    return {p.first + offset, p.first + (count < sz - offset ? offset + count : sz)};
}

template<typename Range>
UXS_CONSTEXPR auto make_subrange(Range&& r, std::size_t offset, std::size_t count = dynamic_extent)
    -> std::enable_if_t<is_random_access_iterator<decltype(std::end(r))>::value, iterator_range<decltype(std::end(r))>> {
    const std::size_t sz = static_cast<std::size_t>(std::end(r) - std::begin(r));
    offset = offset < sz ? offset : sz;
    return {std::begin(r) + offset, std::begin(r) + (count < sz - offset ? offset + count : sz)};
}

template<typename IterL, typename IterR>
UXS_CONSTEXPR bool operator==(const iterator_range<IterL>& lhs, const iterator_range<IterR>& rhs) {
    return std::begin(lhs) == std::begin(rhs) && std::end(lhs) == std::end(rhs);
}
template<typename IterL, typename IterR>
UXS_CONSTEXPR bool operator!=(const iterator_range<IterL>& lhs, const iterator_range<IterR>& rhs) {
    return !(lhs == rhs);
}

//-----------------------------------------------------------------------------
// Input iterator facade

template<typename Iter, typename ValTy, typename Tag, typename RefTy, typename PtrTy, typename DiffTy = std::ptrdiff_t>
class input_iterator_facade {
 private:
    input_iterator_facade() noexcept = default;
    friend Iter;

 public:
    using iterator_category = Tag;
    using value_type = ValTy;
    using difference_type = DiffTy;
    using reference = RefTy;
    using pointer = PtrTy;

    UXS_CONSTEXPR Iter& operator++() noexcept(noexcept(std::declval<Iter&>().increment())) {
        static_cast<Iter&>(*this).increment();
        return static_cast<Iter&>(*this);
    }

    UXS_CONSTEXPR Iter operator++(int) noexcept(noexcept(std::declval<Iter&>().increment())) {
        auto it = static_cast<Iter&>(*this);
        static_cast<Iter&>(*this).increment();
        return it;
    }

    UXS_CONSTEXPR Iter& operator--() noexcept(noexcept(std::declval<Iter&>().decrement())) {
        static_cast<Iter&>(*this).decrement();
        return static_cast<Iter&>(*this);
    }

    UXS_CONSTEXPR Iter operator--(int) noexcept(noexcept(std::declval<Iter&>().decrement())) {
        auto it = static_cast<Iter&>(*this);
        static_cast<Iter&>(*this).decrement();
        return it;
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator+=(difference_type j) noexcept(noexcept(std::declval<Iter&>().advance(j)))
        -> type_identity_t<Iter&, decltype(std::declval<Iter_&>().advance(j))> {
        static_cast<Iter&>(*this).advance(j);
        return static_cast<Iter&>(*this);
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator+(difference_type j) const noexcept(noexcept(std::declval<Iter&>().advance(j)))
        -> type_identity_t<Iter, decltype(std::declval<Iter_&>().advance(j))> {
        auto it = static_cast<const Iter&>(*this);
        it.advance(j);
        return it;
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator-=(difference_type j) noexcept(noexcept(std::declval<Iter&>().advance(j)))
        -> type_identity_t<Iter&, decltype(std::declval<Iter_&>().advance(j))> {
        static_cast<Iter&>(*this).advance(-j);
        return static_cast<Iter&>(*this);
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator-(difference_type j) const noexcept(noexcept(std::declval<Iter&>().advance(j)))
        -> type_identity_t<Iter, decltype(std::declval<Iter_&>().advance(j))> {
        auto it = static_cast<const Iter&>(*this);
        it.advance(-j);
        return it;
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator*() const noexcept(noexcept(std::declval<const Iter&>().dereference()))
        -> decltype(std::declval<const Iter_&>().dereference()) {
        return static_cast<const Iter&>(*this).dereference();
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator->() const noexcept(noexcept(std::addressof(*std::declval<const Iter&>())))
        -> decltype(std::addressof(*std::declval<const Iter_&>())) {
        return std::addressof(**this);
    }

    template<typename Iter_ = Iter>
    UXS_CONSTEXPR auto operator[](difference_type j) const noexcept(noexcept(*(std::declval<const Iter&>() + j)))
        -> decltype(*(std::declval<const Iter_&>() + j)) {
        return *(*this + j);
    }
};

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator==(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(std::declval<const IterL&>().is_equal_to(std::declval<const IterR&>())))
    -> decltype(static_cast<const IterL&>(lhs).is_equal_to(static_cast<const IterR&>(rhs))) {
    return static_cast<const IterL&>(lhs).is_equal_to(static_cast<const IterR&>(rhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator!=(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(!std::declval<const IterL&>().is_equal_to(std::declval<const IterR&>())))
    -> decltype(!static_cast<const IterL&>(lhs).is_equal_to(static_cast<const IterR&>(rhs))) {
    return !static_cast<const IterL&>(lhs).is_equal_to(static_cast<const IterR&>(rhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator<(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(std::declval<const IterL&>().is_less_than(std::declval<const IterR&>())))
    -> decltype(static_cast<const IterL&>(lhs).is_less_than(static_cast<const IterR&>(rhs))) {
    return static_cast<const IterL&>(lhs).is_less_than(static_cast<const IterR&>(rhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator<=(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(!std::declval<const IterR&>().is_less_than(std::declval<const IterL&>())))
    -> decltype(!static_cast<const IterR&>(rhs).is_less_than(static_cast<const IterL&>(lhs))) {
    return !static_cast<const IterR&>(rhs).is_less_than(static_cast<const IterL&>(lhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator>(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(std::declval<const IterR&>().is_less_than(std::declval<const IterL&>())))
    -> decltype(static_cast<const IterR&>(rhs).is_less_than(static_cast<const IterL&>(lhs))) {
    return static_cast<const IterR&>(rhs).is_less_than(static_cast<const IterL&>(lhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator>=(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(!std::declval<const IterL&>().is_less_than(std::declval<const IterR&>())))
    -> decltype(!static_cast<const IterL&>(lhs).is_less_than(static_cast<const IterR&>(rhs))) {
    return !static_cast<const IterL&>(lhs).is_less_than(static_cast<const IterR&>(rhs));
}

template<typename IterL, typename ValTy, typename Tag, typename RefTyL, typename PtrTyL, typename DiffTy,
         typename IterR, typename RefTyR, typename PtrTyR>
UXS_CONSTEXPR auto operator-(
    const input_iterator_facade<IterL, ValTy, Tag, RefTyL, PtrTyL, DiffTy>& lhs,
    const input_iterator_facade<IterR, ValTy, Tag, RefTyR, PtrTyR, DiffTy>&
        rhs) noexcept(noexcept(std::declval<const IterR&>().distance_to(std::declval<const IterL&>())))
    -> decltype(static_cast<const IterR&>(rhs).distance_to(static_cast<const IterL&>(lhs))) {
    return static_cast<const IterR&>(rhs).distance_to(static_cast<const IterL&>(lhs));
}

template<typename Iter, typename ValTy, typename Tag, typename RefTy, typename PtrTy, typename DiffTy>
UXS_CONSTEXPR auto operator+(typename input_iterator_facade<Iter, ValTy, Tag, RefTy, PtrTy, DiffTy>::difference_type j,
                             const input_iterator_facade<Iter, ValTy, Tag, RefTy, PtrTy, DiffTy>&
                                 it) noexcept(noexcept(std::declval<Iter&>().advance(j)))
    -> type_identity_t<Iter, decltype(std::declval<Iter&>().advance(j))> {
    auto result = static_cast<const Iter&>(it);
    result.advance(j);
    return result;
}

template<typename Traits, typename Iter, typename Tag, bool Const>
using container_iterator_facade =
    input_iterator_facade<Iter, typename Traits::value_type, Tag,
                          std::conditional_t<Const, typename Traits::const_reference, typename Traits::reference>,
                          std::conditional_t<Const, typename Traits::const_pointer, typename Traits::pointer>,
                          typename Traits::difference_type>;

//-----------------------------------------------------------------------------
// Output iterator facade

template<typename Func>
class output_iterator_facade {
 private:
    output_iterator_facade() noexcept = default;
    friend Func;

 public:
    using iterator_category = std::output_iterator_tag;
    using value_type = void;
    using difference_type = void;
    using reference = void;
    using pointer = void;

    template<typename Ty>
    UXS_CONSTEXPR output_iterator_facade& operator=(Ty&& v) {
        static_cast<Func&>(*this)(std::forward<Ty>(v));
        return *this;
    }

    UXS_CONSTEXPR output_iterator_facade& operator*() { return *this; }
    UXS_CONSTEXPR output_iterator_facade& operator++() { return *this; }
    UXS_CONSTEXPR output_iterator_facade operator++(int) { return *this; }
};

//-----------------------------------------------------------------------------
// Array iterator

namespace detail {
#if __cplusplus >= 202002L && defined(__cpp_concepts) && defined(__cpp_lib_ranges)
using array_iterator_tag = std::contiguous_iterator_tag;
#else   // concepts
using array_iterator_tag = std::random_access_iterator_tag;
#endif  // concepts
}  // namespace detail

template<typename Traits, bool Const>
class array_iterator
    : public container_iterator_facade<Traits, array_iterator<Traits, Const>, detail::array_iterator_tag, Const> {
 private:
    using super = container_iterator_facade<Traits, array_iterator, detail::array_iterator_tag, Const>;

 public:
    using reference = typename super::reference;
    using difference_type = typename super::difference_type;
    using underlying_ptr_t = typename Traits::underlying_ptr_t;

    array_iterator() noexcept = default;

#if UXS_ITERATOR_DEBUG_LEVEL != 0
    explicit array_iterator(underlying_ptr_t ptr, underlying_ptr_t begin, underlying_ptr_t end) noexcept
        : ptr_(ptr), begin_(begin), end_(end) {}
    template<bool Const_ = Const>
    array_iterator(const std::enable_if_t<Const_, array_iterator<Traits, false>>& other) noexcept
        : ptr_(other.ptr_), begin_(other.begin_), end_(other.end_) {}
    template<bool Const_ = Const>
    array_iterator& operator=(const std::enable_if_t<Const_, array_iterator<Traits, false>>& other) noexcept {
        ptr_ = other.ptr_;
        begin_ = other.begin_;
        end_ = other.end_;
        return *this;
    }
#else   // UXS_ITERATOR_DEBUG_LEVEL != 0
    explicit array_iterator(underlying_ptr_t ptr, underlying_ptr_t /*begin*/, underlying_ptr_t /*end*/) noexcept
        : ptr_(ptr) {}
    template<bool Const_ = Const>
    array_iterator(const std::enable_if_t<Const_, array_iterator<Traits, false>>& other) noexcept : ptr_(other.ptr_) {}
    template<bool Const_ = Const>
    array_iterator& operator=(const std::enable_if_t<Const_, array_iterator<Traits, false>>& other) noexcept {
        ptr_ = other.ptr_;
        return *this;
    }
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0

    void increment() noexcept {
        assert(ptr_ != nullptr);
        uxs_iterator_assert(begin_ <= ptr_ && ptr_ < end_);
        ++ptr_;
    }

    void decrement() noexcept {
        assert(ptr_ != nullptr);
        uxs_iterator_assert(begin_ < ptr_ && ptr_ <= end_);
        --ptr_;
    }

    void advance(difference_type j) noexcept {
        assert(j == 0 || ptr_ != nullptr);
        uxs_iterator_assert(j >= 0 ? begin_ <= ptr_ && end_ - ptr_ >= j : ptr_ - begin_ >= -j && ptr_ <= end_);
        ptr_ += j;
    }

    reference dereference() const noexcept {
        assert(ptr_ != nullptr);
        uxs_iterator_assert(begin_ <= ptr_ && ptr_ < end_);
        return *ptr_;
    }

    template<bool ConstOther>
    bool is_equal_to(const array_iterator<Traits, ConstOther>& other) const noexcept {
        assert((ptr_ == nullptr && other.ptr_ == nullptr) || (ptr_ != nullptr && other.ptr_ != nullptr));
        uxs_iterator_assert(begin_ == other.begin_ && end_ == other.end_);
        return ptr_ == other.ptr_;
    }

    template<bool ConstOther>
    bool is_less_than(const array_iterator<Traits, ConstOther>& other) const noexcept {
        assert((ptr_ == nullptr && other.ptr_ == nullptr) || (ptr_ != nullptr && other.ptr_ != nullptr));
        uxs_iterator_assert(begin_ == other.begin_ && end_ == other.end_);
        return ptr_ < other.ptr_;
    }

    template<bool ConstOther>
    difference_type distance_to(const array_iterator<Traits, ConstOther>& other) const noexcept {
        assert((ptr_ == nullptr && other.ptr_ == nullptr) || (ptr_ != nullptr && other.ptr_ != nullptr));
        uxs_iterator_assert(begin_ == other.begin_ && end_ == other.end_);
        return other.ptr_ - ptr_;
    }

    underlying_ptr_t ptr() const noexcept { return ptr_; }
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    underlying_ptr_t debug_begin() const noexcept { return begin_; }
    underlying_ptr_t debug_end() const noexcept { return end_; }
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0

 private:
    template<typename Traits_, bool Const_>
    friend class array_iterator;

    underlying_ptr_t ptr_{nullptr};
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    underlying_ptr_t begin_{nullptr};
    underlying_ptr_t end_{nullptr};
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0
};

//-----------------------------------------------------------------------------
// List iterator

template<typename Traits, bool Const>
class list_iterator
    : public container_iterator_facade<Traits, list_iterator<Traits, Const>, std::bidirectional_iterator_tag, Const> {
 private:
    using super = container_iterator_facade<Traits, list_iterator, std::bidirectional_iterator_tag, Const>;

 public:
    using reference = typename super::reference;
    using node_type = typename Traits::iterator_node_t;

    list_iterator() noexcept = default;
    explicit list_iterator(node_type* node) noexcept : node_(node) {}

    template<bool Const_ = Const>
    list_iterator(const std::enable_if_t<Const_, list_iterator<Traits, false>>& other) noexcept : node_(other.node_) {}
    template<bool Const_ = Const>
    list_iterator& operator=(const std::enable_if_t<Const_, list_iterator<Traits, false>>& other) noexcept {
        node_ = other.node_;
        return *this;
    }

    void increment() noexcept {
        assert(node_ != nullptr);
        uxs_iterator_assert(node_ != Traits::get_head(node_));
        node_ = Traits::get_next(node_);
    }

    void decrement() noexcept {
        assert(node_ != nullptr);
        uxs_iterator_assert(node_ != Traits::get_front(Traits::get_head(node_)));
        node_ = Traits::get_prev(node_);
    }

    template<bool ConstOther>
    bool is_equal_to(const list_iterator<Traits, ConstOther>& other) const noexcept {
        assert((node_ == nullptr && other.node_ == nullptr) || (node_ != nullptr && other.node_ != nullptr));
        uxs_iterator_assert(node_ == nullptr || Traits::get_head(node_) == Traits::get_head(other.node_));
        return node_ == other.node_;
    }

    reference dereference() const noexcept {
        assert(node_ != nullptr);
        uxs_iterator_assert(node_ != Traits::get_head(node_));
        return Traits::get_value(node_);
    }

    node_type* node() const noexcept { return node_; }

 private:
    template<typename Traits_, bool Const_>
    friend class list_iterator;

    node_type* node_ = nullptr;
};

}  // namespace est

#if __cplusplus >= 202002L && defined(__cpp_concepts) && defined(__cpp_lib_addressof_constexpr)
namespace std {
template<typename Traits, bool Const>
struct pointer_traits<est::array_iterator<Traits, Const>> {
    using pointer = est::array_iterator<Traits, Const>;
    using element_type = std::conditional_t<Const, const typename pointer::value_type, typename pointer::value_type>;
    using difference_type = typename pointer::difference_type;
    [[nodiscard]] static constexpr element_type* to_address(const pointer it) noexcept {
        return std::to_address(it.ptr());
    }
};
}  // namespace std
#endif  // pointer_traits
