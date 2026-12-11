#pragma once

#include "except.h"
#include "iterator.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace uxs {

namespace detail {

template<typename Ty, typename Alloc, typename DerivedImpl>
class fixed_dynarray_base : protected std::allocator_traits<Alloc>::template rebind_alloc<Ty> {
    static_assert(std::is_same<std::remove_cv_t<Ty>, Ty>::value,
                  "uxs::fixed_dynarray must have a non-const, non-volatile value type");

 private:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<Ty>;
    using alloc_traits = std::allocator_traits<alloc_type>;

    struct iterator_traits {
        using value_type = Ty;
        using difference_type = typename alloc_traits::difference_type;
        using pointer = typename alloc_traits::pointer;
        using const_pointer = typename alloc_traits::const_pointer;
        using reference = value_type&;
        using const_reference = const value_type&;
        using underlying_ptr_t = pointer;
    };

    struct value_holder {
        alloc_type& al;
        alignas(std::alignment_of<Ty>::value) std::uint8_t data[sizeof(Ty)];
        template<typename... Args>
        explicit value_holder(alloc_type& al, Args&&... args) : al(al) {
            alloc_traits::construct(al, reinterpret_cast<Ty*>(&data), std::forward<Args>(args)...);
        }
        ~value_holder() { alloc_traits::destroy(al, reinterpret_cast<Ty*>(&data)); }
        Ty& val() { return *reinterpret_cast<Ty*>(&data); }
    };

 public:
    using value_type = Ty;
    using allocator_type = Alloc;
    using size_type = typename alloc_traits::size_type;
    using difference_type = typename alloc_traits::difference_type;
    using pointer = typename alloc_traits::pointer;
    using const_pointer = typename alloc_traits::const_pointer;
    using reference = value_type&;
    using const_reference = const value_type&;
    using iterator = est::array_iterator<iterator_traits, false>;
    using const_iterator = est::array_iterator<iterator_traits, true>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    void assign(size_type count, const value_type& val);

    void assign(std::initializer_list<value_type> init_list) { assign(init_list.begin(), init_list.end()); }

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void assign(InputIt first, InputIt last) {
        assign_range_dispatch(first, last, est::is_random_access_iterator<InputIt>());
    }

    bool empty() const noexcept { return data() == endp_; }
    size_type size() const noexcept { return static_cast<size_type>(endp_ - data()); }
    size_type capacity() const noexcept { return static_cast<const DerivedImpl&>(*this).capacity(); }
    size_type max_size() const noexcept { return capacity(); }
    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }

    iterator begin() noexcept { return iterator(data(), data(), endp_); }
    const_iterator begin() const noexcept { return const_iterator(data(), data(), endp_); }
    const_iterator cbegin() const noexcept { return begin(); }

    iterator end() noexcept { return iterator(endp_, data(), endp_); }
    const_iterator end() const noexcept { return const_iterator(endp_, data(), endp_); }
    const_iterator cend() const noexcept { return end(); }

    reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }
    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    const_reverse_iterator crbegin() const noexcept { return rbegin(); }

    reverse_iterator rend() noexcept { return reverse_iterator(begin()); }
    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }
    const_reverse_iterator crend() const noexcept { return rend(); }

    pointer data() noexcept { return static_cast<DerivedImpl&>(*this).data(); }
    const_pointer data() const noexcept { return static_cast<const DerivedImpl&>(*this).data(); }

    reference operator[](size_type i) {
        assert(i < size());
        return data()[i];
    }
    const_reference operator[](size_type i) const {
        assert(i < size());
        return data()[i];
    }

    reference at(size_type i) {
        if (i >= size()) { report_index_out_of_range_error(); }
        return data()[i];
    }
    const_reference at(size_type i) const {
        if (i >= size()) { report_index_out_of_range_error(); }
        return data()[i];
    }

    reference front() {
        assert(!empty());
        return *data();
    }
    const_reference front() const {
        assert(!empty());
        return *data();
    }

    reference back() {
        assert(!empty());
        return *(endp_ - 1);
    }
    const_reference back() const {
        assert(!empty());
        return *(endp_ - 1);
    }

    void clear() noexcept;

    void resize(size_type count);
    void resize(size_type count, const value_type& val);

    template<typename... Args>
    reference emplace_back(Args&&... args);
    void push_back(const value_type& val) { emplace_back(val); }
    void push_back(value_type&& val) { emplace_back(std::move(val)); }
    void pop_back() noexcept;

    template<typename... Args>
    iterator emplace(const_iterator pos, Args&&... args);
    iterator insert(const_iterator pos, const value_type& val) { return emplace(pos, val); }
    iterator insert(const_iterator pos, value_type&& val) { return emplace(pos, std::move(val)); }

    iterator insert(const_iterator pos, size_type count, const value_type& val) {
        uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
        assert(data() <= pos.ptr() && pos.ptr() <= endp_);
        const pointer p_pos = insert_fill_value_dispatch(pos.ptr(), count, val, std::is_copy_assignable<Ty>());
        return iterator(p_pos, data(), endp_);
    }

    iterator insert(const_iterator pos, std::initializer_list<value_type> init_list) {
        return insert(pos, init_list.begin(), init_list.end());
    }

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    iterator insert(const_iterator pos, InputIt first, InputIt last) {
        uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
        assert(data() <= pos.ptr() && pos.ptr() <= endp_);
        const pointer p_pos = insert_range_dispatch(pos.ptr(), first, last, est::is_random_access_iterator<InputIt>(),
                                                    std::is_assignable<Ty&, decltype(*first)>());
        return iterator(p_pos, data(), endp_);
    }

    iterator erase(const_iterator pos);
    iterator erase(const_iterator first, const_iterator last);

 private:
    friend DerivedImpl;

    pointer endp_;

    fixed_dynarray_base() : alloc_type() {}
    explicit fixed_dynarray_base(const alloc_type& al) : alloc_type(al) {}

    pointer& endp() noexcept { return endp_; }

    void append(size_type count);
    void append(size_type count, const value_type& val);
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void append(InputIt first, InputIt last) {
        append_dispatch(first, last, est::is_random_access_iterator<InputIt>());
    }

    void emplace_no_relocate(pointer pos, Ty&& val);

    template<typename... Args>
    void emplace_no_relocate(pointer pos, Args&&... args);

    template<typename InputIt>
    void append_dispatch(InputIt first, InputIt last, std::true_type /* random access iterator */);

    template<typename InputIt>
    void append_dispatch(InputIt first, InputIt last, std::false_type /* random access iterator */);

    template<typename InputIt>
    void assign_range_dispatch(InputIt first, InputIt last, std::true_type /* random access iterator */);

    template<typename InputIt>
    void assign_range_dispatch(InputIt first, InputIt last, std::false_type /* random access iterator */);

    pointer insert_fill_value_dispatch(pointer pos, size_type count, const value_type& val,
                                       std::true_type /* assignable */);

    pointer insert_fill_value_dispatch(pointer pos, size_type count, const value_type& val,
                                       std::false_type /* assignable */);

    template<typename InputIt>
    pointer insert_range_dispatch(pointer pos, InputIt first, InputIt last, std::true_type /* random access iterator */,
                                  std::true_type /* assignable */);

    template<typename InputIt>
    pointer insert_range_dispatch(pointer pos, InputIt first, InputIt last, std::true_type /* random access iterator */,
                                  std::false_type /* assignable */);

    template<typename InputIt, typename Bool>
    pointer insert_range_dispatch(pointer pos, InputIt first, InputIt last,
                                  std::false_type /* random access iterator */, Bool /* assignable */);

    pointer destruct_items(pointer first, pointer last) noexcept {
        destruct_items_dispatch(first, last,
                                std::bool_constant<std::is_trivially_destructible<Ty>::value &&
                                                   std::is_same<alloc_type, std::allocator<Ty>>::value>());
        return first;
    }

    template<typename PtrTy>
    void destruct_items_dispatch(PtrTy /*first*/, PtrTy /*last*/,
                                 std::true_type /* trivially destructible */) noexcept {}

    template<typename PtrTy>
    void destruct_items_dispatch(PtrTy first, PtrTy last, std::false_type /* trivially destructible */) noexcept {
        for (; first != last; ++first) { alloc_traits::destroy(*this, std::addressof(*first)); };
    }

    template<typename InputIt>
    pointer construct_items_copy(pointer dst, size_type count, InputIt first) {
        return construct_items_copy_dispatch(dst, count, first, std::is_same<alloc_type, std::allocator<Ty>>());
    }

    template<typename InputIt>
    pointer construct_items_copy_dispatch(pointer dst, size_type count, InputIt first,
                                          std::true_type /* default allocator */) {
        return std::uninitialized_copy_n(first, count, dst);
    }

    template<typename InputIt>
    pointer construct_items_copy_dispatch(pointer dst, size_type count, InputIt first,
                                          std::false_type /* default allocator */);

    pointer construct_items_fill(pointer dst, size_type count, const value_type& val) {
        return construct_items_fill_dispatch(dst, count, std::is_same<alloc_type, std::allocator<Ty>>(), val);
    }

    template<typename PtrTy>
    PtrTy construct_items_fill_dispatch(PtrTy dst, size_type count, std::true_type /* default allocator */,
                                        const value_type& val) {
        return std::uninitialized_fill_n(dst, count, val);
    }

    template<typename... Args>
    pointer construct_items_fill_dispatch(pointer dst, size_type count, std::false_type /* default allocator */,
                                          const Args&... args);

    template<typename PtrTy>
    PtrTy construct_items_default(PtrTy dst, size_type count) {
        return construct_items_default_dispatch(dst, count,
                                                std::bool_constant<std::is_same<alloc_type, std::allocator<Ty>>::value &&
                                                                   std::is_trivially_default_constructible<Ty>::value &&
                                                                   std::is_trivially_copyable<Ty>::value>());
    }

    template<typename PtrTy>
    PtrTy construct_items_default_dispatch(PtrTy dst, size_type count,
                                           std::true_type /* trivially default constructible */) {
        if (count != 0) { std::memset(dst, 0, count * sizeof(Ty)); }
        return dst + count;
    }

    template<typename PtrTy>
    PtrTy construct_items_default_dispatch(PtrTy dst, size_type count,
                                           std::false_type /* trivially default constructible */) {
        return construct_items_fill_dispatch(dst, count, std::false_type());
    }
};

