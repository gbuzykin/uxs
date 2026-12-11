#pragma once

#include "except.h"    // IWYU pragma: keep
#include "iterator.h"  // IWYU pragma: keep

#include <algorithm>  // IWYU pragma: keep
#include <cstring>    // IWYU pragma: keep
#include <new>        // IWYU pragma: keep

#if 0
namespace uxs {

namespace detail {

template<typename Ty, typename DerivedImpl>
class fixed_dynarray_base {
 private:
    static_assert(std::is_same<std::remove_cv_t<Ty>, Ty>::value,
                  "uxs::dynarray must have a non-const, non-volatile value type");

    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<Ty>;
    using alloc_traits = std::allocator_traits<alloc_type>;

    struct iterator_traits {
        using value_type = Ty;
        using difference_type = std::ptrdiff_t;
        using pointer = value_type*;
        using const_pointer = const value_type*;
        using reference = value_type&;
        using const_reference = const value_type&;
        using underlying_ptr_t = pointer;
    };

 public:
    using value_type = Ty;
    using allocator_type = Alloc;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type*;
    using const_pointer = const value_type*;
    using reference = value_type&;
    using const_reference = const value_type&;
    using iterator = est::array_iterator<iterator_traits, false>;
    using const_iterator = est::array_iterator<iterator_traits, true>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    ~dynarray_base() { destruct_items(data(), endp_); }

    dynarray_base(const dynarray_base&) = delete;
    dynarray_base& operator=(const dynarray_base&) = delete;

    bool empty() const noexcept { return data() == endp_; }
    size_type size() const noexcept { return endp_ - data(); }
    size_type capacity() const noexcept { return static_cast<const DerivedImpl&>(*this).capacity(); }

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

    pointer data() noexcept { return data(); }
    const_pointer data() const noexcept { return data(); }

    reference operator[](size_type i) {
        assert(i < size());
        return data()[i];
    }
    const_reference operator[](size_type i) const {
        assert(i < size());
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

    void clear() noexcept {
        destruct_items(data(), endp_);
        endp_ = data();
    }

    void reserve(size_type size) {
        if (size > capacity()) { append_relocated(eval_new_capacity(size - size())); }
    }

    void resize(size_type size) { resize_impl(size); }
    void resize(size_type size, const value_type& val) { resize_impl(size, val); }

    template<typename... Args>
    reference emplace_back(Args&&... args) {
        if (size() == capacity()) { throw std::bad_alloc(); }
        alloc_traits::construct(*this, endp_, std::forward<Args>(args)...);
        ++endp_;
        return *(endp_ - 1);
    }

    void push_back(const value_type& val) { emplace_back(val); }
    void push_back(value_type&& val) { emplace_back(std::move(val)); }

    template<typename... Args>
    iterator emplace(const_iterator pos, Args&&... args) {
        uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
        assert(data() <= pos.ptr() && pos.ptr() <= endp_);
        const std::size_t n_pos = pos.ptr() - data();
        emplace_back(std::forward<Args>(args)...);
        if (n_pos != size() - 1) {
            Ty* last = endp_;
            Ty t(std::move(*(last - 1)));
            std::move_backward(data() + n_pos, last - 1, last);
            data()[n_pos] = std::move(t);
        }
        return iterator(data() + n_pos, data(), endp_);
    }

    iterator insert(const_iterator pos, const value_type& val) { return emplace(pos, val); }
    iterator insert(const_iterator pos, value_type&& val) { return emplace(pos, std::move(val)); }

    void pop_back() noexcept {
        assert(!empty());
        --endp_;
        alloc_traits::destroy(*this, endp_);
    }

    iterator erase(const_iterator pos) {
        uxs_iterator_assert(pos.debug_begin() == data() && pos.debug_end() == endp_);
        assert(data() <= pos.ptr() && pos.ptr() < endp_);
        std::move(pos.ptr() + 1, endp_, pos.ptr());
        --endp_;
        alloc_traits::destroy(*this, endp_);
        return iterator(pos.ptr(), data(), endp_);
    }

    iterator erase(const_iterator first, const_iterator last) {
        uxs_iterator_assert(first.debug_begin() == data() && first.debug_end() == endp_);
        uxs_iterator_assert(last.debug_begin() == data() && last.debug_end() == endp_);
        assert(data() <= first.ptr() && first.ptr() <= last.ptr() && last.ptr() <= endp_);
        if (first.ptr() != last.ptr()) {
            std::move(last.ptr(), endp_, first.ptr());
            const auto count = last.ptr() - first.ptr();
            endp_ -= count;
            destruct_items(endp_, endp_ + count);
        }
        return iterator(first.ptr(), data(), endp_);
    }

 protected:
    explicit fixed_dynarray_base(Ty* endp) noexcept : endp_(endp) {}

    template<typename... Args>
    void init(size_type count, Args&&... args);

    template<typename... Args>
    void resize_impl(size_type size, Args&&... args);

    void destruct_items(Ty* first, Ty* last) noexcept {
        destruct_items_dispatch(first, last,
                                std::bool_constant<std::is_trivially_destructible<Ty>::value &&
                                                   std::is_same<alloc_type, std::allocator<Ty>>::value>());
    }

    template<typename Ty_>
    void destruct_items_dispatch(Ty_* /*first*/, Ty_* /*last*/, std::true_type /* trivially destructible */) noexcept {}

    template<typename Ty_>
    void destruct_items_dispatch(Ty_* first, Ty_* last, std::false_type /* trivially destructible */) noexcept {
        for (; first != last; ++first) { alloc_traits::destroy(*this, first); };
    }

 private:
    Ty* endp_;
};

template<typename Ty, typename Alloc>
template<typename... Args>
void dynarray_base<Ty, Alloc>::init(size_type count, Args&&... args) {
    if (count > capacity()) { throw std::bad_alloc(); }
    Ty* dst = data();
    try {
        for (; dst != data() + count; ++dst) { alloc_traits::construct(*this, dst, std::forward<Args>(args)...); }
        endp_ = data() + count;
    } catch (...) {
        destruct_items(data(), dst);
        throw;
    }
}

template<typename Ty, typename Alloc>
template<typename... Args>
void dynarray_base<Ty, Alloc>::resize_impl(size_type size, Args&&... args) {
    if (size <= size()) {
        destruct_items(data() + size, endp_);
    } else if (size <= capacity()) {
        Ty* dst = endp_;
        try {
            for (; dst != data() + size; ++dst) { alloc_traits::construct(*this, dst, std::forward<Args>(args)...); }
        } catch (...) {
            destruct_items(endp_, dst);
            throw;
        }
    } else {
        throw std::bad_alloc();
    }
    endp_ = data() + size;
}

}  // namespace detail

template<typename Ty, std::size_t Capacity>
class fixed_dynarray : public detail::fixed_dynarray_base<Ty> {
 public:
    using value_type = typename detail::fixed_dynarray_base<Ty>::value_type;
    using size_type = typename detail::fixed_dynarray_base<Ty>::size_type;
    using pointer = typename detail::fixed_dynarray_base<Ty>::pointer;
    using const_pointer = typename detail::fixed_dynarray_base<Ty>::const_pointer;

