#pragma once

#include "uxs/dllist.h"
#include "uxs/optional.h"
#include "uxs/raii_caller.h"
#include "uxs/raw_ptr.h"
#include "uxs/span.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <initializer_list>

namespace uxs {
namespace db {

enum class dtype {
    null = 0,
    boolean,
    integer,
    unsigned_integer,
    long_integer,
    unsigned_long_integer,
    double_precision,
    string,
    array,
    object,
};

template<typename CharT, typename Alloc>
class basic_value;

class UXS_EXPORT_ALL_STUFF_FOR_GNUC bad_value_access : public std::runtime_error {
 public:
    UXS_EXPORT explicit bad_value_access(const char* message);
    UXS_EXPORT explicit bad_value_access(const std::string& message);
    UXS_EXPORT const char* what() const noexcept override;
};

//-----------------------------------------------------------------------------
// Flexible array implementation
namespace detail {

enum class reserve_mode { absolute = 0, extra };

struct count_for_overwrite_t {
    std::size_t v;
};

struct capacity_t {
    std::size_t v;
};

template<typename Ty>
struct default_value {
    template<typename U>
    Ty operator()(const U&) const {
        return Ty();
    }
};

template<typename CharT, typename Alloc>
struct default_value<basic_value<CharT, Alloc>> {
    basic_value<CharT, Alloc> operator()(const Alloc& al) const { return basic_value<CharT, Alloc>(al); }
};

template<typename Ty, typename Alloc>
class flexarray_t {
 private:
    struct data_t {
        std::atomic<std::size_t> ref_count;
        Ty* endp;
        Ty* boundary;
        alignas(std::alignment_of<Ty>::value) std::uint8_t data_buf[1];
        Ty* data() noexcept { return reinterpret_cast<Ty*>(&data_buf); }
        std::size_t size() noexcept { return static_cast<std::size_t>(endp - data()); }
        std::size_t capacity() noexcept { return static_cast<std::size_t>(boundary - data()); }
        std::size_t avail() noexcept { return static_cast<std::size_t>(boundary - endp); }
    };

    using data_ptr = raw_ptr<data_t>;

 public:
    using const_view_type =
        std::conditional_t<est::is_character<Ty>::value, std::basic_string_view<Ty>, est::span<const Ty>>;
    using view_type = est::span<Ty>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;

    std::size_t size() const noexcept { return p_ ? p_->size() : 0; }
    const_view_type cview() const noexcept { return p_ ? const_view_type(p_->data(), p_->size()) : get_empty_view(); }

    template<typename Ty_ = Ty, typename = std::enable_if_t<est::is_character<Ty_>::value>>
    const Ty_* c_str() const noexcept {
        return p_ ? p_->data() : get_empty_view().data();
    }

    const Ty* cbegin() const noexcept { return p_->data(); }
    const Ty* cend() const noexcept { return p_->endp; }

    const Ty& operator[](std::size_t n_pos) const noexcept {
        assert(n_pos < size());
        return *(p_->data() + n_pos);
    }

    bool is_equal_to(flexarray_t other) const noexcept {
        if (p_ == other.p_) { return true; }
        const auto lhs = cview();
        const auto rhs = other.cview();
        return lhs.size() == rhs.size() && std::equal(lhs.begin(), lhs.end(), rhs.begin());
    }

    view_type view(alloc_type& al) {
        if (!p_) { return view_type(); }
        detach(al);
        return view_type(p_->data(), p_->size());
    }

    static flexarray_t make() { return flexarray_t{}; }

    template<typename... Args>
    static flexarray_t make(alloc_type& al, Args&&... args) {
        flexarray_t new_arr{};
        new_arr.construct(al, std::forward<Args>(args)...);
        return new_arr;
    }

    UXS_EXPORT void assign(alloc_type& al, const_view_type view);
    UXS_EXPORT void append(alloc_type& al, const_view_type view);
    UXS_EXPORT void insert(alloc_type& al, std::size_t n_pos, const_view_type view);

