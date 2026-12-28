#pragma once

#include "except.h"
#include "iterator.h"
#include "string_view.h"  // IWYU pragma: keep
#include "utility.h"

#include <algorithm>
#include <cstring>

namespace uxs {

template<typename CharT>
class basic_membuffer {
    static_assert(std::is_same<std::remove_cv_t<CharT>, CharT>::value,
                  "uxs::basic_membuffer<> must have a non-const, non-volatile value type");
    static_assert(std::is_integral<CharT>::value, "uxs::basic_membuffer<> defined for integral types");

 private:
    struct iterator_traits {
        using value_type = CharT;
        using difference_type = std::ptrdiff_t;
        using pointer = value_type*;
        using const_pointer = const value_type*;
        using reference = value_type&;
        using const_reference = value_type;
        using underlying_ptr_t = const_pointer;
    };

 public:
    using value_type = CharT;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type*;
    using const_pointer = const value_type*;
    using reference = value_type&;
    using const_reference = value_type;
    using const_iterator = est::array_iterator<iterator_traits, true>;
    using iterator = const_iterator;

 protected:
    using try_grow_impl_t = size_type (*)(basic_membuffer& buf, size_type extra, bool track_size);

 public:
    explicit basic_membuffer(pointer data) noexcept
        : data_(data), size_(0), capacity_(std::numeric_limits<size_type>::max()), try_grow_impl_(nullptr) {}
    basic_membuffer(pointer data, size_type capacity) noexcept
        : data_(data), size_(0), capacity_(capacity), try_grow_impl_(nullptr) {}

    basic_membuffer(const basic_membuffer&) = delete;
    basic_membuffer& operator=(const basic_membuffer&) = delete;

    bool empty() const noexcept { return size_ == 0; }
    size_type size() const noexcept { return size_; }
    size_type capacity() const noexcept { return capacity_; }
    size_type avail() const noexcept { return capacity_ - size_; }

    iterator begin() noexcept { return iterator(data(), data(), endp()); }
    const_iterator begin() const noexcept { return const_iterator(data(), data(), endp()); }
    const_iterator cbegin() const noexcept { return begin(); }

    iterator end() noexcept { return iterator(endp(), data(), endp()); }
    const_iterator end() const noexcept { return const_iterator(endp(), data(), endp()); }
    const_iterator cend() const noexcept { return end(); }

    pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }
    pointer endp() noexcept { return data_ + size_; }
    const_pointer endp() const noexcept { return data_ + size_; }

    reference operator[](size_type i) {
        assert(i < size_);
        return data_[i];
    }
    const_reference operator[](size_type i) const {
        assert(i < size_);
        return data_[i];
    }

    reference front() {
        assert(size_ != 0);
        return data_[0];
    }
    const_reference front() const {
        assert(size_ != 0);
        return data_[0];
    }

    reference back() {
        assert(size_ != 0);
        return data_[size_ - 1];
    }
    const_reference back() const {
        assert(size_ != 0);
        return data_[size_ - 1];
    }

    void clear() noexcept { size_ = 0; }

    void setsize(size_type size) noexcept {
        assert(size <= capacity_);
        size_ = size;
    }

    void advance(difference_type n) noexcept {
        assert(n >= 0 ? static_cast<size_type>(n) <= avail() : static_cast<size_type>(-n) <= size_);
        size_ += n;
    }

    template<typename InputIt, typename = std::enable_if_t<est::is_random_access_iterator<InputIt>::value &&
                                                           std::is_same<est::iterator_value_t<InputIt>, CharT>::value>>
    basic_membuffer& append(InputIt first, InputIt last) {
        assert(first <= last);
        size_type count = static_cast<size_type>(last - first);
        size_type n_avail = avail();
        while (count > n_avail) {
            std::copy_n(first, n_avail, endp());
            first += n_avail;
            count -= n_avail;
            size_ += n_avail;
            n_avail = try_grow_impl_(*this, count, true);
            if (n_avail == 0) { return *this; }
        }
        std::copy(first, last, endp());
        size_ += count;
        return *this;
    }

    basic_membuffer& append(size_type count, value_type val) {
        size_type n_avail = avail();
        while (count > n_avail) {
            std::fill_n(endp(), n_avail, val);
            count -= n_avail;
            size_ += n_avail;
            n_avail = try_grow_impl_(*this, count, true);
            if (n_avail == 0) { return *this; }
        }
        std::fill_n(endp(), count, val);
        size_ += count;
        return *this;
    }

