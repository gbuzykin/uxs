#pragma once

#include "common.h"

#if (__cplusplus >= 201703L || defined(_LIBCPP_VERSION)) && UXS_HAS_INCLUDE(<string_view>)
#    include <string_view>  // IWYU pragma: export
#else                       // string view

#    include "except.h"
#    include "iterator.h"

#    include <algorithm>
#    include <functional>
#    include <string>

namespace std {
template<typename CharT, typename Traits = std::char_traits<CharT>>
class basic_string_view {
    static_assert(std::is_same<CharT, typename Traits::char_type>::value, "bad char_traits for basic_string_view");
    static_assert(!std::is_array<CharT>::value && std::is_trivial<CharT>::value && std::is_standard_layout<CharT>::value,
                  "the character type of basic_string_view must be a non-array trivial standard-layout type");

 private:
    struct iterator_traits {
        using value_type = CharT;
        using difference_type = std::ptrdiff_t;
        using pointer = CharT*;
        using const_pointer = const CharT*;
        using reference = CharT&;
        using const_reference = const CharT&;
        using underlying_ptr_t = const_pointer;
    };

 public:
    using value_type = CharT;
    using traits_type = Traits;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using pointer = CharT*;
    using const_pointer = const CharT*;
    using reference = CharT&;
    using const_reference = const CharT&;
    using const_iterator = est::array_iterator<iterator_traits, true>;
    using iterator = const_iterator;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;
    using reverse_iterator = const_reverse_iterator;

    enum : std::size_t { npos = std::string::npos };

    basic_string_view() noexcept = default;
    basic_string_view(const CharT* s, size_type count) : begin_(s), size_(count) {}
    basic_string_view(const CharT* s) : begin_(s) {
        for (; *s; ++s, ++size_) {}
    }
    template<typename Alloc>
    basic_string_view(const std::basic_string<CharT, Traits, Alloc>& s) noexcept
        : basic_string_view(s.data(), s.size()) {}

    bool empty() const noexcept { return size_ == 0; }
    size_type size() const noexcept { return size_; }
    size_type length() const noexcept { return size_; }

    explicit operator std::basic_string<CharT, Traits>() const { return basic_string<CharT, Traits>(begin_, size_); }

    const_iterator begin() const noexcept { return const_iterator(begin_, begin_, begin_ + size_); }
    const_iterator cbegin() const noexcept { return begin(); }

    const_iterator end() const noexcept { return const_iterator(begin_ + size_, begin_, begin_ + size_); }
    const_iterator cend() const noexcept { return end(); }

    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    const_reverse_iterator crbegin() const noexcept { return rbegin(); }

    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }
    const_reverse_iterator crend() const noexcept { return rend(); }

    const_reference operator[](size_type pos) const {
        assert(pos < size_);
        return begin_[pos];
    }
    const_reference at(size_type pos) const {
        if (pos >= size_) { uxs::report_index_out_of_range_error(); }
        return begin_[pos];
    }
    const_reference front() const {
        assert(size_ != 0);
        return begin_[0];
    }
    const_reference back() const {
        assert(size_ != 0);
        return *(begin_ + size_ - 1);
    }
    const_pointer data() const noexcept { return begin_; }

    void remove_prefix(size_type n) { begin_ += n, size_ -= n; }
    void remove_suffix(size_type n) { size_ -= n; }

    basic_string_view substr(size_type pos, size_type count = npos) const {
        if (pos > size_) { uxs::report_index_out_of_range_error(); }
        return basic_string_view(begin_ + pos, count < size_ - pos ? count : size_ - pos);
    }

    int compare(basic_string_view s) const;
    size_type find(CharT ch, size_type pos = 0) const;
    size_type find(basic_string_view s, size_type pos = 0) const;
    size_type rfind(CharT ch, size_type pos = npos) const;
    size_type rfind(basic_string_view s, size_type pos = npos) const;

    template<typename TraitsOther, typename Alloc>
    friend std::basic_string<CharT, TraitsOther, Alloc>& operator+=(std::basic_string<CharT, TraitsOther, Alloc>& lhs,
                                                                    basic_string_view rhs) {
        lhs.append(rhs.data(), rhs.size());
        return lhs;
    }

 private:
    const CharT* begin_ = nullptr;
    size_type size_ = 0;
};

template<typename CharT, typename Traits>
int basic_string_view<CharT, Traits>::compare(basic_string_view<CharT, Traits> s) const {
    const int result = traits_type::compare(begin_, s.begin_, size_ < s.size_ ? size_ : s.size_);
    if (result != 0) {
        return result;
    } else if (size_ < s.size_) {
        return -1;
    } else if (s.size_ < size_) {
        return 1;
    }
    return 0;
}