    fixed_dynarray() noexcept : detail::fixed_dynarray_base<Ty>(data()) {}
    explicit fixed_dynarray(size_type count) : fixed_dynarray() { this->init(count); }
    fixed_dynarray(size_type count, const value_type& val) : fixed_dynarray() { this->init(count, val); }

    size_type capacity() const noexcept { return Capacity; }
    pointer data() noexcept { return reinterpret_cast<Ty*>(buf_); }
    const_pointer data() const noexcept { return reinterpret_cast<Ty*>(buf_); }

 private:
    alignas(std::alignment_of<Ty>::value) std::uint8_t buf_[Capacity * sizeof(Ty)];
};

template<typename Ty, typename Alloc>
class fixed_dynarray<> : protected std::allocator_traits<Alloc>::template rebind_alloc<Ty>,
                         public detail::fixed_dynarray_base<Ty> {
 private:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<Ty>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    explicit fixed_dynarray(size_type capacity, const Alloc& al = Alloc())
        : alloc_type(al), detail::dynarray_base<Ty, Alloc>(), data_(alloc_traits::allocate(*this, capacity)),
          capacity_(capacity) {}
    fixed_dynarray(size_type capacity, size_type count, const Alloc& al = Alloc()) : fixed_dynarray(capacity, al) {
        try {
            this->init(count);
        } catch (...) {
            alloc_traits::deallocate(*this, data_, capacity_);
            throw;
        }
    }
    fixed_dynarray(size_type capacity, size_type count, const value_type& val, const Alloc& al = Alloc())
        : fixed_dynarray(capacity, al) {
        try {
            this->init(count, val);
        } catch (...) {
            alloc_traits::deallocate(*this, data(), capacity_);
            throw;
        }
    }

    ~dynarray_base() { alloc_traits::deallocate(*this, data(), capacity_); }

    size_type max_size() const noexcept { return alloc_traits::max_size(*this); }
    allocator_type get_allocator() const noexcept { return allocator_type(*this); }

    size_type capacity() const noexcept { return capacity_; }
    pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }

 private:
    Ty* data_;
    size_type capacity_;
};

}  // namespace uxs
#endif