    UXS_EXPORT void assign(alloc_type& al, std::size_t count, const Ty& v);
    UXS_EXPORT void append(alloc_type& al, std::size_t count, const Ty& v);
    UXS_EXPORT void insert(alloc_type& al, std::size_t n_pos, std::size_t count, const Ty& v);

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void assign(alloc_type& al, InputIt first, InputIt last) {
        assign_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void append(alloc_type& al, InputIt first, InputIt last) {
        if (first == last) { return; }
        append_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void insert(alloc_type& al, std::size_t n_pos, InputIt first, InputIt last) {
        if (first == last) { return; }
        insert_dispatch(al, n_pos, first, last, est::is_random_access_iterator<InputIt>());
    }

    Ty& push_back(alloc_type& al, Ty&& v);
    UXS_EXPORT Ty& insert_item(alloc_type& al, std::size_t n_pos, Ty&& v);

    UXS_EXPORT void reserve(alloc_type& al, std::size_t count, reserve_mode mode);
    UXS_EXPORT void resize(alloc_type& al, std::size_t count);
    UXS_EXPORT void resize(alloc_type& al, std::size_t count, const Ty& v);
    UXS_EXPORT Ty* erase(alloc_type& al, std::size_t n_pos, std::size_t count);
    UXS_EXPORT void pop_back(alloc_type& al);
    UXS_EXPORT void clear(alloc_type& al) noexcept;

    void ref() noexcept {
        if (p_) { ++p_->ref_count; }
    }

    void unref(alloc_type& al) noexcept {
        if (p_ && --p_->ref_count == 0) { destruct(al, p_); }
    }

    void detach(alloc_type& al) {
        if (!p_ || p_->ref_count == 1) { return; }
        reset(al, make(al, *this, 0));
    }

    template<typename FillFn, typename Ty_ = Ty>
    void assign(alloc_type& al, std::enable_if_t<std::is_integral<Ty_>::value, count_for_overwrite_t> max_count,
                FillFn&& fn) {
        if (p_ && p_->ref_count == 1 && max_count.v <= p_->capacity()) {
            p_->endp = p_->data();
            const auto finish_guard = make_raii_caller(+[](data_ptr p) { put_tail_zero(p->endp); }, p_);
            p_->endp += fn(est::as_span(p_->data(), max_count.v));
        } else {
            reset(al, make(al, max_count, std::forward<FillFn>(fn)));
        }
    }

    template<typename FillFn, typename Ty_ = Ty>
    void append(alloc_type& al, std::enable_if_t<std::is_integral<Ty_>::value, count_for_overwrite_t> max_count,
                FillFn&& fn) {
        if (!max_count.v) { return; }
        reserve(al, max_count.v, reserve_mode::extra);
        const auto finish_guard = make_raii_caller(+[](data_ptr p) { put_tail_zero(p->endp); }, p_);
        p_->endp += fn(est::as_span(p_->endp, max_count.v));
    }

 private:
    data_ptr p_;

    enum : unsigned { tail_zero = est::is_character<Ty>::value ? 1 : 0 };

    void construct(alloc_type& al, capacity_t capacity) {
        if (capacity.v) { p_ = alloc_checked(al, capacity.v); }
    }
    UXS_EXPORT void construct(alloc_type& al, flexarray_t other, std::size_t extra);
    UXS_EXPORT void construct(alloc_type& al, const_view_type view);
    UXS_EXPORT void construct(alloc_type& al, std::size_t count);
    UXS_EXPORT void construct(alloc_type& al, std::size_t count, const Ty& v);

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void construct(alloc_type& al, InputIt first, InputIt last) {
        if (first == last) { return; }
        construct_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    template<typename FillFn, typename Ty_ = Ty>
    void construct(alloc_type& al, std::enable_if_t<std::is_integral<Ty_>::value, count_for_overwrite_t> max_count,
                   FillFn&& fn) {
        if (!max_count.v) { return; }
        p_ = alloc_checked(al, max_count.v);
        try {
            p_->endp += fn(est::as_span(p_->data(), max_count.v));
            put_tail_zero(p_->endp);
        } catch (...) {
            destruct(al, p_);
            throw;
        }
    }

    static void put_tail_zero(Ty* p) noexcept { put_tail_zero_dispatch(p, est::is_character<Ty>()); }

    template<typename Ty_>
    static void put_tail_zero_dispatch(Ty_* p, std::true_type /* is character */) noexcept {
        *p = '\0';
    }

    template<typename Ty_>
    static void put_tail_zero_dispatch(Ty_* /*p*/, std::false_type /* is character */) noexcept {}

    static const_view_type get_empty_view() noexcept { return get_empty_view_dispatch(est::is_character<Ty>()); }

    template<typename Ty_ = Ty>
    static const_view_type get_empty_view_dispatch(std::true_type /* is character */) noexcept {
        static constexpr Ty empty_string[1] = {'\0'};
        return const_view_type(empty_string, 0);  // NOLINT(bugprone-string-constructor)
    }

    template<typename Ty_ = Ty>
    static const_view_type get_empty_view_dispatch(std::false_type /* is character */) noexcept {
        return const_view_type();
    }

    template<typename InputIt>
    void construct_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void construct_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    template<typename InputIt>
    void assign_no_relocate(std::size_t count, InputIt first);

    template<typename InputIt>
    void assign_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void assign_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    template<typename InputIt>
    void append_one_by_one(alloc_type& al, InputIt first, InputIt last);

    template<typename InputIt>
    void append_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void append_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    template<typename InputIt>
    void insert_dispatch(alloc_type& al, std::size_t n_pos, InputIt first, InputIt last,
                         std::true_type /* random access iterator */);
    template<typename InputIt>
    void insert_dispatch(alloc_type& al, std::size_t n_pos, InputIt first, InputIt last,
                         std::false_type /* random access iterator */);

    static Ty* destruct_items(Ty* first, Ty* last) noexcept {
        destruct_items_dispatch(first, last, std::bool_constant<std::is_trivially_destructible<Ty>::value>());
        put_tail_zero(first);
        return first;
    }

    template<typename Ty_>
    static void destruct_items_dispatch(Ty_* /*first*/, Ty_* /*last*/,
                                        std::true_type /* trivially destructible */) noexcept {}

    template<typename Ty_>
    static void destruct_items_dispatch(Ty_* first, Ty_* last, std::false_type /* trivially destructible */) noexcept {
        for (; first != last; ++first) { first->~Ty(); }
    }

    template<typename InputIt>
    static Ty* construct_items_copy(Ty* dst, std::size_t count, InputIt first) {
        const auto finish_guard = make_raii_caller(+[](Ty* dst) { put_tail_zero(dst); }, std::cref(dst));
        dst = std::uninitialized_copy_n(first, count, dst);
        return dst;
    }

    static Ty* construct_items_fill(Ty* dst, std::size_t count, const Ty& v) noexcept {
        dst = std::uninitialized_fill_n(dst, count, v);
        put_tail_zero(dst);
        return dst;
    }

    UXS_EXPORT void grow(alloc_type& al, std::size_t extra);
    UXS_EXPORT static void destruct(alloc_type& al, data_ptr p) noexcept;

    void reset(alloc_type& al, flexarray_t other) noexcept {
        unref(al);
        p_ = other.p_;
    }

    static std::size_t max_size(const alloc_type& al) noexcept {
        return (alloc_traits::max_size(al) * sizeof(typename alloc_traits::value_type) - offsetof(data_t, data_buf)) /
                   sizeof(Ty) -
               tail_zero;
    }
    static std::size_t get_alloc_sz(std::size_t capacity) noexcept {
        return (offsetof(data_t, data_buf) + (capacity + tail_zero) * sizeof(Ty) +
                sizeof(typename alloc_traits::value_type) - 1) /
               sizeof(typename alloc_traits::value_type);
    }
    static std::size_t get_actual_capacity(std::size_t alloc_sz) noexcept {
        return (alloc_sz * sizeof(typename alloc_traits::value_type) - offsetof(data_t, data_buf)) / sizeof(Ty) -
               tail_zero;
    }

    UXS_NODISCARD UXS_EXPORT static data_ptr alloc(alloc_type& al, std::size_t capacity);
    UXS_NODISCARD static data_ptr alloc_checked(alloc_type& al, std::size_t capacity) {
        if (capacity > max_size(al)) { report_too_much_to_allocate_error(); }
        return alloc(al, capacity);
    }

    static void dealloc(alloc_type& al, data_ptr p) noexcept {
        alloc_traits::deallocate(al, reinterpret_cast<typename alloc_traits::value_type*>(p.get()),
                                 get_alloc_sz(p->capacity()));
    }
};

template<typename Ty, typename Alloc>
Ty& flexarray_t<Ty, Alloc>::push_back(alloc_type& al, Ty&& v) {
    if (!p_ || p_->ref_count > 1 || p_->endp == p_->boundary) { reserve(al, 1, reserve_mode::extra); }
    Ty* item = p_->endp;
    ::new (item) Ty(std::move(v));
    ++p_->endp;
    put_tail_zero(p_->endp);
    return *item;
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::construct_dispatch(alloc_type& al, InputIt first, InputIt last,
                                                std::true_type /* random access iterator */) {
    const std::size_t count = static_cast<std::size_t>(last - first);
    p_ = alloc_checked(al, count);
    try {
        p_->endp = construct_items_copy(p_->data(), count, first);
    } catch (...) {
        destruct(al, p_);
        throw;
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::construct_dispatch(alloc_type& al, InputIt first, InputIt last,
                                                std::false_type /* random access iterator */) {
    p_ = alloc(al, 1);
    try {
        append_one_by_one(al, first, last);
    } catch (...) {
        destruct(al, p_);
        throw;
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::assign_no_relocate(std::size_t count, InputIt first) {
    Ty* dst = std::copy_n(first, std::min(count, p_->size()), p_->data());
    if (dst == p_->endp) {
        p_->endp = construct_items_copy(dst, count - p_->size(), first + p_->size());
    } else {
        p_->endp = destruct_items(dst, p_->endp);
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::assign_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::true_type /* random access iterator */) {
    const std::size_t count = static_cast<std::size_t>(last - first);
    if (p_ && p_->ref_count == 1 && count <= p_->capacity()) {
        assign_no_relocate(count, first);
    } else {
        reset(al, make(al, first, last));
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::assign_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::false_type /* random access iterator */) {
    if (p_ && p_->ref_count == 1) {
        Ty* dst = p_->data();
        for (; dst != p_->endp && first != last; (void)++first, ++dst) { *dst = *first; }
        if (dst == p_->endp) {
            append_one_by_one(al, first, last);
        } else {
            p_->endp = destruct_items(dst, p_->endp);
        }
    } else {
        reset(al, make(al, first, last));
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::append_one_by_one(alloc_type& al, InputIt first, InputIt last) {
    for (; first != last; ++first) {
        if (p_->endp == p_->boundary) { grow(al, 1); }
        ::new (p_->endp) Ty(*first);
        ++p_->endp;
        put_tail_zero(p_->endp);
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::append_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::true_type /* random access iterator */) {
    const std::size_t count = static_cast<std::size_t>(last - first);
    reserve(al, count, reserve_mode::extra);
    p_->endp = construct_items_copy(p_->endp, count, first);
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::append_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::false_type /* random access iterator */) {
    reserve(al, 1, reserve_mode::extra);
    append_one_by_one(al, first, last);
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::insert_dispatch(alloc_type& al, std::size_t n_pos, InputIt first, InputIt last,
                                             std::true_type /* random access iterator */) {
    const std::size_t count = static_cast<std::size_t>(last - first);
    reserve(al, count, reserve_mode::extra);
    const std::size_t tail = n_pos < p_->size() ? p_->size() - n_pos : 0;
    const std::size_t mid = count > tail ? tail : count;
    Ty* endp0 = p_->endp;
    p_->endp = construct_items_copy(endp0, count - mid, first + mid);
    if (!mid) { return; }
    p_->endp = construct_items_copy(p_->endp, mid, std::make_move_iterator(endp0 - mid));
    std::move_backward(p_->data() + n_pos, endp0 - mid, endp0);
    std::copy_n(first, mid, p_->data() + n_pos);
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void flexarray_t<Ty, Alloc>::insert_dispatch(alloc_type& al, std::size_t n_pos, InputIt first, InputIt last,
                                             std::false_type /* random access iterator */) {
    const std::size_t old_size = size();
    reserve(al, 1, reserve_mode::extra);
    append_one_by_one(al, first, last);
    if (n_pos < old_size) { std::rotate(p_->data() + n_pos, p_->data() + old_size, p_->endp); }
}

}  // namespace detail

//-----------------------------------------------------------------------------
// Object container implementation
namespace detail {

template<typename CharT, typename Alloc>
class object_node;

template<typename CharT, typename Alloc>
class object_node_handle;

template<typename CharT, typename Alloc>
class object_node_chain;

template<typename CharT, typename Alloc>
class object_t;

struct list_links_t {
#if __cplusplus < 201703L
    list_links_t(list_links_t* next, list_links_t* prev) noexcept : next(next), prev(prev) {}
#endif  // __cplusplus < 201703L
    list_links_t* next;
    list_links_t* prev;
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    list_links_t* head = nullptr;
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0
};

template<typename CharT, typename Alloc>
struct object_node_traits {
    using iterator_node_t = list_links_t;
    using node_t = object_node<CharT, Alloc>;
    static list_links_t* get_next(list_links_t* node) { return node->next; }
    static list_links_t* get_prev(list_links_t* node) { return node->prev; }
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    static void set_head(list_links_t* node, list_links_t* head) { node->head = head; }
    static list_links_t* get_head(list_links_t* node) { return node->head; }
    static list_links_t* get_front(list_links_t* head) { return head->next; }
#else   // UXS_ITERATOR_DEBUG_LEVEL != 0
    static void set_head(list_links_t* /*node*/, list_links_t* /*head*/) {}
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0
    static object_node<CharT, Alloc>& get_value(list_links_t* node) { return *node_t::from_links(node); }
};

template<typename CharT, typename Alloc>
class object_node {
 public:
    using char_type = CharT;
    using key_type = std::basic_string_view<char_type>;
    using value_type = basic_value<CharT, Alloc>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;

    object_node(const object_node&) = delete;
    object_node& operator=(const object_node&) = delete;

    key_type key() const noexcept { return key_type(key_chars(), key_sz_); }
    const value_type& value() const& noexcept { return *reinterpret_cast<const value_type*>(&x_); }
    value_type& value() & noexcept { return *reinterpret_cast<value_type*>(&x_); }
    value_type&& value() && noexcept { return std::move(*reinterpret_cast<value_type*>(&x_)); }

    friend bool operator==(const object_node& lhs, const object_node& rhs) noexcept {
        return lhs.key() == rhs.key() && lhs.value() == rhs.value();
    }
    friend bool operator!=(const object_node& lhs, const object_node& rhs) noexcept { return !(lhs == rhs); }

 private:
    friend struct object_node_traits<CharT, Alloc>;
    friend class object_node_handle<CharT, Alloc>;
    friend class object_node_chain<CharT, Alloc>;
    friend class object_t<CharT, Alloc>;

    list_links_t links_;
    list_links_t* bucket_next_;
    std::size_t hash_code_;
    alignas(std::alignment_of<value_type>::value) std::uint8_t x_[sizeof(value_type)];
    std::size_t key_sz_;
    std::size_t key_capacity_;
    char_type key_chars_buf_[1];

    enum : unsigned { tail_zero = 1 };

    const char_type* key_chars() const noexcept { return key_chars_buf_; }
    char_type* key_chars() noexcept { return key_chars_buf_; }

    void put_tail_zero() noexcept { key_chars()[key_sz_] = '\0'; }

    UXS_NODISCARD static object_node* construct(alloc_type& al, key_type key, value_type&& v) {
        object_node* node = alloc(al, key.size());
        node->key_sz_ = key.size();
        std::memcpy(node->key_chars(), key.data(), key.size() * sizeof(CharT));
        node->put_tail_zero();
        ::new (&node->value()) value_type(std::move(v));
        return node;
    }

    template<typename FillFn>
    UXS_NODISCARD static object_node* construct(alloc_type& al, std::size_t max_key_length, FillFn&& fill_key_fn,
                                                value_type&& v) {
        object_node* node = alloc(al, max_key_length);
        try {
            node->key_sz_ = fill_key_fn(est::as_span(node->key_chars(), max_key_length));
            node->put_tail_zero();
            ::new (&node->value()) value_type(std::move(v));
            return node;
        } catch (...) {
            dealloc(al, node);
            throw;
        }
    }

    void set_key(key_type key) {
        key_sz_ = key.size();
        std::memcpy(key_chars(), key.data(), key.size() * sizeof(CharT));
        put_tail_zero();
    }

    template<typename FillFn>
    void set_key(std::size_t max_key_length, FillFn&& fill_key_fn) {
        key_sz_ = 0;
        const auto finish_guard = make_raii_caller(+[](object_node& self) { self.put_tail_zero(); }, std::ref(*this));
        key_sz_ = fill_key_fn(est::as_span(key_chars(), max_key_length));
    }

    object_node& copy(alloc_type& al) const { return *construct(al, key(), value_type(value())); }

    static object_node* from_links(list_links_t* links) noexcept {
        return get_containing_record<object_node, offsetof(object_node, links_)>(links);
    }

    static void destroy(alloc_type& al, object_node* node) noexcept {
        node->value().~value_type();
        dealloc(al, node);
    }

    static std::size_t max_size(const alloc_type& al) noexcept {
        return (alloc_traits::max_size(al) * sizeof(typename alloc_traits::value_type) -
                offsetof(object_node, key_chars_buf_)) /
                   sizeof(char_type) -
               tail_zero;
    }
    static std::size_t get_alloc_sz(std::size_t key_capacity) noexcept {
        return (offsetof(object_node, key_chars_buf_) + (key_capacity + tail_zero) * sizeof(char_type) +
                sizeof(typename alloc_traits::value_type) - 1) /
               sizeof(typename alloc_traits::value_type);
    }
    static std::size_t get_actual_capacity(std::size_t alloc_sz) noexcept {
        return (alloc_sz * sizeof(typename alloc_traits::value_type) - offsetof(object_node, key_chars_buf_)) /
                   sizeof(char_type) -
               tail_zero;
    }

    UXS_NODISCARD UXS_EXPORT static object_node* alloc(alloc_type& al, std::size_t key_length);

    static void dealloc(alloc_type& al, object_node* node) noexcept {
        alloc_traits::deallocate(al, reinterpret_cast<typename alloc_traits::value_type*>(node),
                                 get_alloc_sz(node->key_capacity_));
    }

    UXS_EXPORT static void destroy_nodes(alloc_type& al, list_links_t* head) noexcept;

    static void is_same_alloc(const alloc_type& al1, const alloc_type& al2) {
        is_same_alloc_dispatch(al1, al2, typename alloc_traits::is_always_equal());
    }

    template<typename Alloc_ = Alloc>
    static void is_same_alloc_dispatch(const alloc_type& /*al1*/, const alloc_type& /*al2*/,
                                       std::true_type /* always equal allocators */) noexcept {}

    template<typename Alloc_ = Alloc>
    static void is_same_alloc_dispatch(const alloc_type& al1, const alloc_type& al2,
                                       std::false_type /* always equal allocators */) {
        if (al1 != al2) { report_inconsistent_allocator_error(); }
    }
};

template<std::size_t I, typename CharT, typename Alloc, typename = std::enable_if_t<I == 0>>
auto get(const object_node<CharT, Alloc>& v) noexcept -> decltype(v.key()) {
    return v.key();
}
template<std::size_t I, typename CharT, typename Alloc, typename = std::enable_if_t<I == 1>>
auto get(const object_node<CharT, Alloc>& v) noexcept -> decltype(v.value()) {
    return v.value();
}
template<std::size_t I, typename CharT, typename Alloc, typename = std::enable_if_t<I == 1>>
auto get(object_node<CharT, Alloc>& v) noexcept -> decltype(v.value()) {
    return v.value();
}
template<std::size_t I, typename CharT, typename Alloc, typename = std::enable_if_t<I == 1>>
auto get(object_node<CharT, Alloc>&& v) noexcept -> decltype(std::move(v).value()) {
    return std::move(v).value();
}

// --------------------------

template<typename Alloc>
using optional_node_allocator_t = std::conditional_t<
    std::is_empty<Alloc>::value && std::is_nothrow_default_constructible<Alloc>::value, Alloc, est::optional<Alloc>>;

template<typename CharT, typename Alloc>
class object_node_handle
    : protected optional_node_allocator_t<typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>> {
 private:
    using node_t = object_node<CharT, Alloc>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;
    using optional_alloc_type = optional_node_allocator_t<alloc_type>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    using char_type = CharT;
    using allocator_type = Alloc;
    using key_type = std::basic_string_view<char_type>;
    using value_type = basic_value<CharT, Alloc>;
    using size_type = std::size_t;

    object_node_handle() noexcept = default;

    object_node_handle(const Alloc& al, key_type key, value_type v)
        : optional_alloc_type(al), node_(node_t::construct(get_alloc(), key, std::move(v))) {}

    template<typename FillFn>
    object_node_handle(const Alloc& al, size_type max_key_length, FillFn&& fill_key_fn, value_type&& v)
        : optional_alloc_type(al),
          node_(node_t::construct(get_alloc(), max_key_length, std::forward<FillFn>(fill_key_fn), std::move(v))) {}

    ~object_node_handle() {
        if (node_) { node_t::destroy(get_alloc(), node_.get()); }
    }

    object_node_handle(object_node_handle&& other) noexcept
        : optional_alloc_type(std::move(static_cast<optional_alloc_type&>(other))), node_(other.node_) {
        other.node_ = nullptr;
    }

    object_node_handle& operator=(object_node_handle&& other) noexcept {
        if (&other == this) { return *this; }
        if (node_) { node_t::destroy(get_alloc(), node_.get()); }
        optional_alloc_type::operator=(std::move(static_cast<optional_alloc_type&>(other)));
        node_ = other.node_;
        other.node_ = nullptr;
        return *this;
    }

    allocator_type get_allocator() const noexcept {
        return allocator_type(const_cast<object_node_handle&>(*this).get_alloc());
    }

    bool empty() const noexcept { return !node_; }
    explicit operator bool() const noexcept { return !empty(); }

    void set_key(key_type key) {
        if (key.size() <= node_->key_capacity_) {
            node_->set_key(key);
        } else {
            raw_ptr<node_t> node(node_t::construct(get_alloc(), key, std::move(node_->value())));
            node_t::destroy(get_alloc(), node_.get());
            node_ = node;
        }
    }

    template<typename FillFn>
    void set_key(size_type max_key_length, FillFn&& fill_key_fn) {
        if (max_key_length <= node_->key_capacity_) {
            node_->set_key(max_key_length, std::forward<FillFn>(fill_key_fn));
        } else {
            raw_ptr<node_t> node(node_t::construct(get_alloc(), max_key_length, std::forward<FillFn>(fill_key_fn),
                                                   std::move(node_->value())));
            node_t::destroy(get_alloc(), node_.get());
            node_ = node;
        }
    }

    const node_t& operator*() const noexcept { return *node_; }
    node_t& operator*() noexcept { return *node_; }

    const node_t* operator->() const noexcept { return &**this; }
    node_t* operator->() noexcept { return &**this; }

    void swap(object_node_handle& other) noexcept {
        if (&other == this) { return; }
        std::swap(static_cast<optional_alloc_type&>(*this), static_cast<optional_alloc_type&>(other));
        std::swap(node_, other.node_);
    }

 private:
    friend class object_node_chain<CharT, Alloc>;
    friend class object_t<CharT, Alloc>;

    raw_ptr<node_t> node_{nullptr};

    object_node_handle(const alloc_type& al, node_t* node) noexcept : optional_alloc_type(al), node_(node) {
        assert(node_);
    }

    node_t& release() && noexcept {
        node_t& node = *node_;
        node_ = nullptr;
        return node;
    }

    alloc_type& get_alloc() { return get_alloc_dispatch(std::is_same<optional_alloc_type, alloc_type>()); }

    template<typename Alloc_ = Alloc>
    alloc_type& get_alloc_dispatch(std::true_type) {
        return *this;
    }

    template<typename Alloc_ = Alloc>
    alloc_type& get_alloc_dispatch(std::false_type) {
        return *static_cast<optional_alloc_type&>(*this);
    }
};

template<typename CharT, typename Alloc>
class object_node_chain : protected std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t> {
 private:
    using node_t = object_node<CharT, Alloc>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    using char_type = CharT;
    using allocator_type = Alloc;
    using node_handle = object_node_handle<CharT, Alloc>;
    using size_type = std::size_t;

    explicit object_node_chain(const alloc_type& al) noexcept : alloc_type(al), head_{&head_, &head_}, size_(0) {}

    ~object_node_chain() { node_t::destroy_nodes(*this, &head_); }

    object_node_chain(object_node_chain&& other) noexcept
        : alloc_type(std::move(static_cast<alloc_type&>(other))), head_{&head_, &head_}, size_(other.size_) {
        if (other.size_) { dllist_insert_before(&head_, other.head_.next, other.head_.prev); }
        dllist_make_cycle(&other.head_);
        other.size_ = 0;
    }

    object_node_chain& operator=(object_node_chain&& other) noexcept {
        if (&other == this) { return *this; }
        node_t::destroy_nodes(*this, &head_);
        alloc_type::operator=(std::move(static_cast<alloc_type&>(other)));
        dllist_make_cycle(&head_);
        if (other.size_) { dllist_insert_before(&head_, other.head_.next, other.head_.prev); }
        size_ = other.size_;
        dllist_make_cycle(&other.head_);
        other.size_ = 0;
        return *this;
    }

    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }

    bool empty() noexcept { return size_ == 0; }
    size_type size() noexcept { return size_; }

    void push_back(node_handle&& h) {
        node_t::is_same_alloc(*this, h.get_alloc());
        append(std::move(h).release());
    }

    node_handle pop_front() noexcept {
        assert(size_);
        node_t* node = node_t::from_links(head_.next);
        dllist_remove(head_.next);
        --size_;
        return node_handle(*this, node);
    }

    void swap(object_node_chain& other) noexcept {
        if (&other == this) { return; }
        std::swap(static_cast<alloc_type&>(*this), static_cast<alloc_type&>(other));
        const auto tmp = head_;
        dllist_make_cycle(&head_);
        if (other.size_ != 0) { dllist_insert_before(&head_, other.head_.next, other.head_.prev); }
        dllist_make_cycle(&other.head_);
        if (size_ != 0) { dllist_insert_before(&other.head_, tmp.next, tmp.prev); }
        std::swap(size_, other.size_);
    }

 private:
    friend class object_t<CharT, Alloc>;

    list_links_t head_;
    size_type size_;

    void append(node_t& node) {
        dllist_insert_before(&head_, &node.links_);
        ++size_;
    }

    void append(list_links_t* first, list_links_t* last, std::size_t count) {
        dllist_insert_before(&head_, first, last->prev);
        size_ += count;
    }
};

// --------------------------

template<typename ValueType, typename Iter>
struct append_return_type {
    Iter position;
    bool appended;
    ValueType value;
};

template<typename NodeHandleType, typename Iter>
struct extract_return_type {
    NodeHandleType node;
    Iter next;
};

template<typename CharT, typename Alloc>
class object_t {
 private:
    struct data_t {
        std::atomic<std::size_t> ref_count;
        list_links_t head;
        std::size_t size;
        std::size_t bucket_count;
        list_links_t* data_buf[1];
        list_links_t** hashtbl() noexcept { return data_buf; }
        void clear() noexcept {
            dllist_make_cycle(&head);
            node_traits::set_head(&head, &head);
            size = 0;
            std::fill_n(hashtbl(), bucket_count, nullptr);
        }
    };

    using data_ptr = raw_ptr<data_t>;

 public:
    using key_type = std::basic_string_view<CharT>;
    using value_type = basic_value<CharT, Alloc>;
    using node_handle = object_node_handle<CharT, Alloc>;
    using node_chain = object_node_chain<CharT, Alloc>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;
    using node_traits = object_node_traits<CharT, Alloc>;
    using node_t = typename node_traits::node_t;
    using hasher_t = std::hash<key_type>;

    struct iterator_traits : node_traits {
        using value_type = object_node<CharT, Alloc>;
        using difference_type = std::ptrdiff_t;
        using pointer = value_type*;
        using const_pointer = const value_type*;
        using reference = value_type&;
        using const_reference = const value_type&;
    };

    using iterator = est::list_iterator<iterator_traits, false>;
    using const_iterator = est::list_iterator<iterator_traits, true>;

    template<typename... Args>
    static object_t make(alloc_type& al, Args&&... args) {
        object_t new_obj;
        new_obj.construct(al, std::forward<Args>(args)...);
        return new_obj;
    }

    std::size_t size() const noexcept { return p_->size; }
    list_links_t* cbegin() const noexcept { return p_->head.next; }
    list_links_t* cend() const noexcept { return &p_->head; }
    UXS_EXPORT list_links_t* cfind(key_type key) const noexcept;
    UXS_EXPORT std::size_t count(key_type key) const noexcept;

    bool is_equal_to(object_t other) const noexcept {
        if (p_ == other.p_) { return true; }
        return size() == other.size() &&
               std::equal(const_iterator(cbegin()), const_iterator(cend()), const_iterator(other.cbegin()));
    }

    void assign(alloc_type& al, std::initializer_list<value_type> init_list);
    void append(alloc_type& al, std::initializer_list<value_type> init_list);

    template<typename InputIt>
    void assign(alloc_type& al, InputIt first, InputIt last) {
        assign_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    template<typename InputIt>
    void append(alloc_type& al, InputIt first, InputIt last) {
        if (first == last) { return; }
        append_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    list_links_t* append_new(alloc_type& al, key_type key, value_type&& v) {
        if (p_->ref_count > 1 || size() == p_->bucket_count) { reserve(al, 1, reserve_mode::extra); }
        node_t& node = *node_t::construct(al, key, std::move(v));
        append_node(node);
        return &node.links_;
    }

    template<typename FillFn>
    list_links_t* append_new(alloc_type& al, std::size_t max_key_length, FillFn&& fill_key_fn, value_type&& v) {
        if (p_->ref_count > 1 || size() == p_->bucket_count) { reserve(al, 1, reserve_mode::extra); }
        node_t& node = *node_t::construct(al, max_key_length, std::forward<FillFn>(fill_key_fn), std::move(v));
        append_node(node);
        return &node.links_;
    }

    list_links_t* append_new(alloc_type& al, node_handle&& h) {
        node_t::is_same_alloc(al, h.get_alloc());
        if (p_->ref_count > 1 || size() == p_->bucket_count) { reserve(al, 1, reserve_mode::extra); }
        node_t& node = std::move(h).release();
        append_node(node);
        return &node.links_;
    }

    append_return_type<value_type, list_links_t*> append_unique(alloc_type& al, key_type key, value_type&& v) {
        if (p_->ref_count > 1 || size() == p_->bucket_count) { reserve(al, 1, reserve_mode::extra); }
        const auto result = find_hash_position(key);
        if (*result.p_bucket_next) { return {*result.p_bucket_next, false, std::move(v)}; }
        node_t& node = *node_t::construct(al, key, std::move(v));
        append_node(node, result);
        return {&node.links_, true, {}};
    }

    append_return_type<node_handle, list_links_t*> append_unique(alloc_type& al, node_handle&& h) {
        node_t::is_same_alloc(al, h.get_alloc());
        if (p_->ref_count > 1 || size() == p_->bucket_count) { reserve(al, 1, reserve_mode::extra); }
        const auto result = find_hash_position(h.node_->key());
        if (*result.p_bucket_next) { return {*result.p_bucket_next, false, std::move(h)}; }
        node_t& node = std::move(h).release();
        append_node(node, result);
        return {&node.links_, true, {}};
    }

    UXS_EXPORT void reserve(alloc_type& al, std::size_t count, reserve_mode mode);
    UXS_EXPORT list_links_t* erase(alloc_type& al, list_links_t* first, list_links_t* last);
    UXS_EXPORT std::size_t erase(alloc_type& al, key_type key);
    UXS_EXPORT extract_return_type<node_handle, list_links_t*> extract(alloc_type& al, list_links_t* pos);
    UXS_EXPORT list_links_t* extract(alloc_type& al, list_links_t* first, list_links_t* last, node_chain& chain);
    UXS_EXPORT void extract(alloc_type& al, key_type key, node_chain& chain);
    UXS_EXPORT void extract_all(alloc_type& al, node_chain& chain);
    UXS_EXPORT void clear(alloc_type& al);

    void ref() noexcept { ++p_->ref_count; }

    void unref(alloc_type& al) noexcept {
        if (--p_->ref_count == 0) { destruct(al); }
    }

    void detach(alloc_type& al) {
        if (p_->ref_count == 1) { return; }
        reset(al, make(al, *this, 0));
    }

 private:
    data_ptr p_;

    struct hash_position_t {
        list_links_t** p_bucket_next;
        std::size_t hash_code;
    };

    void construct(alloc_type& al) { p_ = alloc(al, 1); }

    void construct(alloc_type& al, capacity_t bucket_count) {
        if (bucket_count.v > max_size(al)) { report_too_much_to_allocate_error(); }
        p_ = alloc(al, std::max<std::size_t>(bucket_count.v, 1));
    }

    UXS_EXPORT void construct(alloc_type& al, object_t other, std::size_t extra);

    template<typename InputIt>
    void construct(alloc_type& al, InputIt first, InputIt last) {
        construct_dispatch(al, first, last, est::is_random_access_iterator<InputIt>());
    }

    void construct(alloc_type& al, std::initializer_list<value_type> init_list);

    template<typename InputIt>
    void construct_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void construct_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    template<typename InputIt>
    void assign_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void assign_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    void append_no_relocate(alloc_type& al, std::initializer_list<value_type> init_list);

    template<typename InputIt>
    void append_no_relocate(alloc_type& al, InputIt first, InputIt last);

    template<typename InputIt>
    void append_one_by_one(alloc_type& al, InputIt first, InputIt last);

    template<typename InputIt>
    void append_dispatch(alloc_type& al, InputIt first, InputIt last, std::true_type /* random access iterator */);
    template<typename InputIt>
    void append_dispatch(alloc_type& al, InputIt first, InputIt last, std::false_type /* random access iterator */);

    UXS_EXPORT void append_node(node_t& node) noexcept;
    UXS_EXPORT void append_node(node_t& node, hash_position_t pos) noexcept;
    UXS_EXPORT void rehash(alloc_type& al, std::size_t extra);
    UXS_EXPORT void destruct(alloc_type& al) noexcept;

    list_links_t** find_hash_position(key_type key, std::size_t hash_code) const noexcept;
    UXS_EXPORT hash_position_t find_hash_position(key_type key) const noexcept;

    void remove_all_nodes(alloc_type& al) noexcept;

    void append_node(alloc_type& al, node_handle&& h) {
        node_t::is_same_alloc(al, h.get_alloc());
        append_node(std::move(h).release());
    }

    template<typename U>
    void append_node(alloc_type& al, U&& v) {
        const key_type key = std::get<0>(std::as_const(v));
        append_node(*node_t::construct(al, key, value_type(std::get<1>(std::forward<U>(v)))));
    }

    void append_copy(alloc_type& al, const node_t& node) {
        append_node(node.copy(al), {find_hash_position(node.key(), node.hash_code_), node.hash_code_});
    }

    void append_copy_range(alloc_type& al, list_links_t* first, list_links_t* last);

    template<typename CollectFn, typename CollectCopyFn = est::identity>
    list_links_t* extract_impl(alloc_type& al, list_links_t* first, list_links_t* last, CollectFn&& collect_fn,
                               CollectCopyFn&& collect_copy_fn = {});

    template<typename CollectFn, typename CollectCopyFn = est::identity>
    std::size_t extract_impl(alloc_type& al, key_type key, CollectFn&& collect_fn, CollectCopyFn&& collect_copy_fn = {});

    bool check_node_range(list_links_t* first, list_links_t* last);

    template<typename CollectFn>
    void collect_node_range_dispatch(list_links_t* /*first*/, list_links_t* /*last*/, CollectFn&& /*collect_fn*/,
                                     std::true_type /* est::identity */) {}

    template<typename CollectFn>
    void collect_node_range_dispatch(list_links_t* first, list_links_t* last, CollectFn&& collect_fn,
                                     std::false_type /* est::identity */) {
        for (; first != last; first = first->next) { collect_fn(*node_t::from_links(first)); }
    }

    void reset(alloc_type& al, object_t other) noexcept {
        unref(al);
        p_ = other.p_;
    }

    static std::size_t max_size(const alloc_type& al) noexcept {
        return (alloc_traits::max_size(al) * sizeof(typename alloc_traits::value_type) - offsetof(data_t, data_buf)) /
               sizeof(list_links_t*);
    }
    static std::size_t get_alloc_sz(std::size_t bucket_count) noexcept {
        return (offsetof(data_t, data_buf) + bucket_count * sizeof(list_links_t*) +
                sizeof(typename alloc_traits::value_type) - 1) /
               sizeof(typename alloc_traits::value_type);
    }
    static std::size_t get_actual_capacity(std::size_t alloc_sz) noexcept {
        return (alloc_sz * sizeof(typename alloc_traits::value_type) - offsetof(data_t, data_buf)) /
               sizeof(list_links_t*);
    }

    UXS_NODISCARD UXS_EXPORT static data_ptr alloc(alloc_type& al, std::size_t bucket_count);

    static void dealloc(alloc_type& al, data_ptr p) noexcept {
        alloc_traits::deallocate(al, reinterpret_cast<typename alloc_traits::value_type*>(p.get()),
                                 get_alloc_sz(p->bucket_count));
    }
};

template<typename Ty, typename Alloc>
void object_t<Ty, Alloc>::remove_all_nodes(alloc_type& al) noexcept {
    node_t::destroy_nodes(al, cend());
    p_->clear();
}

template<typename Ty, typename Alloc>
void object_t<Ty, Alloc>::append_copy_range(alloc_type& al, list_links_t* first, list_links_t* last) {
    for (; first != last; first = first->next) { append_copy(al, *node_t::from_links(first)); }
}

template<typename Ty, typename Alloc>
bool object_t<Ty, Alloc>::check_node_range(list_links_t* first, list_links_t* last) {
    for (; first != last; first = first->next) {
        if (first == cend()) { return false; }
    }
    return true;
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void object_t<Ty, Alloc>::construct_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::true_type /* random access iterator */) {
    construct(al, capacity_t{static_cast<std::size_t>(last - first)});
    try {
        append_no_relocate(al, first, last);
    } catch (...) {
        destruct(al);
        throw;
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void object_t<Ty, Alloc>::construct_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::false_type /* random access iterator */) {
    construct(al);
    try {
        append_one_by_one(al, first, last);
    } catch (...) {
        destruct(al);
        throw;
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void object_t<Ty, Alloc>::assign_dispatch(alloc_type& al, InputIt first, InputIt last,
                                          std::true_type /* random access iterator */) {
    const std::size_t count = static_cast<std::size_t>(last - first);
    if (p_->ref_count == 1 && count <= p_->bucket_count) {
        remove_all_nodes(al);
        append_no_relocate(al, first, last);
    } else {
        reset(al, make(al, first, last));
    }
}

template<typename Ty, typename Alloc>
template<typename InputIt>
void object_t<Ty, Alloc>::assign_dispatch(alloc_type& al, InputIt first, InputIt last,
                                          std::false_type /* random access iterator */) {
    if (p_->ref_count == 1) {
        remove_all_nodes(al);
        append_one_by_one(al, first, last);
    } else {
        reset(al, make(al, first, last));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt>
void object_t<CharT, Alloc>::append_no_relocate(alloc_type& al, InputIt first, InputIt last) {
    for (; first != last; ++first) { append_node(al, *first); }
}

template<typename CharT, typename Alloc>
template<typename InputIt>
void object_t<CharT, Alloc>::append_one_by_one(alloc_type& al, InputIt first, InputIt last) {
    for (; first != last; ++first) {
        if (size() == p_->bucket_count) { rehash(al, 1); }
        append_node(al, *first);
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt>
void object_t<CharT, Alloc>::append_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::true_type /* random access iterator */) {
    reserve(al, static_cast<std::size_t>(last - first), reserve_mode::extra);
    append_no_relocate(al, first, last);
}

template<typename CharT, typename Alloc>
template<typename InputIt>
void object_t<CharT, Alloc>::append_dispatch(alloc_type& al, InputIt first, InputIt last,
                                             std::false_type /* random access iterator */) {
    reserve(al, 1, reserve_mode::extra);
    append_one_by_one(al, first, last);
}

//-----------------------------------------------------------------------------
// Universal value iterator

template<typename CharT, typename Alloc, bool Const>
class value_iterator_proxy {
 private:
    using node_traits = object_node_traits<CharT, Alloc>;

 public:
    using char_type = CharT;
    using key_type = std::basic_string_view<char_type>;
    using value_type = basic_value<CharT, Alloc>;

    explicit value_iterator_proxy(void* ptr, const void* begin) noexcept : ptr_(ptr), begin_(begin) {}
#if __cplusplus >= 201703L
    value_iterator_proxy(const value_iterator_proxy&) = delete;
#else   // __cplusplus >= 201703L
    value_iterator_proxy(const value_iterator_proxy& other) noexcept : ptr_(other.ptr_), begin_(other.begin_) {}
#endif  // __cplusplus >= 201703L
    value_iterator_proxy& operator=(const value_iterator_proxy&) = delete;

    bool is_object() const noexcept { return !begin_; }

    key_type key() const noexcept {
        if (is_object()) { return get_object_node().key(); }
        if (!index_string_len_) { create_index_string(); }
        return key_type(index_string_, index_string_len_);
    }

    const char_type* c_key() const noexcept { return key().data(); }

    std::conditional_t<Const, const value_type&, value_type&> value() const noexcept {
        return is_object() ? get_object_node().value() : *static_cast<value_type*>(ptr_);
    }

 private:
    void* ptr_ = nullptr;
    const void* begin_ = nullptr;

    mutable std::uint8_t index_string_len_ = 0;
    mutable char_type index_string_[21];

    object_node<CharT, Alloc>& get_object_node() const noexcept {
        return node_traits::get_value(static_cast<list_links_t*>(ptr_));
    }

    UXS_EXPORT void create_index_string() const noexcept;
};

template<typename CharT, typename Alloc, bool Const>
class value_iterator
    : public est::input_iterator_facade<value_iterator<CharT, Alloc, Const>, basic_value<CharT, Alloc>,
                                        std::bidirectional_iterator_tag, value_iterator_proxy<CharT, Alloc, Const>,
                                        value_iterator_proxy<CharT, Alloc, Const>&&> {
 private:
    using node_traits = object_node_traits<CharT, Alloc>;

    template<bool Const_>
    using object_iterator = est::list_iterator<typename object_t<CharT, Alloc>::iterator_traits, Const_>;

 public:
    using value_type = basic_value<CharT, Alloc>;

    value_iterator() noexcept = default;
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    explicit value_iterator(value_type* ptr, const value_type* begin, const value_type* end) noexcept
        : ptr_(ptr), begin_(begin), end_(end) {}
    template<bool Const_ = Const>
    value_iterator(const std::enable_if_t<Const_, value_iterator<CharT, Alloc, false>>& other) noexcept
        : ptr_(other.ptr_), begin_(other.begin_), end_(other.end_) {}
    template<bool Const_ = Const>
    value_iterator& operator=(const std::enable_if_t<Const_, value_iterator<CharT, Alloc, false>>& other) noexcept {
        ptr_ = other.ptr_;
        begin_ = other.begin_;
        end_ = other.end_;
        return *this;
    }
#else   // UXS_ITERATOR_DEBUG_LEVEL != 0
    explicit value_iterator(value_type* ptr, const value_type* begin, const value_type* /*end*/) noexcept
        : ptr_(ptr), begin_(begin) {}
    template<bool Const_ = Const>
    value_iterator(const std::enable_if_t<Const_, value_iterator<CharT, Alloc, false>>& other) noexcept
        : ptr_(other.ptr_), begin_(other.begin_) {}
    template<bool Const_ = Const>
    value_iterator& operator=(const std::enable_if_t<Const_, value_iterator<CharT, Alloc, false>>& other) noexcept {
        ptr_ = other.ptr_;
        begin_ = other.begin_;
        return *this;
    }
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0

    explicit value_iterator(list_links_t* node) noexcept : ptr_(node) {}
    value_iterator(const object_iterator<Const>& other) noexcept : ptr_(other.node()) {}
    template<bool Const_ = Const>
    value_iterator(const std::enable_if_t<Const_, object_iterator<false>>& other) noexcept : ptr_(other.node()) {}

    operator object_iterator<Const>() const noexcept {
        if (!is_object()) { report_inconsistent_iterator_type_error(); }
        return object_iterator<Const>(ptr_);
    }

    void increment() noexcept {
        assert(ptr_);
        uxs_iterator_assert(is_object() ? ptr_ != node_traits::get_head(node()) : begin_ <= ptr_ && ptr_ < end_);
        ptr_ = is_object() ? static_cast<void*>(node_traits::get_next(node())) : static_cast<void*>(ptr() + 1);
    }

    void decrement() noexcept {
        assert(ptr_);
        uxs_iterator_assert(is_object() ? ptr_ != node_traits::get_front(node_traits::get_head(node())) :
                                          begin_ < ptr_ && ptr_ <= end_);
        ptr_ = is_object() ? static_cast<void*>(node_traits::get_prev(node())) : static_cast<void*>(ptr() - 1);
    }

    template<bool ConstOther>
    bool is_equal_to(const value_iterator<CharT, Alloc, ConstOther>& other) const noexcept {
        assert(is_object() == other.is_object());
        assert(!is_object() || (!ptr_ && !other.ptr_) || (ptr_ && other.ptr_));
        uxs_iterator_assert(is_object() ?
                                !ptr_ || node_traits::get_head(node()) == node_traits::get_head(other.node()) :
                                begin_ == other.begin_ && end_ == other.end_);
        return ptr_ == other.ptr_;
    }

    value_iterator_proxy<CharT, Alloc, Const> dereference() const noexcept {
        assert(ptr_);
        uxs_iterator_assert(is_object() ? ptr_ != node_traits::get_head(node()) : begin_ <= ptr_ && ptr_ < end_);
        return value_iterator_proxy<CharT, Alloc, Const>(ptr_, begin_);
    }

    bool is_object() const noexcept { return !begin_; }
    list_links_t* node() const noexcept { return static_cast<list_links_t*>(ptr_); }
    value_type* ptr() const noexcept { return static_cast<value_type*>(ptr_); }
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    const value_type* debug_begin() const noexcept { return static_cast<const value_type*>(begin_); }
    const value_type* debug_end() const noexcept { return static_cast<const value_type*>(end_); }
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0

 private:
    template<typename CharT_, typename Alloc_, bool Const_>
    friend class value_iterator;

    void* ptr_ = nullptr;
    const void* begin_ = nullptr;
#if UXS_ITERATOR_DEBUG_LEVEL != 0
    const void* end_ = nullptr;
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0
};

template<std::size_t I, typename CharT, typename Alloc, bool Const, typename = std::enable_if_t<I == 0>>
auto get(const value_iterator_proxy<CharT, Alloc, Const>& v) noexcept -> decltype(v.key()) {
    return v.key();
}
template<std::size_t I, typename CharT, typename Alloc, bool Const, typename = std::enable_if_t<I == 1>>
auto get(const value_iterator_proxy<CharT, Alloc, Const>& v) noexcept -> decltype(v.value()) {
    return v.value();
}

}  // namespace detail

//-----------------------------------------------------------------------------
// uxs::basic_value<> implementation

struct null_tag_t {
    explicit constexpr null_tag_t(int) {}
};
struct scalar_tag_t {
    explicit constexpr scalar_tag_t(int) {}
};
struct string_tag_t {
    explicit constexpr string_tag_t(int) {}
};
struct array_tag_t {
    explicit constexpr array_tag_t(int) {}
};
struct object_tag_t {
    explicit constexpr object_tag_t(int) {}
};

constexpr null_tag_t null_tag{0};
constexpr scalar_tag_t scalar_tag{0};
constexpr string_tag_t string_tag{0};
constexpr array_tag_t array_tag{0};
constexpr object_tag_t object_tag{0};

namespace detail {

[[noreturn]] UXS_EXPORT void report_not_a_string_error();
[[noreturn]] UXS_EXPORT void report_not_an_array_error();
[[noreturn]] UXS_EXPORT void report_not_an_object_error();
[[noreturn]] UXS_EXPORT void report_bad_value_access_error();
[[noreturn]] UXS_EXPORT void report_value_index_out_of_range_error();
[[noreturn]] UXS_EXPORT void report_value_key_not_found_error();

template<typename CharT, typename Alloc, typename Ty, typename = void>
struct is_object_node_initializer : std::false_type {};
template<typename CharT, typename Alloc>
struct is_object_node_initializer<CharT, Alloc, object_node_handle<CharT, Alloc>> : std::true_type {};
template<typename CharT, typename Alloc, typename Ty>
struct is_object_node_initializer<
    CharT, Alloc, Ty,
    std::enable_if_t<
        std::is_convertible<typename std::tuple_element<0, Ty>::type, typename object_t<CharT, Alloc>::key_type>::value &&
        std::is_convertible<typename std::tuple_element<1, Ty>::type, basic_value<CharT, Alloc>>::value>>
    : std::true_type {};

template<typename CharT, typename Alloc, typename InputIt>
using is_object_compatible_iterator =
    is_object_node_initializer<CharT, Alloc, typename std::iterator_traits<InputIt>::value_type>;

template<typename CharT, typename Alloc, typename InputIt>
using select_construct_t =
    std::conditional_t<is_object_compatible_iterator<CharT, Alloc, InputIt>::value, object_tag_t, array_tag_t>;

template<typename Ty>
Ty move_optional_value(est::optional<Ty>&& opt) {
    return std::move(*opt);
}

template<typename Ty>
const Ty* move_optional_value(const Ty* opt) {
    return opt;
}

template<typename Iter>
class object_range {
 public:
    using iterator = Iter;
    using size_type = std::size_t;

    template<typename CharT, typename Alloc>
    explicit object_range(const object_t<CharT, Alloc>& obj) noexcept
        : first_(obj.cbegin()), last_(obj.cend()), size_(obj.size()) {}

    bool empty() const noexcept { return size_ == 0; }
    size_type size() const noexcept { return size_; }
    Iter begin() const noexcept { return first_; }
    Iter end() const noexcept { return last_; }
    std::reverse_iterator<Iter> rbegin() const noexcept { return std::make_reverse_iterator(last_); }
    std::reverse_iterator<Iter> rend() const noexcept { return std::make_reverse_iterator(first_); }

 private:
    Iter first_;
    Iter last_;
    size_type size_;
};

}  // namespace detail

template<typename CharT, typename Alloc = std::allocator<CharT>>
class basic_value : protected std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t> {
    static_assert(std::is_same<std::remove_cv_t<CharT>, CharT>::value,
                  "uxs::basic_value<> must have a non-const, non-volatile character type");
    static_assert(est::is_character<CharT>::value, "uxs::basic_value<> defined for character types");

 private:
    using char_array_t = detail::flexarray_t<CharT, Alloc>;
    using value_array_t = detail::flexarray_t<basic_value, Alloc>;
    using object_t = detail::object_t<CharT, Alloc>;
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::uintptr_t>;

 public:
    using char_type = CharT;
    using allocator_type = Alloc;
    using key_type = std::basic_string_view<char_type>;
    using mapped_type = basic_value<CharT, Alloc>;
    using value_type = basic_value<CharT, Alloc>;
    using node_handle = typename object_t::node_handle;
    using node_chain = typename object_t::node_chain;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using iterator = detail::value_iterator<CharT, Alloc, false>;
    using const_iterator = detail::value_iterator<CharT, Alloc, true>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;
    using object_iterator = typename object_t::iterator;
    using const_object_iterator = typename object_t::const_iterator;
    using array_range = est::span<value_type>;
    using const_array_range = est::span<const value_type>;
    using object_range = detail::object_range<object_iterator>;
    using const_object_range = detail::object_range<const_object_iterator>;

    basic_value() noexcept(std::is_nothrow_default_constructible<Alloc>::value) : alloc_type(), type_(dtype::null) {
        value_.null = nullptr;
    }
    basic_value(null_tag_t) noexcept(std::is_nothrow_default_constructible<Alloc>::value) : basic_value() {}
    basic_value(string_tag_t) noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : alloc_type(), type_(dtype::string) {
        value_.str = char_array_t::make();
    }
    basic_value(array_tag_t) noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : alloc_type(), type_(dtype::array) {
        value_.arr = value_array_t::make();
    }

    explicit basic_value(const Alloc& al) noexcept : alloc_type(al), type_(dtype::null) { value_.null = nullptr; }
    basic_value(null_tag_t, const Alloc& al) noexcept : basic_value(al) {}
    basic_value(string_tag_t, const Alloc& al) noexcept : alloc_type(al), type_(dtype::string) {
        value_.str = char_array_t::make();
    }
    basic_value(array_tag_t, const Alloc& al) noexcept : alloc_type(al), type_(dtype::array) {
        value_.arr = value_array_t::make();
    }

    template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy, CharT>::value>>
    basic_value(const StrLikeTy& s, const Alloc& al = Alloc()) : basic_value(al) {
        init(char_array_t::make(*this, to_normal_string_view(s)));
    }

    basic_value(object_tag_t, const Alloc& al = Alloc()) : basic_value(al) { init(object_t::make(*this)); }

    explicit basic_value(dtype type, const Alloc& al = Alloc());

    template<typename FillFn>
    basic_value(string_tag_t, size_type max_length, FillFn&& fn, const Alloc& al = Alloc()) : basic_value(al) {
        init(char_array_t::make(*this, detail::count_for_overwrite_t{max_length}, std::forward<FillFn>(fn)));
    }

    basic_value(array_tag_t, size_type count, const Alloc& al = Alloc()) : basic_value(al) {
        init(value_array_t::make(*this, count));
    }

    basic_value(array_tag_t, size_type count, const value_type& v, const Alloc& al = Alloc()) : basic_value(al) {
        init(value_array_t::make(*this, count, v));
    }

    UXS_EXPORT basic_value(std::initializer_list<value_type> init_list, const Alloc& al = Alloc());
    UXS_EXPORT basic_value(array_tag_t, std::initializer_list<value_type> init_list, const Alloc& al = Alloc());
    UXS_EXPORT basic_value(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list,
                           const Alloc& al = Alloc());

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    basic_value(InputIt first, InputIt last, const Alloc& al = Alloc())
        : basic_value(detail::select_construct_t<CharT, Alloc, InputIt>(0), first, last, al) {}
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    basic_value(array_tag_t, InputIt first, InputIt last, const Alloc& al = Alloc()) : basic_value(al) {
        init(value_array_t::make(*this, first, last));
    }
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    basic_value(object_tag_t, InputIt first, InputIt last, const Alloc& al = Alloc()) : basic_value(al) {
        init(object_t::make(*this, first, last));
    }

    ~basic_value() { unref(); }

    basic_value(const basic_value& other) noexcept
        : alloc_type(static_cast<const alloc_type&>(other)), type_(other.type_), value_(other.value_) {
        ref();
    }

    basic_value(basic_value&& other) noexcept
        : alloc_type(std::move(static_cast<alloc_type&>(other))), type_(other.type_), value_(other.value_) {
        other.type_ = dtype::null;
        other.value_.null = nullptr;
    }

    basic_value& operator=(const basic_value& other) noexcept {
        if (&other == this) { return *this; }
        unref();
        alloc_type::operator=(static_cast<const alloc_type&>(other));
        type_ = other.type_;
        value_ = other.value_;
        ref();
        return *this;
    }

    basic_value& operator=(basic_value&& other) noexcept {
        if (&other == this) { return *this; }
        unref();
        alloc_type::operator=(std::move(static_cast<alloc_type&>(other)));
        type_ = other.type_;
        value_ = other.value_;
        other.type_ = dtype::null;
        other.value_.null = nullptr;
        return *this;
    }

    void swap(basic_value& other) noexcept {
        if (&other == this) { return; }
        std::swap(static_cast<alloc_type&>(*this), static_cast<alloc_type&>(other));
        std::swap(type_, other.type_);
        std::swap(value_, other.value_);
    }

    basic_value& operator=(null_tag_t) noexcept {
        unref();
        type_ = dtype::null;
        value_.null = nullptr;
        return *this;
    }

    template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy, CharT>::value>>
    basic_value& operator=(const StrLikeTy& s) {
        return assign(string_tag, s);
    }

    basic_value& operator=(std::initializer_list<value_type> init_list) {
        assign(init_list);
        return *this;
    }

#define UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(ty, id, field) \
    basic_value(ty v) noexcept(std::is_nothrow_default_constructible<Alloc>::value) : alloc_type(), type_(id) { \
        value_.field = static_cast<decltype(value_.field)>(v); \
    } \
    basic_value(ty v, const Alloc& al) noexcept : alloc_type(al), type_(id) { \
        value_.field = static_cast<decltype(value_.field)>(v); \
    } \
    basic_value& operator=(ty v) noexcept { \
        unref(); \
        type_ = id; \
        value_.field = static_cast<decltype(value_.field)>(v); \
        return *this; \
    } \
    static_assert(true, "")
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(bool, dtype::boolean, b);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(signed, dtype::integer, i);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(unsigned, dtype::unsigned_integer, u);
#if ULONG_MAX > 0xffffffff
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(signed long, dtype::long_integer, i64);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(unsigned long, dtype::unsigned_long_integer, u64);
#else   // ULONG_MAX > 0xffffffff
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(signed long, dtype::integer, i);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(unsigned long, dtype::unsigned_integer, u);
#endif  // ULONG_MAX > 0xffffffff
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(signed long long, dtype::long_integer, i64);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(unsigned long long, dtype::unsigned_long_integer, u64);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(float, dtype::double_precision, dbl);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(double, dtype::double_precision, dbl);
    UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT(long double, dtype::double_precision, dbl);
#undef UXS_DB_VALUE_IMPLEMENT_SCALAR_INIT

    // --------------------------

    template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy, CharT>::value>>
    basic_value& assign(string_tag_t, const StrLikeTy& s);

    template<typename FillFn>
    basic_value& assign(string_tag_t, size_type max_length, FillFn&& fn);

    template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy, CharT>::value>>
    basic_value& append(string_tag_t, const StrLikeTy& s);

    template<typename FillFn>
    basic_value& append(string_tag_t, size_type max_length, FillFn&& fn);

    template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy, CharT>::value>>
    basic_value& insert(string_tag_t, size_type pos, const StrLikeTy& s);

    void assign(array_tag_t, size_type count, value_type v);
    UXS_EXPORT void assign(std::initializer_list<value_type> init_list);
    UXS_EXPORT void assign(array_tag_t, std::initializer_list<value_type> init_list);
    UXS_EXPORT void assign(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list);

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void assign(InputIt first, InputIt last) {
        assign(detail::select_construct_t<CharT, Alloc, InputIt>(0), first, last);
    }
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void assign(array_tag_t, InputIt first, InputIt last);
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void assign(object_tag_t, InputIt first, InputIt last);

    void append(array_tag_t, size_type count, value_type v);
    UXS_EXPORT void append(std::initializer_list<value_type> init_list);
    UXS_EXPORT void append(array_tag_t, std::initializer_list<value_type> init_list);
    UXS_EXPORT void append(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list);

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void append(InputIt first, InputIt last) {
        append(detail::select_construct_t<CharT, Alloc, InputIt>(0), first, last);
    }
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void append(array_tag_t, InputIt first, InputIt last);
    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void append(object_tag_t, InputIt first, InputIt last);

    void insert(size_type pos, size_type count, value_type v);
    UXS_EXPORT void insert(size_type pos, std::initializer_list<value_type> init_list);

    template<typename InputIt, typename = std::enable_if_t<est::is_input_iterator<InputIt>::value>>
    void insert(size_type pos, InputIt first, InputIt last);

    // --------------------------

    void clear() {
        switch (type_) {
            case dtype::string: value_.str.clear(*this); break;
            case dtype::array: value_.arr.clear(*this); break;
            case dtype::object: value_.obj.clear(*this); break;
            default: break;
        }
    }

    void detach() {
        switch (type_) {
            case dtype::string: value_.str.detach(*this); break;
            case dtype::array: value_.arr.detach(*this); break;
            case dtype::object: value_.obj.detach(*this); break;
            default: break;
        }
    }

    void reserve(string_tag_t, size_type count);
    void reserve(array_tag_t, size_type count);
    void reserve(object_tag_t, size_type count);

    void resize(size_type count);
    void resize(size_type count, value_type v);

    // --------------------------

    UXS_EXPORT bool is_equal_to(const basic_value& other) const noexcept;

    friend bool operator==(const basic_value& lhs, const basic_value& rhs) noexcept { return lhs.is_equal_to(rhs); }
    friend bool operator!=(const basic_value& lhs, const basic_value& rhs) noexcept { return !(lhs == rhs); }

    dtype type() const noexcept { return type_; }
    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }

    template<typename Ty>
    Ty as() const;

    template<typename Ty>
    est::optional<Ty> get() const;

    template<typename Ty, typename U>
    Ty value_or(U&& default_value) const {
        auto result = get<Ty>();
        return result ? detail::move_optional_value(std::move(result)) : Ty(std::forward<U>(default_value));
    }

    template<typename Ty, typename U>
    Ty value_or(size_type pos, U&& default_value) const {
        const auto range = as_array();
        if (pos < range.size()) {
            auto result = range[pos].template get<Ty>();
            if (result) { return detail::move_optional_value(std::move(result)); }
        }
        return Ty(std::forward<U>(default_value));
    }

    template<typename Ty, typename U>
    Ty value_or(key_type key, U&& default_value) const {
        const auto it = try_find(key);
        if (it) {
            auto result = (**it).value().template get<Ty>();
            if (result) { return detail::move_optional_value(std::move(result)); }
        }
        return Ty(std::forward<U>(default_value));
    }

    template<typename Ty>
    Ty value() const {
        return value_or<Ty>(Ty());
    }

    template<typename Ty>
    Ty value(size_type pos) const {
        return value_or<Ty>(pos, Ty());
    }

    template<typename Ty>
    Ty value(key_type key) const {
        return value_or<Ty>(key, Ty());
    }

    value_type value(size_type pos) const {
        const auto range = as_array();
        return pos < range.size() ? range[pos] : detail::default_value<value_type>{}(*this);
    }

    value_type value(key_type key) const {
        const auto it = try_find(key);
        return it ? (**it).value() : detail::default_value<value_type>{}(*this);
    }

    bool is_null() const noexcept { return type_ == dtype::null; }
    bool is_bool() const noexcept { return type_ == dtype::boolean; }
    UXS_EXPORT bool is_int() const noexcept;
    UXS_EXPORT bool is_uint() const noexcept;
    UXS_EXPORT bool is_int64() const noexcept;
    UXS_EXPORT bool is_uint64() const noexcept;
    UXS_EXPORT bool is_integral() const noexcept;
    bool is_double() const noexcept { return is_numeric(); }
    bool is_numeric() const noexcept { return type_ >= dtype::integer && type_ <= dtype::double_precision; }
    bool is_string() const noexcept { return type_ == dtype::string; }
    bool is_array() const noexcept { return type_ == dtype::array; }
    bool is_object() const noexcept { return type_ == dtype::object; }

    bool as_bool() const;
    std::int32_t as_int() const;
    std::uint32_t as_uint() const;
    std::int64_t as_int64() const;
    std::uint64_t as_uint64() const;
    double as_double() const;
    std::basic_string<char_type> as_string() const;

    std::basic_string_view<char_type> as_string_view() const {
        if (type_ != dtype::string) { detail::report_bad_value_access_error(); }
        return value_.str.cview();
    }

    const char_type* as_c_string() const {
        if (type_ != dtype::string) { detail::report_bad_value_access_error(); }
        return value_.str.c_str();
    }

    UXS_EXPORT est::optional<bool> get_bool() const;
    UXS_EXPORT est::optional<std::int32_t> get_int() const;
    UXS_EXPORT est::optional<std::uint32_t> get_uint() const;
    UXS_EXPORT est::optional<std::int64_t> get_int64() const;
    UXS_EXPORT est::optional<std::uint64_t> get_uint64() const;
    UXS_EXPORT est::optional<double> get_double() const;
    UXS_EXPORT est::optional<std::basic_string<char_type>> get_string() const;
    est::optional<std::basic_string_view<char_type>> get_string_view() const {
        return type_ == dtype::string ? est::make_optional(value_.str.cview()) : est::nullopt;
    }
    const char_type* get_c_string() const { return type_ == dtype::string ? value_.str.c_str() : nullptr; }

    // --------------------------

    bool empty() const noexcept { return size() == 0; }

    size_type size() const noexcept {
        switch (type_) {
            case dtype::null: return 0;
            case dtype::array: return value_.arr.size();
            case dtype::object: return value_.obj.size();
            default: return 1;
        }
    }

    const_iterator begin() const noexcept {
        if (type_ == dtype::object) { return const_iterator(value_.obj.cbegin()); }
        const auto range = as_array();
        return const_iterator(const_cast<value_type*>(range.data()), range.data(), range.data() + range.size());
    }

    iterator begin() {
        if (type_ == dtype::object) {
            value_.obj.detach(*this);
            return iterator(value_.obj.cbegin());
        }
        const auto range = as_array();
        return iterator(range.data(), range.data(), range.data() + range.size());
    }

    const_iterator end() const noexcept {
        if (type_ == dtype::object) { return const_iterator(value_.obj.cend()); }
        const auto range = as_array();
        return const_iterator(const_cast<value_type*>(range.data()) + range.size(), range.data(),
                              range.data() + range.size());
    }

    iterator end() {
        if (type_ == dtype::object) {
            value_.obj.detach(*this);
            return iterator(value_.obj.cend());
        }
        const auto range = as_array();
        return iterator(range.data() + range.size(), range.data(), range.data() + range.size());
    }

    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator cend() const noexcept { return end(); }

    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    reverse_iterator rbegin() { return reverse_iterator(end()); }
    const_reverse_iterator crbegin() const noexcept { return rbegin(); }

    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }
    reverse_iterator rend() { return reverse_iterator(begin()); }
    const_reverse_iterator crend() const noexcept { return rend(); }

    const_array_range as_array() const noexcept {
        if (type_ != dtype::array) { return type_ != dtype::null ? est::as_span(this, 1) : const_array_range(); }
        return value_.arr.cview();
    }

    array_range as_array() {
        if (type_ != dtype::array) { return type_ != dtype::null ? est::as_span(this, 1) : array_range(); }
        return value_.arr.view(*this);
    }

    const_object_range as_object() const {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        return const_object_range(value_.obj);
    }

    object_range as_object() {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        value_.obj.detach(*this);
        return object_range(value_.obj);
    }

    const value_type& operator[](size_type pos) const noexcept { return as_array()[pos]; }
    value_type& operator[](size_type pos) { return as_array()[pos]; }

    const_array_range as_const_array() const noexcept { return as_array(); }
    const_object_range as_const_object() const { return as_object(); }

    est::optional<const_object_iterator> try_find(key_type key) const noexcept {
        if (type_ != dtype::object) { return est::nullopt; }
        auto* node = value_.obj.cfind(key);
        if (node == value_.obj.cend()) { return est::nullopt; }
        return const_object_iterator(node);
    }

    est::optional<object_iterator> try_find(key_type key) {
        if (type_ != dtype::object) { return est::nullopt; }
        value_.obj.detach(*this);
        auto* node = value_.obj.cfind(key);
        if (node == value_.obj.cend()) { return est::nullopt; }
        return object_iterator(node);
    }

    const_iterator find(key_type key) const noexcept {
        const auto it = try_find(key);
        return it ? const_iterator(*it) : end();
    }

    iterator find(key_type key) {
        const auto it = try_find(key);
        return it ? iterator(*it) : end();
    }

    est::optional<const_object_iterator> try_cfind(key_type key) const noexcept { return try_find(key); }
    const_iterator cfind(key_type key) const noexcept { return find(key); }

    bool contains(key_type key) const noexcept { return !!try_find(key); }
    size_type count(key_type key) const noexcept { return type_ == dtype::object ? value_.obj.count(key) : 0; }

    const value_type& at(size_type pos) const {
        const auto range = as_array();
        if (pos >= range.size()) { detail::report_value_index_out_of_range_error(); }
        return range[pos];
    }

    value_type& at(size_type pos) {
        const auto range = as_array();
        if (pos >= range.size()) { detail::report_value_index_out_of_range_error(); }
        return range[pos];
    }

    const value_type& at(key_type key) const {
        const auto it = try_find(key);
        if (!it) { detail::report_value_key_not_found_error(); }
        return (**it).value();
    }

    value_type& at(key_type key) {
        const auto it = try_find(key);
        if (!it) { detail::report_value_key_not_found_error(); }
        return (**it).value();
    }

    value_type& operator[](key_type key) {
        return (*append_unique(key, detail::default_value<value_type>{}(*this)).position).value();
    }

    template<typename Func>
    auto visit(Func&& fn) -> decltype(fn(null_tag, *this));

    template<typename Func>
    auto visit(Func&& fn) const -> decltype(fn(null_tag, *this));

    // --------------------------

    value_type& push_back(value_type v) {
        if (type_ != dtype::array) { init_as_array(); }
        return value_.arr.push_back(*this, std::move(v));
    }

    void pop_back() {
        if (type_ != dtype::array) { detail::report_not_an_array_error(); }
        value_.arr.pop_back(*this);
    }

    value_type& insert(size_type pos, value_type v) {
        if (type_ != dtype::array) { init_as_array(); }
        return value_.arr.insert_item(*this, pos, std::move(v));
    }

    object_iterator append_new(key_type key, value_type v) {
        if (type_ != dtype::object) { init_as_object(); }
        return object_iterator(value_.obj.append_new(*this, key, std::move(v)));
    }

    template<typename FillFn>
    object_iterator append_new(size_type max_key_length, FillFn&& fill_key_fn, value_type v) {
        if (type_ != dtype::object) { init_as_object(); }
        return object_iterator(
            value_.obj.append_new(*this, max_key_length, std::forward<FillFn>(fill_key_fn), std::move(v)));
    }

    object_iterator append_new(node_handle&& h) {
        if (type_ != dtype::object) { init_as_object(); }
        return object_iterator(value_.obj.append_new(*this, std::move(h)));
    }

    detail::append_return_type<value_type, object_iterator> append_unique(key_type key, value_type v) {
        if (type_ != dtype::object) { init_as_object(); }
        auto result = value_.obj.append_unique(*this, key, std::move(v));
        return {object_iterator(result.position), result.appended, std::move(result.value)};
    }

    detail::append_return_type<node_handle, object_iterator> append_unique(node_handle&& h) {
        if (type_ != dtype::object) { init_as_object(); }
        auto result = value_.obj.append_unique(*this, std::move(h));
        return {object_iterator(result.position), result.appended, std::move(result.value)};
    }

    // --------------------------

    void erase(size_type pos, size_type count = 1) {
        if (type_ != dtype::array) { detail::report_not_an_array_error(); }
        value_.arr.erase(*this, pos, count);
    }

    iterator erase(const_iterator pos);
    iterator erase(const_iterator first, const_iterator last);
    size_type erase(key_type key) {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        return value_.obj.erase(*this, key);
    }

    detail::extract_return_type<node_handle, object_iterator> extract(const_object_iterator pos) {
        uxs_iterator_assert(check_iterator(pos));
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        auto result = value_.obj.extract(*this, pos.node());
        return {std::move(result.node), object_iterator(result.next)};
    }

    object_iterator extract(const_object_iterator first, const_object_iterator last, node_chain& chain) {
        uxs_iterator_assert(check_iterator(first) && check_iterator(last));
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        return object_iterator(value_.obj.extract(*this, first.node(), last.node(), chain));
    }

    void extract(key_type key, node_chain& chain) {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        value_.obj.extract(*this, key, chain);
    }

    void extract_all(node_chain& chain) {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        value_.obj.extract_all(*this, chain);
    }

    // --------------------------

    template<typename... Args>
    static node_handle make_node(const Alloc& al, Args&&... args) {
        return node_handle(al, std::forward<Args>(args)...);
    }

    static node_chain make_node_chain(const Alloc& al) { return node_chain(al); }

 private:
    friend class detail::object_t<CharT, Alloc>;

    dtype type_;

    union {
        bool b;
        std::int32_t i;
        std::uint32_t u;
        std::int64_t i64;
        std::uint64_t u64;
        double dbl;
        char_array_t str;
        value_array_t arr;
        object_t obj;
        std::nullptr_t null;
    } value_;

    void ref() noexcept {
        switch (type_) {
            case dtype::string: value_.str.ref(); break;
            case dtype::array: value_.arr.ref(); break;
            case dtype::object: value_.obj.ref(); break;
            default: break;
        }
    }

    void unref() noexcept {
        switch (type_) {
            case dtype::string: value_.str.unref(*this); break;
            case dtype::array: value_.arr.unref(*this); break;
            case dtype::object: value_.obj.unref(*this); break;
            default: break;
        }
    }

    void init(char_array_t str) {
        type_ = dtype::string;
        value_.str = str;
    }

    void reset(char_array_t str) {
        unref();
        type_ = dtype::string;
        value_.str = str;
    }

    void init(value_array_t arr) {
        type_ = dtype::array;
        value_.arr = arr;
    }

    void reset(value_array_t arr) {
        unref();
        type_ = dtype::array;
        value_.arr = arr;
    }

    void init(object_t obj) {
        type_ = dtype::object;
        value_.obj = obj;
    }

    void reset(object_t obj) {
        unref();
        type_ = dtype::object;
        value_.obj = obj;
    }

    void init_as_array() {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make());
    }

    void init_as_object() {
        if (type_ != dtype::null) { detail::report_not_an_object_error(); }
        init(object_t::make(*this));
    }

#if UXS_ITERATOR_DEBUG_LEVEL != 0
    bool check_iterator(const_iterator it) const {
        return it.is_object() ? object_t::node_traits::get_head(it.node()) == value_.obj.cend() :
                                it.debug_begin() == value_.arr.cbegin() && it.debug_end() == value_.arr.cend();
    }
    bool check_iterator(const_object_iterator it) const {
        return object_t::node_traits::get_head(it.node()) == value_.obj.cend();
    }
#endif  // UXS_ITERATOR_DEBUG_LEVEL != 0
};

// --------------------------

template<typename CharT, typename Alloc>
basic_value<CharT, Alloc>::basic_value(dtype type, const Alloc& al) : basic_value(al) {
    switch (type) {
        case dtype::null: {
            type_ = dtype::null;
            value_.null = nullptr;
        } break;
        case dtype::boolean: {
            type_ = dtype::boolean;
            value_.b = false;
        } break;
        case dtype::integer: {
            type_ = dtype::integer;
            value_.i = 0;
        } break;
        case dtype::unsigned_integer: {
            type_ = dtype::unsigned_integer;
            value_.u = 0;
        } break;
        case dtype::long_integer: {
            type_ = dtype::long_integer;
            value_.i64 = 0;
        } break;
        case dtype::unsigned_long_integer: {
            type_ = dtype::unsigned_long_integer;
            value_.u64 = 0;
        } break;
        case dtype::double_precision: {
            type_ = dtype::double_precision;
            value_.dbl = 0;
        } break;
        case dtype::string: init(char_array_t::make()); break;
        case dtype::array: init(value_array_t::make()); break;
        case dtype::object: init(object_t::make(*this)); break;
        default: UXS_UNREACHABLE_CODE;
    }
}

template<typename CharT, typename Alloc>
template<typename Func>
auto basic_value<CharT, Alloc>::visit(Func&& fn) -> decltype(fn(null_tag, *this)) {
    switch (type_) {
        case dtype::null: return fn(null_tag, *this);
        case dtype::boolean: return fn(scalar_tag, value_.b);
        case dtype::integer: return fn(scalar_tag, value_.i);
        case dtype::unsigned_integer: return fn(scalar_tag, value_.u);
        case dtype::long_integer: return fn(scalar_tag, value_.i64);
        case dtype::unsigned_long_integer: return fn(scalar_tag, value_.u64);
        case dtype::double_precision: return fn(scalar_tag, value_.dbl);
        case dtype::string: return fn(string_tag, *this);
        case dtype::array: return fn(array_tag, *this);
        case dtype::object: return fn(object_tag, *this);
        default: UXS_UNREACHABLE_CODE;
    }
}

template<typename CharT, typename Alloc>
template<typename Func>
auto basic_value<CharT, Alloc>::visit(Func&& fn) const -> decltype(fn(null_tag, *this)) {
    switch (type_) {
        case dtype::null: return fn(null_tag, *this);
        case dtype::boolean: return fn(scalar_tag, value_.b);
        case dtype::integer: return fn(scalar_tag, value_.i);
        case dtype::unsigned_integer: return fn(scalar_tag, value_.u);
        case dtype::long_integer: return fn(scalar_tag, value_.i64);
        case dtype::unsigned_long_integer: return fn(scalar_tag, value_.u64);
        case dtype::double_precision: return fn(scalar_tag, value_.dbl);
        case dtype::string: return fn(string_tag, *this);
        case dtype::array: return fn(array_tag, *this);
        case dtype::object: return fn(object_tag, *this);
        default: UXS_UNREACHABLE_CODE;
    }
}

// --------------------------

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::reserve(string_tag_t, size_type count) {
    if (type_ == dtype::string) {
        value_.str.reserve(*this, count, detail::reserve_mode::absolute);
    } else {
        if (type_ != dtype::null) { detail::report_not_a_string_error(); }
        init(char_array_t::make(*this, detail::capacity_t{count}));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::reserve(array_tag_t, size_type count) {
    if (type_ == dtype::array) {
        value_.arr.reserve(*this, count, detail::reserve_mode::absolute);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, detail::capacity_t{count}));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::reserve(object_tag_t, size_type count) {
    if (type_ == dtype::object) {
        value_.obj.reserve(*this, count, detail::reserve_mode::absolute);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_object_error(); }
        init(object_t::make(*this, detail::capacity_t{count}));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::resize(size_type count) {
    if (type_ == dtype::array) {
        value_.arr.resize(*this, count);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, count));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::resize(size_type count, value_type v) {
    if (type_ == dtype::array) {
        value_.arr.resize(*this, count, v);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, count, v));
    }
}

// --------------------------

template<typename CharT, typename Alloc>
template<typename StrLikeTy, typename>
auto basic_value<CharT, Alloc>::assign(string_tag_t, const StrLikeTy& s) -> basic_value& {
    if (type_ == dtype::string) {
        value_.str.assign(*this, to_normal_string_view(s));
    } else {
        reset(char_array_t::make(*this, to_normal_string_view(s)));
    }
    return *this;
}

template<typename CharT, typename Alloc>
template<typename FillFn>
auto basic_value<CharT, Alloc>::assign(string_tag_t, size_type max_length, FillFn&& fn) -> basic_value& {
    if (type_ == dtype::string) {
        value_.str.assign(*this, detail::count_for_overwrite_t{max_length}, std::forward<FillFn>(fn));
    } else {
        reset(char_array_t::make(*this, detail::count_for_overwrite_t{max_length}, std::forward<FillFn>(fn)));
    }
    return *this;
}

template<typename CharT, typename Alloc>
template<typename StrLikeTy, typename>
auto basic_value<CharT, Alloc>::append(string_tag_t, const StrLikeTy& s) -> basic_value& {
    if (type_ == dtype::string) {
        value_.str.append(*this, to_normal_string_view(s));
    } else {
        if (type_ != dtype::null) { detail::report_not_a_string_error(); }
        init(char_array_t::make(*this, to_normal_string_view(s)));
    }
    return *this;
}

template<typename CharT, typename Alloc>
template<typename FillFn>
auto basic_value<CharT, Alloc>::append(string_tag_t, size_type max_length, FillFn&& fn) -> basic_value& {
    if (type_ == dtype::string) {
        value_.str.append(*this, detail::count_for_overwrite_t{max_length}, std::forward<FillFn>(fn));
    } else {
        if (type_ != dtype::null) { detail::report_not_a_string_error(); }
        init(char_array_t::make(*this, detail::count_for_overwrite_t{max_length}, std::forward<FillFn>(fn)));
    }
    return *this;
}

template<typename CharT, typename Alloc>
template<typename StrLikeTy, typename>
auto basic_value<CharT, Alloc>::insert(string_tag_t, size_type pos, const StrLikeTy& s) -> basic_value& {
    if (type_ == dtype::string) {
        value_.str.insert(*this, pos, to_normal_string_view(s));
    } else {
        if (type_ != dtype::null) { detail::report_not_a_string_error(); }
        init(char_array_t::make(*this, to_normal_string_view(s)));
    }
    return *this;
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::assign(array_tag_t, size_type count, value_type v) {
    if (type_ == dtype::array) {
        value_.arr.assign(*this, count, v);
    } else {
        reset(value_array_t::make(*this, count, v));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt, typename>
void basic_value<CharT, Alloc>::assign(array_tag_t, InputIt first, InputIt last) {
    if (type_ == dtype::array) {
        value_.arr.assign(*this, first, last);
    } else {
        reset(value_array_t::make(*this, first, last));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt, typename>
void basic_value<CharT, Alloc>::assign(object_tag_t, InputIt first, InputIt last) {
    if (type_ == dtype::object) {
        value_.obj.assign(*this, first, last);
    } else {
        reset(object_t::make(*this, first, last));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::append(array_tag_t, size_type count, value_type v) {
    if (type_ == dtype::array) {
        value_.arr.append(*this, count, v);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, count, v));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt, typename>
void basic_value<CharT, Alloc>::append(array_tag_t, InputIt first, InputIt last) {
    if (type_ == dtype::array) {
        value_.arr.append(*this, first, last);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, first, last));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt, typename>
void basic_value<CharT, Alloc>::append(object_tag_t, InputIt first, InputIt last) {
    if (type_ == dtype::object) {
        value_.obj.append(*this, first, last);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_object_error(); }
        init(object_t::make(*this, first, last));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::insert(size_type pos, size_type count, value_type v) {
    if (type_ == dtype::array) {
        value_.arr.insert(*this, pos, count, v);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, count, v));
    }
}

template<typename CharT, typename Alloc>
template<typename InputIt, typename>
void basic_value<CharT, Alloc>::insert(size_type pos, InputIt first, InputIt last) {
    if (type_ == dtype::array) {
        value_.arr.insert(*this, pos, first, last);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_array_error(); }
        init(value_array_t::make(*this, first, last));
    }
}

// --------------------------

template<typename CharT, typename Alloc>
auto basic_value<CharT, Alloc>::erase(const_iterator pos) -> iterator {
    uxs_iterator_assert(check_iterator(pos));
    if (pos.is_object()) {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        return iterator(value_.obj.erase(*this, pos.node(), pos.node()->next));
    }
    if (type_ != dtype::array) { detail::report_not_an_array_error(); }
    assert(value_.arr.cbegin() <= pos.ptr() && pos.ptr() < value_.arr.cend());
    value_type* p_pos = value_.arr.erase(*this, static_cast<size_type>(pos.ptr() - value_.arr.cbegin()), 1);
    return iterator(p_pos, value_.arr.cbegin(), value_.arr.cend());
}

template<typename CharT, typename Alloc>
auto basic_value<CharT, Alloc>::erase(const_iterator first, const_iterator last) -> iterator {
    uxs_iterator_assert(check_iterator(first) && check_iterator(last));
    if (first.is_object() != last.is_object()) { report_inconsistent_iterator_type_error(); }
    if (first.is_object()) {
        if (type_ != dtype::object) { detail::report_not_an_object_error(); }
        return iterator(value_.obj.erase(*this, first.node(), last.node()));
    }
    if (type_ != dtype::array) { detail::report_not_an_array_error(); }
    assert(value_.arr.cbegin() <= first.ptr() && first.ptr() <= last.ptr() && last.ptr() <= value_.arr.cend());
    value_type* p_pos = value_.arr.erase(*this, static_cast<size_type>(first.ptr() - value_.arr.cbegin()),
                                         static_cast<size_type>(last.ptr() - first.ptr()));
    return iterator(p_pos, value_.arr.cbegin(), value_.arr.cend());
}

// --------------------------

#define UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(ty, func) \
    template<typename CharT, typename Alloc> \
    ty basic_value<CharT, Alloc>::as##func() const { \
        const auto result = get##func(); \
        if (!result) { detail::report_bad_value_access_error(); } \
        return *result; \
    } \
    static_assert(true, "")
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(bool, _bool);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(std::int32_t, _int);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(std::uint32_t, _uint);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(std::int64_t, _int64);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(std::uint64_t, _uint64);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(double, _double);
UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC(std::basic_string<CharT>, _string);
#undef UXS_DB_VALUE_IMPLEMENT_SCALAR_AS_FUNC

namespace detail {

template<typename CharT, typename Alloc, typename Ty>
struct value_getters;

template<typename Ty, typename TyOther, typename = std::enable_if_t<!std::is_same<Ty, TyOther>::value>>
est::optional<Ty> cast_optional(const est::optional<TyOther>& opt) {
    return opt ? est::make_optional(static_cast<Ty>(*opt)) : est::nullopt;
}

template<typename Ty>
est::optional<Ty> cast_optional(est::optional<Ty>&& opt) {
    return std::move(opt);
}

template<typename Ty>
const Ty* cast_optional(const Ty* opt) {
    return opt;
}

#define UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(ty, func) \
    template<typename CharT, typename Alloc> \
    struct value_getters<CharT, Alloc, ty> { \
        static ty as(const basic_value<CharT, Alloc>& v) { return static_cast<ty>(v.as##func()); } \
        static auto get(const basic_value<CharT, Alloc>& v) \
            -> decltype(detail::cast_optional<ty>(std::move(v.get##func()))) { \
            return detail::cast_optional<ty>(std::move(v.get##func())); \
        } \
    }
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(bool, _bool);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(signed, _int);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(unsigned, _uint);
#if ULONG_MAX > 0xffffffff
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(signed long, _int64);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(unsigned long, _uint64);
#else   // ULONG_MAX > 0xffffffff
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(signed long, _int);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(unsigned long, _uint);
#endif  // ULONG_MAX > 0xffffffff
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(signed long long, _int64);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(unsigned long long, _uint64);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(float, _double);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(double, _double);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(long double, _double);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(std::basic_string<CharT>, _string);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(std::basic_string_view<CharT>, _string_view);
UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS(const CharT*, _c_string);
#undef UXS_DB_VALUE_IMPLEMENT_SCALAR_GETTERS

}  // namespace detail

template<typename CharT, typename Alloc>
template<typename Ty>
Ty basic_value<CharT, Alloc>::as() const {
    return detail::value_getters<CharT, Alloc, Ty>::as(*this);
}

template<typename CharT, typename Alloc>
template<typename Ty>
est::optional<Ty> basic_value<CharT, Alloc>::get() const {
    return detail::value_getters<CharT, Alloc, Ty>::get(*this);
}

// --------------------------

#define UXS_DECLARE_TYPE_ALIASES(type, prefix) using prefix##value = basic_value<type>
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

}  // namespace db
}  // namespace uxs

namespace std {
template<typename CharT, typename Alloc>
class tuple_size<uxs::db::detail::object_node<CharT, Alloc>> : public std::integral_constant<std::size_t, 2> {};
template<std::size_t I, typename CharT, typename Alloc>
class tuple_element<I, uxs::db::detail::object_node<CharT, Alloc>> {
 public:
    using type = std::remove_cvref_t<decltype(uxs::db::detail::get<I>(
        std::declval<uxs::db::detail::object_node<CharT, Alloc>&>()))>;
};

template<typename CharT, typename Alloc, bool Const>
class tuple_size<uxs::db::detail::value_iterator_proxy<CharT, Alloc, Const>>
    : public std::integral_constant<std::size_t, 2> {};
template<std::size_t I, typename CharT, typename Alloc, bool Const>
class tuple_element<I, uxs::db::detail::value_iterator_proxy<CharT, Alloc, Const>> {
 public:
    using type = std::remove_cvref_t<decltype(uxs::db::detail::get<I>(
        std::declval<uxs::db::detail::value_iterator_proxy<CharT, Alloc, Const>&>()))>;
};

template<typename CharT, typename Alloc>
void swap(uxs::db::basic_value<CharT, Alloc>& v1, uxs::db::basic_value<CharT, Alloc>& v2) noexcept {
    v1.swap(v2);
}
template<typename CharT, typename Alloc>
void swap(uxs::db::detail::object_node_handle<CharT, Alloc>& v1,
          uxs::db::detail::object_node_handle<CharT, Alloc>& v2) noexcept {
    v1.swap(v2);
}
template<typename CharT, typename Alloc>
void swap(uxs::db::detail::object_node_chain<CharT, Alloc>& v1,
          uxs::db::detail::object_node_chain<CharT, Alloc>& v2) noexcept {
    v1.swap(v2);
}
}  // namespace std