// ---- public & protected method implementation

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::append(size_type count) {
    endp_ = construct_items_default(endp_, count);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::append(size_type count, const value_type& val) {
    endp_ = construct_items_fill(endp_, count, val);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::clear() noexcept {
    endp_ = destruct_items(data(), endp_);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::resize(size_type count) {
    if (count > size()) {
        const size_type extra = count - size();
        if (count > capacity()) { report_bad_alloc_error(); }
        endp_ = construct_items_default(endp_, extra);
    } else {
        endp_ = destruct_items(data() + count, endp_);
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::resize(size_type count, const value_type& val) {
    if (count > size()) {
        const size_type extra = count - size();
        if (count > capacity()) { report_bad_alloc_error(); }
        endp_ = construct_items_fill(endp_, extra, val);
    } else {
        endp_ = destruct_items(data() + count, endp_);
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename... Args>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::emplace_back(Args&&... args) -> reference {
    if (size() == capacity()) { report_bad_alloc_error(); }
    alloc_traits::construct(*this, std::addressof(*endp_), std::forward<Args>(args)...);
    ++endp_;
    return *(endp_ - 1);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::emplace_no_relocate(pointer pos, Ty&& val) {
    alloc_traits::construct(*this, std::addressof(*endp_), std::move(*(endp_ - 1)));
    ++endp_;
    std::move_backward(pos, endp_ - 2, endp_ - 1);
    *pos = std::move(val);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename... Args>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::emplace_no_relocate(pointer pos, Args&&... args) {
    value_holder t(*this, std::forward<Args>(args)...);
    emplace_no_relocate(pos, std::move(t.val()));
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename... Args>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::emplace(const_iterator pos, Args&&... args) -> iterator {
    uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
    assert(data() <= pos.ptr() && pos.ptr() <= endp_);
    pointer p_pos = pos.ptr();
    if (size() == capacity()) { report_bad_alloc_error(); }
    if (p_pos == endp_) {
        alloc_traits::construct(*this, std::addressof(*endp_), std::forward<Args>(args)...);
        ++endp_;
    } else {
        emplace_no_relocate(p_pos, std::forward<Args>(args)...);
    }
    return iterator(p_pos, data(), endp_);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::assign(size_type count, const value_type& val) {
    if (count > capacity()) { report_bad_alloc_error(); }
    const pointer dst = std::fill_n(data(), std::min(count, size()), val);
    if (dst == endp_) {
        endp_ = construct_items_fill(dst, count - size(), val);
    } else {
        endp_ = destruct_items(dst, endp_);
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::pop_back() noexcept {
    assert(!empty());
    --endp_;
    alloc_traits::destroy(*this, std::addressof(*endp_));
}

template<typename Ty, typename Alloc, typename DerivedImpl>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::erase(const_iterator pos) -> iterator {
    uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
    assert(data() <= pos.ptr() && pos.ptr() < endp_);
    std::move(pos.ptr() + 1, endp_, pos.ptr());
    --endp_;
    alloc_traits::destroy(*this, std::addressof(*endp_));
    return iterator(pos.ptr(), data(), endp_);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::erase(const_iterator first, const_iterator last) -> iterator {
    uxs_iterator_assert(first.debug_begin() == data() && first.debug_end() == endp_);
    uxs_iterator_assert(last.debug_begin() == data() && last.debug_end() == endp_);
    assert(data() <= first.ptr() && first.ptr() <= last.ptr() && last.ptr() <= endp_);
    if (first.ptr() != last.ptr()) {
        std::move(last.ptr(), endp_, first.ptr());
        const auto count = static_cast<size_type>(last.ptr() - first.ptr());
        endp_ = destruct_items(endp_ - count, endp_);
    }
    return iterator(first.ptr(), data(), endp_);
}

// ---- private method implementation

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::append_dispatch(InputIt first, InputIt last,
                                                                  std::true_type /* random access iterator */) {
    const size_type count = static_cast<size_type>(last - first);
    endp_ = construct_items_copy(endp_, count, first);
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::append_dispatch(InputIt first, InputIt last,
                                                                  std::false_type /* random access iterator */) {
    for (; first != last; ++first) { emplace_back(*first); }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::assign_range_dispatch(InputIt first, InputIt last,
                                                                        std::true_type /* random access iterator */) {
    const size_type count = static_cast<size_type>(last - first);
    if (count > capacity()) { report_bad_alloc_error(); }
    const pointer dst = std::copy_n(first, std::min(count, size()), data());
    if (dst == endp_) {
        endp_ = construct_items_copy(dst, count - size(), first + size());
    } else {
        endp_ = destruct_items(dst, endp_);
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
void fixed_dynarray_base<Ty, Alloc, DerivedImpl>::assign_range_dispatch(InputIt first, InputIt last,
                                                                        std::false_type /* random access iterator */) {
    pointer dst = data();
    for (; first != last && dst != endp_; (void)++first, ++dst) { *dst = *first; }
    if (dst == endp_) {
        for (; first != last; ++first) { emplace_back(*first); }
    } else {
        endp_ = destruct_items(dst, endp_);
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::insert_fill_value_dispatch(pointer pos, size_type count,
                                                                             const value_type& val,
                                                                             std::true_type /* assignable */)
    -> pointer {
    if (count > capacity() - size()) { report_bad_alloc_error(); }
    value_holder val_copy(*this, val);
    const std::size_t tail = static_cast<size_type>(endp_ - pos);
    const std::size_t mid = count > tail ? tail : count;
    const pointer endp0 = endp_;
    endp_ = construct_items_fill(endp0, count - mid, val_copy.val());
    if (mid == 0) { return pos; }
    endp_ = construct_items_copy(endp_, mid, std::make_move_iterator(endp0 - mid));
    std::move_backward(pos, endp0 - mid, endp0);
    std::fill_n(pos, mid, val_copy.val());
    return pos;
}

template<typename Ty, typename Alloc, typename DerivedImpl>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::insert_fill_value_dispatch(pointer pos, size_type count,
                                                                             const value_type& val,
                                                                             std::false_type /* assignable */)
    -> pointer {
    if (count > capacity() - size()) { report_bad_alloc_error(); }
    append(count, val);
    if (pos != endp_ - count) { std::rotate(pos, endp_ - count, endp_); }
    return pos;
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::insert_range_dispatch(pointer pos, InputIt first, InputIt last,
                                                                        std::true_type /* random access iterator */,
                                                                        std::true_type /* assignable */) -> pointer {
    const size_type count = static_cast<size_type>(last - first);
    if (count > capacity() - size()) { report_bad_alloc_error(); }
    const std::size_t tail = static_cast<size_type>(endp_ - pos);
    const std::size_t mid = count > tail ? tail : count;
    const pointer endp0 = endp_;
    endp_ = construct_items_copy(endp0, count - mid, first + mid);
    if (mid == 0) { return pos; }
    endp_ = construct_items_copy(endp_, mid, std::make_move_iterator(endp0 - mid));
    std::move_backward(pos, endp0 - mid, endp0);
    std::copy_n(first, mid, pos);
    return pos;
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::insert_range_dispatch(pointer pos, InputIt first, InputIt last,
                                                                        std::true_type /* random access iterator */,
                                                                        std::false_type /* assignable */) -> pointer {
    const size_type count = static_cast<size_type>(last - first);
    if (count > capacity() - size()) { report_bad_alloc_error(); }
    endp_ = construct_items_copy(endp_, count, first);
    if (pos != endp_ - count) { std::rotate(pos, endp_ - count, endp_); }
    return pos;
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt, typename Bool>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::insert_range_dispatch(pointer pos, InputIt first, InputIt last,
                                                                        std::false_type /* random access iterator */,
                                                                        Bool /* assignable */) -> pointer {
    const pointer endp0 = endp_;
    for (; first != last; ++first) { emplace_back(*first); }
    if (pos < endp0) { std::rotate(pos, endp0, endp_); }
    return pos;
}

// ---- helpers

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename InputIt>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::construct_items_copy_dispatch(pointer dst, size_type count,
                                                                                InputIt first,
                                                                                std::false_type /* default allocator */)
    -> pointer {
    const pointer dst0 = dst;
    try {
        for (pointer dst_last = dst0 + count; dst != dst_last; (void)++first, ++dst) {
            alloc_traits::construct(*this, std::addressof(*dst), *first);
        }
        return dst;
    } catch (...) {
        destruct_items(dst0, dst);
        throw;
    }
}

template<typename Ty, typename Alloc, typename DerivedImpl>
template<typename... Args>
auto fixed_dynarray_base<Ty, Alloc, DerivedImpl>::construct_items_fill_dispatch(pointer dst, size_type count,
                                                                                std::false_type /* default allocator */,
                                                                                const Args&... args) -> pointer {
    const pointer dst0 = dst;
    try {
        for (pointer dst_last = dst0 + count; dst != dst_last; ++dst) {
            alloc_traits::construct(*this, std::addressof(*dst), args...);
        }
        return dst;
    } catch (...) {
        destruct_items(dst0, dst);
        throw;
    }
}

}  // namespace detail

//-----------------------------------------------------------------------------
// uxs::fixed_dynarray<> frontend implementation

template<typename Ty, std::size_t InplaceBufSize, typename Alloc = std::allocator<Ty>>
class fixed_dynarray : public detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray<Ty, InplaceBufSize, Alloc>> {
 private:
    using alloc_type = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::alloc_type;

 public:
    using size_type = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::size_type;
    using pointer = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::pointer;
    using const_pointer = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::const_pointer;

    fixed_dynarray() noexcept(std::is_nothrow_default_constructible<Alloc>::value) { this->endp() = data(); }

    explicit fixed_dynarray(const Alloc& al) noexcept : detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>(al) {
        this->endp() = data();
    }

    explicit fixed_dynarray(size_type count, const Alloc& al = Alloc()) : fixed_dynarray(al) { this->append(count); }

    fixed_dynarray(size_type count, const Ty& val, const Alloc& al = Alloc()) : fixed_dynarray(al) {
        this->append(count, val);
    }

    fixed_dynarray(std::initializer_list<Ty> init_list, const Alloc& al = Alloc())
        : fixed_dynarray(init_list.begin(), init_list.end(), al) {}

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    fixed_dynarray(InputIt first, InputIt last, const Alloc& al = Alloc()) : fixed_dynarray(al) {
        this->append(first, last);
    }

    ~fixed_dynarray() { this->clear(); }

    fixed_dynarray(const fixed_dynarray& other)
        : fixed_dynarray(other.begin(), other.end(), static_cast<const alloc_type&>(other)) {}

    fixed_dynarray(fixed_dynarray&& other) noexcept(std::is_nothrow_move_constructible<Ty>::value)
        : fixed_dynarray(std::make_move_iterator(other.begin()), std::make_move_iterator(other.end()),
                         static_cast<const alloc_type&>(other)) {}

    fixed_dynarray& operator=(const fixed_dynarray& other) {
        if (&other == this) { return *this; }
        this->assign(other.begin(), other.end());
        return *this;
    }

    fixed_dynarray& operator=(fixed_dynarray&& other) noexcept(std::is_nothrow_move_constructible<Ty>::value &&
                                                               std::is_nothrow_move_assignable<Ty>::value) {
        if (&other == this) { return *this; }
        this->assign(std::make_move_iterator(other.begin()), std::make_move_iterator(other.end()));
        return *this;
    }

    void swap(fixed_dynarray& other) noexcept(std::is_nothrow_move_constructible<Ty>::value &&
                                              std::is_nothrow_move_assignable<Ty>::value) {
        if (&other == this) { return; }
        fixed_dynarray t(std::move(*this));
        this->assign(std::make_move_iterator(other.begin()), std::make_move_iterator(other.end()));
        other.assign(std::make_move_iterator(t.begin()), std::make_move_iterator(t.end()));
    }

    fixed_dynarray& operator=(std::initializer_list<Ty> init_list) {
        this->assign(init_list.begin(), init_list.end());
        return *this;
    }

    size_type capacity() const noexcept { return inplace_buf_size; }
    pointer data() noexcept { return reinterpret_cast<Ty*>(buf_); }
    const_pointer data() const noexcept { return reinterpret_cast<Ty*>(buf_); }

 private:
    enum : unsigned { inplace_buf_size = InplaceBufSize };

    alignas(std::alignment_of<Ty>::value) std::uint8_t buf_[inplace_buf_size * sizeof(Ty)];
};

//-----------------------------------------------------------------------------
// uxs::fixed_dynarray<> frontend implementation with allocated buffer

struct capacity_t {
    std::size_t v;
};

template<typename Ty, typename Alloc>
class fixed_dynarray<Ty, 0, Alloc> : public detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray<Ty, 0, Alloc>> {
 private:
    using alloc_type = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::alloc_type;
    using alloc_traits = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::alloc_traits;

 public:
    using size_type = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::size_type;
    using pointer = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::pointer;
    using const_pointer = typename detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>::const_pointer;

    fixed_dynarray() noexcept(std::is_nothrow_default_constructible<Alloc>::value) { this->endp() = data_; }

    explicit fixed_dynarray(capacity_t capacity)
        : data_(capacity.v != 0 ? alloc_traits::allocate(*this, capacity.v) : nullptr), capacity_(capacity.v) {
        this->endp() = data_;
    }

    fixed_dynarray(capacity_t capacity, const Alloc& al)
        : detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>(al),
          data_(capacity.v != 0 ? alloc_traits::allocate(*this, capacity.v) : nullptr), capacity_(capacity.v) {
        this->endp() = data_;
    }

    fixed_dynarray(capacity_t capacity, size_type count, const Alloc& al = Alloc()) : fixed_dynarray(capacity, al) {
        this->append(count);
    }

    fixed_dynarray(capacity_t capacity, size_type count, const Ty& val, const Alloc& al = Alloc())
        : fixed_dynarray(capacity, al) {
        this->append(count, val);
    }

    fixed_dynarray(capacity_t capacity, std::initializer_list<Ty> init_list, const Alloc& al = Alloc())
        : fixed_dynarray(capacity, init_list.begin(), init_list.end(), al) {}

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    fixed_dynarray(capacity_t capacity, InputIt first, InputIt last, const Alloc& al = Alloc())
        : fixed_dynarray(capacity, al) {
        this->append(first, last);
    }

    ~fixed_dynarray() { tidy(); }

    fixed_dynarray(fixed_dynarray&& other) noexcept
        : detail::fixed_dynarray_base<Ty, Alloc, fixed_dynarray>(std::move(static_cast<alloc_type&>(other))),
          data_(other.data_), capacity_(other.capacity_) {
        this->endp() = other.endp();
        other.data_ = nullptr;
        other.capacity_ = 0;
        other.endp() = nullptr;
    }

    fixed_dynarray& operator=(fixed_dynarray&& other) noexcept {
        if (&other == this) { return *this; }
        tidy();
        alloc_type::operator=(std::move(static_cast<alloc_type&>(other)));
        data_ = other.data_;
        capacity_ = other.capacity_;
        this->endp() = other.endp();
        other.data_ = nullptr;
        other.capacity_ = 0;
        other.endp() = nullptr;
        return *this;
    }

    void swap(fixed_dynarray& other) noexcept {
        if (&other == this) { return; }
        std::swap(static_cast<alloc_type&>(*this), static_cast<alloc_type&>(other));
        std::swap(data_, other.data_);
        std::swap(capacity_, other.capacity_);
        std::swap(this->endp(), other.endp());
    }

    fixed_dynarray& operator=(std::initializer_list<Ty> init_list) {
        this->assign(init_list.begin(), init_list.end());
        return *this;
    }

    size_type capacity() const noexcept { return capacity_; }
    pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }

 private:
    pointer data_ = nullptr;
    size_type capacity_ = 0;

    void tidy() {
        this->clear();
        if (data_ != nullptr) { alloc_traits::deallocate(*this, data_, capacity_); }
    }
};

}  // namespace uxs

namespace std {
template<typename Ty, std::size_t InplaceBufSize, typename Alloc>
void swap(uxs::fixed_dynarray<Ty, InplaceBufSize, Alloc>& v1,
          uxs::fixed_dynarray<Ty, InplaceBufSize, Alloc>& v2) noexcept(noexcept(v1.swap(v2))) {
    v1.swap(v2);
}
}  // namespace std