template<typename CharT, typename Traits>
auto basic_string_view<CharT, Traits>::find(CharT ch, size_type pos) const -> size_type {
    if (pos >= size_) { return npos; }
    for (const auto* p = begin_ + pos; p != begin_ + size_; ++p) {
        if (traits_type::eq(*p, ch)) { return p - begin_; }
    }
    return npos;
}

template<typename CharT, typename Traits>
auto basic_string_view<CharT, Traits>::find(basic_string_view s, size_type pos) const -> size_type {
    if (size_ < s.size_ || pos > size_ - s.size_) { return npos; }
    if (!s.size_) { return pos; }
    for (const auto* p = begin_ + pos; p != begin_ + size_ - s.size_ + 1; ++p) {
        if (std::equal(s.begin_, s.begin_ + s.size_, p, traits_type::eq)) { return p - begin_; }
    }
    return npos;
}

template<typename CharT, typename Traits>
auto basic_string_view<CharT, Traits>::rfind(CharT ch, size_type pos) const -> size_type {
    if (!size_) { return npos; }
    if (pos >= size_) { pos = size_ - 1; }
    for (const auto* p = begin_ + pos + 1; p != begin_; --p) {
        if (traits_type::eq(*(p - 1), ch)) { return p - begin_ - 1; }
    }
    return npos;
}

template<typename CharT, typename Traits>
auto basic_string_view<CharT, Traits>::rfind(basic_string_view s, size_type pos) const -> size_type {
    if (size_ < s.size_) { return npos; }
    if (pos > size_ - s.size_) { pos = size_ - s.size_; }
    if (!s.size_) { return pos; }
    for (auto p = begin_ + pos + 1; p != begin_; --p) {
        if (std::equal(s.begin_, s.begin_ + s.size_, p - 1, traits_type::eq)) { return p - begin_ - 1; }
    }
    return npos;
}

template<typename CharT, typename Traits>
bool operator==(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.size() == rhs.size() && lhs.compare(rhs) == 0;
}
template<typename CharT, typename Traits>
bool operator!=(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.size() != rhs.size() || lhs.compare(rhs) != 0;
}
template<typename CharT, typename Traits>
bool operator<(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.compare(rhs) < 0;
}
template<typename CharT, typename Traits>
bool operator<=(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.compare(rhs) <= 0;
}
template<typename CharT, typename Traits>
bool operator>(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.compare(rhs) > 0;
}
template<typename CharT, typename Traits>
bool operator>=(basic_string_view<CharT, Traits> lhs, basic_string_view<CharT, Traits> rhs) {
    return lhs.compare(rhs) >= 0;
}

template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator==(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs == basic_string_view<CharT, Traits>(rhs);
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator!=(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs != basic_string_view<CharT, Traits>(rhs);
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator<(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs < basic_string_view<CharT, Traits>(rhs);
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator<=(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs <= basic_string_view<CharT, Traits>(rhs);
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator>(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs > basic_string_view<CharT, Traits>(rhs);
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator>=(basic_string_view<CharT, Traits> lhs, const Ty& rhs) {
    return lhs >= basic_string_view<CharT, Traits>(rhs);
}

template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator==(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) == rhs;
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator!=(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) != rhs;
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator<(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) < rhs;
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator<=(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) <= rhs;
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator>(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) > rhs;
}
template<typename CharT, typename Traits, typename Ty,
         typename = std::enable_if_t<std::is_convertible<Ty, basic_string_view<CharT, Traits>>::value>>
bool operator>=(const Ty& lhs, basic_string_view<CharT, Traits> rhs) {
    return basic_string_view<CharT, Traits>(lhs) >= rhs;
}

#    define UXS_DECLARE_TYPE_ALIASES(type, prefix) using prefix##string_view = basic_string_view<type>
UXS_DECLARE_TYPE_ALIASES(char, );
UXS_DECLARE_TYPE_ALIASES(wchar_t, w);
UXS_DECLARE_TYPE_ALIASES(char16_t, u16);
UXS_DECLARE_TYPE_ALIASES(char32_t, u32);
#    undef UXS_DECLARE_TYPE_ALIASES

template<typename CharT, typename Traits>
struct hash<basic_string_view<CharT, Traits>> {
    std::size_t operator()(basic_string_view<CharT, Traits> s) const noexcept {
        try {
            return std::hash<std::basic_string<CharT, Traits>>()(std::basic_string<CharT, Traits>(s));
        } catch (...) { return 0; }
    }
};
}  // namespace std

#endif  // string view