    void push_back(value_type val) {
        if (size_ != capacity_ || try_grow_impl_(*this, 1, true) != 0) { data_[size_++] = val; }
    }

    void pop_back() noexcept {
        assert(size_ != 0);
        --size_;
    }

    template<typename CharT_ = value_type>
    std::enable_if_t<est::is_character<CharT_>::value, basic_membuffer&> append(const_pointer s, size_type count) {
        return append(s, s + count);
    }
    template<typename CharT_ = value_type>
    std::enable_if_t<est::is_character<CharT_>::value, basic_membuffer&> operator+=(
        std::basic_string_view<value_type> s) {
        return append(s.begin(), s.end());
    }
    template<typename CharT_ = value_type>
    std::enable_if_t<est::is_character<CharT_>::value, basic_membuffer&> operator+=(const_pointer s) {
        return *this += std::basic_string_view<value_type>(s);
    }
    template<typename CharT_ = value_type>
    std::enable_if_t<est::is_character<CharT_>::value, basic_membuffer&> operator+=(value_type ch) {
        push_back(ch);
        return *this;
    }

    size_type try_grow(size_type extra) { return try_grow_impl_(*this, extra, false); }

 protected:
    basic_membuffer(pointer data, size_type size, size_type capacity, try_grow_impl_t try_grow_impl) noexcept
        : data_(data), size_(size), capacity_(capacity), try_grow_impl_(try_grow_impl) {}

    void reset(CharT* data, size_type size, size_type capacity) noexcept {
        data_ = data;
        size_ = size;
        capacity_ = capacity;
    }

 private:
    CharT* data_;
    size_type size_;
    size_type capacity_;

    try_grow_impl_t try_grow_impl_;
};

namespace detail {

template<typename CharT, typename Alloc>
class basic_dynbuffer_base : protected std::allocator_traits<Alloc>::template rebind_alloc<CharT>,
                             public basic_membuffer<CharT> {
 private:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<CharT>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    using value_type = typename basic_membuffer<CharT>::value_type;
    using size_type = typename basic_membuffer<CharT>::size_type;
    using difference_type = typename basic_membuffer<CharT>::difference_type;
    using pointer = typename basic_membuffer<CharT>::pointer;
    using const_pointer = typename basic_membuffer<CharT>::const_pointer;
    using reference = typename basic_membuffer<CharT>::reference;
    using const_reference = typename basic_membuffer<CharT>::const_reference;
    using allocator_type = Alloc;

    ~basic_dynbuffer_base() {
        if (est::is_odd(this->capacity())) { alloc_traits::deallocate(*this, this->data(), this->capacity()); }
    }

    allocator_type get_allocator() const noexcept { return allocator_type(*this); }
    size_type max_size() const noexcept { return eval_min_capacity(alloc_traits::max_size(*this) - 1); }

    void reserve(size_type count) {
        if (count > this->capacity()) { this->try_grow(count - this->size()); }
    }

 protected:
    basic_dynbuffer_base(CharT* data, size_type capacity)
        : alloc_type(), basic_membuffer<CharT>(data, 0, capacity, try_grow_impl) {}
    basic_dynbuffer_base(const Alloc& al, CharT* data, size_type capacity)
        : alloc_type(al), basic_membuffer<CharT>(data, 0, capacity, try_grow_impl) {}

    void reset(CharT* data, size_type size, size_type capacity) noexcept {
        basic_membuffer<CharT>::reset(data, size, capacity);
    }

    static size_type eval_min_capacity(size_type size) { return (size & ~size_type(1)) + 1; }

    size_type eval_new_capacity(size_type extra) const {
        size_type delta_sz = std::max(extra, this->size() >> 1);
        const size_type max_avail = max_size() - this->size();
        if (delta_sz > max_avail) {
            if (extra > max_avail) { report_too_much_to_allocate_error(); }
            delta_sz = std::max(extra, max_avail >> 1);
        }
        return eval_min_capacity(this->size() + delta_sz);  // Make new dynamic odd capacity
    }

    static size_type try_grow_impl(basic_membuffer<CharT>& buf, size_type extra, bool /*track_size*/) {
        auto& self = static_cast<basic_dynbuffer_base&>(buf);
        const size_type capacity = self.eval_new_capacity(extra);
        CharT* data = alloc_traits::allocate(self, capacity);
        if (!buf.empty()) { std::memcpy(data, buf.data(), buf.size() * sizeof(CharT)); }
        if (est::is_odd(buf.capacity())) { alloc_traits::deallocate(self, buf.data(), buf.capacity()); }
        self.reset(data, buf.size(), capacity);
        return buf.avail();
    }
};

}  // namespace detail

template<typename CharT, std::size_t InplaceBufSize = est::dynamic_extent, typename Alloc = std::allocator<CharT>>
class basic_dynbuffer : public detail::basic_dynbuffer_base<CharT, Alloc> {
 public:
    using size_type = typename basic_membuffer<CharT>::size_type;

    basic_dynbuffer() noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : detail::basic_dynbuffer_base<CharT, Alloc>(reinterpret_cast<CharT*>(buf_), inplace_buf_size) {}
    explicit basic_dynbuffer(const Alloc& al) noexcept
        : detail::basic_dynbuffer_base<CharT, Alloc>(al, reinterpret_cast<CharT*>(buf_), inplace_buf_size) {}

 private:
    enum : unsigned {  // Must be even
#if UXS_DEBUG_REDUCED_BUFFERS != 0
        inplace_buf_size = 8,
#else   // UXS_DEBUG_REDUCED_BUFFERS != 0
        inplace_buf_size = InplaceBufSize != est::dynamic_extent ? ((InplaceBufSize + 1) & ~size_type(1)) :
                                                                   256 / sizeof(CharT),
#endif  // UXS_DEBUG_REDUCED_BUFFERS != 0
    };

    static_assert((inplace_buf_size & 1) == 0, "inplace_buf_size must be even");

    alignas(std::alignment_of<CharT>::value) std::uint8_t buf_[inplace_buf_size * sizeof(CharT)];
};

template<typename CharT, typename Alloc>
class basic_dynbuffer<CharT, 0, Alloc> : public detail::basic_dynbuffer_base<CharT, Alloc> {
 public:
    basic_dynbuffer() noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : detail::basic_dynbuffer_base<CharT, Alloc>(nullptr, 0) {}
    explicit basic_dynbuffer(const Alloc& al) noexcept : detail::basic_dynbuffer_base<CharT, Alloc>(al, nullptr, 0) {}
};

template<typename CharT>
class basic_membuffer_with_size_tracker : public basic_membuffer<CharT> {
 public:
    using size_type = typename basic_membuffer<CharT>::size_type;
    using pointer = typename basic_membuffer<CharT>::pointer;

    basic_membuffer_with_size_tracker(pointer data, size_type capacity) noexcept
        : basic_membuffer<CharT>(data, 0, capacity, try_grow_impl), tracked_size_(capacity) {}

    size_type tracked_size() const noexcept { return this->avail() != 0 ? this->size() : tracked_size_; }

 private:
    size_type tracked_size_;

    static size_type try_grow_impl(basic_membuffer<CharT>& buf, size_type extra, bool track_size) {
        if (track_size) { static_cast<basic_membuffer_with_size_tracker&>(buf).tracked_size_ += extra; }
        return 0;
    }
};

#define UXS_DECLARE_TYPE_ALIASES(type, prefix) \
    using prefix##membuffer = basic_membuffer<type>; \
    using prefix##dynbuffer = basic_dynbuffer<type>; \
    using prefix##membuffer_with_size_tracker = basic_membuffer_with_size_tracker<type>
UXS_DECLARE_TYPE_ALIASES(char, );
#if UXS_USE_WCHAR_T != 0
UXS_DECLARE_TYPE_ALIASES(wchar_t, w);
#endif  // UXS_USE_WCHAR_T != 0
#if UXS_USE_CHAR8_T != 0
UXS_DECLARE_TYPE_ALIASES(char8_t, u8);
#endif  // UXS_USE_CHAR8_T != 0
UXS_DECLARE_TYPE_ALIASES(char16_t, u16);
UXS_DECLARE_TYPE_ALIASES(char32_t, u32);
#undef UXS_DECLARE_TYPE_ALIASES

}  // namespace uxs
