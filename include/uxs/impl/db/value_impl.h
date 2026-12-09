#pragma once

#include "uxs/db/value.h"
#include "uxs/string_conv.h"

#include <cmath>

namespace uxs {
namespace db {

//-----------------------------------------------------------------------------
// Flexible array implementation
namespace detail {

template<typename Ty, typename Alloc>
auto flexarray_t<Ty, Alloc>::alloc(alloc_type& al, std::size_t capacity) -> data_t* {
    assert(capacity != 0);
    const std::size_t alloc_sz = get_alloc_sz(capacity);
    data_t* p = reinterpret_cast<data_t*>(alloc_traits::allocate(al, alloc_sz));
    ::new (&p->ref_count) std::atomic<std::size_t>{1};
    p->endp = p->data();
    p->boundary = p->data() + get_actual_capacity(alloc_sz);
    assert(p->capacity() >= capacity && get_alloc_sz(p->capacity()) == alloc_sz);
    return p;
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::grow(alloc_type& al, std::size_t extra) {
    static_assert(std::is_nothrow_move_constructible<Ty>::value, "Ty must not be nothrow move constructible");
    static_assert(std::is_nothrow_copy_constructible<Ty>::value, "Ty must not be nothrow copy constructible");
    assert(p_ != nullptr);
    std::size_t delta_sz = std::max(extra, p_->size() >> 1);
    const std::size_t max_avail = max_size(al) - p_->size();
    if (delta_sz > max_avail) {
        if (extra > max_avail) { report_too_much_to_allocate_error(); }
        delta_sz = std::max(extra, max_avail >> 1);
    }
    constexpr std::size_t min_capacity = std::is_integral<Ty>::value ? 2 * sizeof(std::uintptr_t) / sizeof(Ty) : 4;
    data_t* p_new = alloc(al, std::max(p_->size() + delta_sz, min_capacity));
    p_new->endp = std::uninitialized_copy(std::make_move_iterator(p_->data()), std::make_move_iterator(p_->endp),
                                          p_new->data());
    destruct(al, p_);
    p_ = p_new;
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::destruct(alloc_type& al, data_t* p) noexcept {
    p->endp = destruct_items(p->data(), p->endp);
    dealloc(al, p);
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::construct(alloc_type& al, flexarray_t other, std::size_t extra) {
    if (other.size() == 0 && extra == 0) { return; }
    p_ = alloc(al, other.p_->size() + extra);
    p_->endp = construct_items_copy(p_->data(), other.p_->size(), other.p_->data());
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::construct(alloc_type& al, const_view_type view) {
    if (view.size() == 0) { return; }
    p_ = alloc_checked(al, view.size());
    p_->endp = construct_items_copy(p_->data(), view.size(), view.data());
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::construct(alloc_type& al, std::size_t count) {
    if (count == 0) { return; }
    p_ = alloc_checked(al, count);
    p_->endp = construct_items_fill(p_->data(), count, default_value<Ty>{}(al));
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::construct(alloc_type& al, std::size_t count, const Ty& v) {
    if (count == 0) { return; }
    p_ = alloc_checked(al, count);
    p_->endp = construct_items_fill(p_->data(), count, v);
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::assign(alloc_type& al, const_view_type view) {
    if (p_ != nullptr && p_->ref_count == 1 && view.size() <= p_->capacity()) {
        assign_no_realloc(view.size(), view.begin());
    } else {
        reset(al, make(al, view));
    }
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::append(alloc_type& al, const_view_type view) {
    append(al, view.begin(), view.end());
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::insert(alloc_type& al, std::size_t n_pos, const_view_type view) {
    insert(al, n_pos, view.begin(), view.end());
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::assign(alloc_type& al, std::size_t count, const Ty& v) {
    if (p_ != nullptr && p_->ref_count == 1 && count <= p_->capacity()) {
        Ty* dst = std::fill_n(p_->data(), std::min(count, p_->size()), v);
        if (count > p_->size()) {
            p_->endp = construct_items_fill(dst, count - p_->size(), v);
        } else {
            p_->endp = destruct_items(dst, p_->endp);
        }
    } else {
        reset(al, make(al, count, v));
    }
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::append(alloc_type& al, std::size_t count, const Ty& v) {
    if (count == 0) { return; }
    reserve(al, count, reserve_mode::extra);
    p_->endp = construct_items_fill(p_->endp, count, v);
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::insert(alloc_type& al, std::size_t n_pos, std::size_t count, const Ty& v) {
    if (count == 0) { return; }
    reserve(al, count, reserve_mode::extra);
    const std::size_t tail = n_pos < p_->size() ? p_->size() - n_pos : 0;
    const std::size_t mid = count > tail ? tail : count;
    Ty* endp0 = p_->endp;
    p_->endp = construct_items_fill(endp0, count - mid, v);
    if (mid == 0) { return; }
    p_->endp = construct_items_copy(p_->endp, mid, std::make_move_iterator(endp0 - mid));
    std::move_backward(p_->data() + n_pos, endp0 - mid, endp0);
    std::fill_n(p_->data() + n_pos, mid, v);
}

template<typename Ty, typename Alloc>
Ty& flexarray_t<Ty, Alloc>::insert_item(alloc_type& al, std::size_t n_pos, Ty&& v) {
    if (p_ == nullptr || p_->ref_count > 1 || p_->endp == p_->boundary) { reserve(al, 1, reserve_mode::extra); }
    Ty* pos = p_->endp;
    if (n_pos >= p_->size()) {
        ::new (pos) Ty(std::move(v));
    } else {
        pos = p_->data() + n_pos;
        ::new (p_->endp) Ty(std::move(*(p_->endp - 1)));
        std::move_backward(pos, p_->endp - 1, p_->endp);
        *pos = std::move(v);
    }
    ++p_->endp;
    put_tail_zero(p_->endp);
    return *pos;
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::reserve(alloc_type& al, std::size_t count, reserve_mode mode) {
    if (p_ == nullptr) {
        if (count == 0) { return; }
        p_ = alloc_checked(al, count);
        put_tail_zero(p_->endp);
    } else {
        if (mode == reserve_mode::absolute) { count = count > p_->size() ? count - p_->size() : 0; }
        if (p_->ref_count == 1) {
            if (count > p_->avail()) {
                grow(al, count);
                put_tail_zero(p_->endp);
            }
        } else {
            if (count > max_size(al) - p_->size()) { report_too_much_to_allocate_error(); }
            reset(al, make(al, *this, count));
        }
    }
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::resize(alloc_type& al, std::size_t count) {
    reserve(al, count, reserve_mode::absolute);
    if (p_ == nullptr) { return; }
    if (count > p_->size()) {
        p_->endp = construct_items_fill(p_->endp, count - p_->size(), default_value<Ty>{}(al));
    } else {
        p_->endp = destruct_items(p_->data() + count, p_->endp);
    }
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::resize(alloc_type& al, std::size_t count, const Ty& v) {
    reserve(al, count, reserve_mode::absolute);
    if (p_ == nullptr) { return; }
    if (count > p_->size()) {
        p_->endp = construct_items_fill(p_->endp, count - p_->size(), v);
    } else {
        p_->endp = destruct_items(p_->data() + count, p_->endp);
    }
}

template<typename Ty, typename Alloc>
Ty* flexarray_t<Ty, Alloc>::erase(alloc_type& al, std::size_t n_pos, std::size_t count) {
    assert(n_pos <= size());
    if (p_ == nullptr) { return nullptr; }
    Ty* pos = p_->data() + n_pos;
    count = std::min(count, size() - n_pos);
    if (p_->ref_count == 1) {
        if (count == 0) { return pos; }
        std::move(pos + count, p_->endp, pos);
        p_->endp = destruct_items(p_->endp - count, p_->endp);
        return pos;
    }
    flexarray_t new_arr;
    new_arr.p_ = alloc(al, p_->size());
    new_arr.p_->endp = construct_items_copy(new_arr.p_->data(), n_pos, p_->data());
    new_arr.p_->endp = construct_items_copy(new_arr.p_->endp, p_->size() - n_pos - count, pos + count);
    reset(al, new_arr);
    return p_->data() + n_pos;
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::pop_back(alloc_type& al) {
    assert(size() != 0);
    if (p_->ref_count == 1) {
        --p_->endp;
        p_->endp->~Ty();
        put_tail_zero(p_->endp);
    } else {
        flexarray_t new_arr;
        new_arr.p_ = alloc(al, p_->size());
        new_arr.p_->endp = construct_items_copy(new_arr.p_->data(), p_->size() - 1, p_->data());
        reset(al, new_arr);
    }
}

template<typename Ty, typename Alloc>
void flexarray_t<Ty, Alloc>::clear(alloc_type& al) noexcept {
    if (p_ == nullptr) { return; }
    if (p_->ref_count == 1) {
        p_->endp = destruct_items(p_->data(), p_->endp);
    } else {
        reset(al, make());
    }
}

}  // namespace detail

//-----------------------------------------------------------------------------
// Object container implementation
namespace detail {

template<typename CharT, typename Alloc>
auto object_node<CharT, Alloc>::alloc(alloc_type& al, std::size_t key_length) -> object_node* {
    if (key_length > max_size(al)) { report_too_much_to_allocate_error(); }
    const std::size_t alloc_sz = get_alloc_sz(key_length);
    object_node* node = reinterpret_cast<object_node*>(alloc_traits::allocate(al, alloc_sz));
    node->key_capacity_ = get_actual_capacity(alloc_sz);
    assert(node->key_capacity_ >= key_length && get_alloc_sz(node->key_capacity_) == alloc_sz);
    return node;
}

template<typename CharT, typename Alloc>
void object_node<CharT, Alloc>::destroy_nodes(alloc_type& al, list_links_t* head) noexcept {
    for (list_links_t* links = head->next; links != head;) {
        list_links_t* next = links->next;
        destroy(al, from_links(links));
        links = next;
    }
}

template<typename CharT, typename Alloc>
auto object_t<CharT, Alloc>::alloc(alloc_type& al, std::size_t bucket_count) -> data_t* {
    assert(bucket_count != 0);
    const std::size_t alloc_sz = get_alloc_sz(bucket_count);
    data_t* p = reinterpret_cast<data_t*>(alloc_traits::allocate(al, alloc_sz));
    ::new (&p->ref_count) std::atomic<std::size_t>{1};
    p->bucket_count = get_actual_capacity(alloc_sz);
    assert(p->bucket_count >= bucket_count && get_alloc_sz(p->bucket_count) == alloc_sz);
    p->clear();
    return p;
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::rehash(alloc_type& al, std::size_t extra) {
    std::size_t delta_count = std::max(extra, size() >> 1);
    const std::size_t max_avail = max_size(al) - size();
    if (delta_count > max_avail) {
        if (extra > max_avail) { report_too_much_to_allocate_error(); }
        delta_count = std::max(extra, max_avail >> 1);
    }
    constexpr std::size_t min_bucket_count = 4;
    object_t new_obj;
    new_obj.p_ = alloc(al, std::max(size() + delta_count, min_bucket_count));
    if (size() != 0) {
        dllist_insert_before(new_obj.cend(), cbegin(), cend()->prev);
        for (list_links_t* links = new_obj.cbegin(); links != new_obj.cend(); links = links->next) {
            node_t& node = *node_t::from_links(links);
            list_links_t** p_bucket_next = new_obj.find_hash_position(node.key(), node.hash_code_);
            node_traits::set_head(&node.links_, new_obj.cend());
            node.bucket_next_ = *p_bucket_next;
            *p_bucket_next = &node.links_;
        }
        new_obj.p_->size = size();
    }
    dealloc(al, p_);
    p_ = new_obj.p_;
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::destruct(alloc_type& al) noexcept {
    node_t::destroy_nodes(al, cend());
    dllist_make_cycle(cend());
    dealloc(al, p_);
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::construct(alloc_type& al, object_t other, std::size_t extra) {
    p_ = alloc(al, std::max<std::size_t>(other.size() + extra, 1));
    try {
        append_copy_range(al, other.cbegin(), other.cend());
    } catch (...) {
        destruct(al);
        throw;
    }
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::append_no_realloc(alloc_type& al, std::initializer_list<value_type> init_list) {
    for (auto first = init_list.begin(); first != init_list.end(); ++first) {
        const auto key = (*first).value_.arr[0].value_.str.cview();
        append_node(*node_t::construct(al, key, value_type((*first).value_.arr[1])));
    }
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::construct(alloc_type& al, std::initializer_list<value_type> init_list) {
    construct(al, capacity_t{init_list.size()});
    try {
        append_no_realloc(al, init_list);
    } catch (...) {
        destruct(al);
        throw;
    }
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::assign(alloc_type& al, std::initializer_list<value_type> init_list) {
    if (p_->ref_count == 1 && init_list.size() <= p_->bucket_count) {
        remove_all_nodes(al);
        append_no_realloc(al, init_list);
    } else {
        reset(al, make(al, init_list));
    }
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::append(alloc_type& al, std::initializer_list<value_type> init_list) {
    reserve(al, init_list.size(), reserve_mode::extra);
    append_no_realloc(al, init_list);
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::append_node(node_t& node) noexcept {
    const std::size_t hash_code = hasher_t{}(node.key());
    append_node(node, {find_hash_position(node.key(), hash_code), hash_code});
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::append_node(node_t& node, hash_position_t pos) noexcept {
    node.hash_code_ = pos.hash_code;
    node_traits::set_head(&node.links_, cend());
    node.bucket_next_ = *pos.p_bucket_next;
    *pos.p_bucket_next = &node.links_;
    dllist_insert_before(cend(), &node.links_);
    ++p_->size;
}

template<typename CharT, typename Alloc>
list_links_t** object_t<CharT, Alloc>::find_hash_position(key_type key, std::size_t hash_code) const noexcept {
    list_links_t** p_bucket_next = &p_->hashtbl()[hash_code % p_->bucket_count];
    while (*p_bucket_next != nullptr) {
        node_t& node = *node_t::from_links(*p_bucket_next);
        if (node.hash_code_ == hash_code && node.key() == key) { return p_bucket_next; }
        p_bucket_next = &node.bucket_next_;
    }
    return p_bucket_next;
}

template<typename CharT, typename Alloc>
auto object_t<CharT, Alloc>::find_hash_position(key_type key) const noexcept -> hash_position_t {
    const std::size_t hash_code = hasher_t{}(key);
    return {find_hash_position(key, hash_code), hash_code};
}

template<typename CharT, typename Alloc>
list_links_t* object_t<CharT, Alloc>::cfind(key_type key) const noexcept {
    const std::size_t hash_code = hasher_t{}(key);
    list_links_t* bucket_next = p_->hashtbl()[hash_code % p_->bucket_count];
    while (bucket_next != nullptr) {
        const node_t& node = *node_t::from_links(bucket_next);
        if (node.hash_code_ == hash_code && node.key() == key) { return bucket_next; }
        bucket_next = node.bucket_next_;
    }
    return cend();
}

template<typename CharT, typename Alloc>
std::size_t object_t<CharT, Alloc>::count(key_type key) const noexcept {
    std::size_t count = 0;
    const std::size_t hash_code = hasher_t{}(key);
    list_links_t* bucket_next = p_->hashtbl()[hash_code % p_->bucket_count];
    while (bucket_next != nullptr) {
        const node_t& node = *node_t::from_links(bucket_next);
        if (node.hash_code_ == hash_code && node.key() == key) { ++count; }
        bucket_next = node.bucket_next_;
    }
    return count;
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::reserve(alloc_type& al, std::size_t count, reserve_mode mode) {
    if (mode == reserve_mode::absolute) { count = count > size() ? count - size() : 0; }
    if (p_->ref_count == 1) {
        if (count > p_->bucket_count - size()) { rehash(al, count); }
    } else {
        if (count > max_size(al) - size()) { report_too_much_to_allocate_error(); }
        reset(al, make(al, *this, count));
    }
}

template<typename CharT, typename Alloc>
template<typename CollectFn, typename CollectCopyFn>
auto object_t<CharT, Alloc>::extract_impl(alloc_type& al, list_links_t* first, list_links_t* last,
                                          CollectFn&& collect_fn, CollectCopyFn&& collect_copy_fn) -> list_links_t* {
    assert(check_node_range(first, last));
    if (p_->ref_count == 1) {
        if (first == last) { return first; }
        dllist_remove(first, last);
        do {
            node_t& node = *node_t::from_links(first);
            list_links_t** p_bucket_next = &p_->hashtbl()[node.hash_code_ % p_->bucket_count];
            while (*p_bucket_next != first) { p_bucket_next = &node_t::from_links(*p_bucket_next)->bucket_next_; }
            *p_bucket_next = node.bucket_next_;
            --p_->size;
            first = first->next;
            collect_fn(node);
        } while (first != last);
        return last;
    }
    object_t new_obj;
    new_obj.p_ = alloc(al, std::max<std::size_t>(size(), 1));
    try {
        new_obj.append_copy_range(al, cbegin(), first);
        list_links_t* prev = new_obj.cend()->prev;
        new_obj.append_copy_range(al, last, cend());
        collect_node_range_dispatch(first, last, std::forward<CollectCopyFn>(collect_copy_fn),
                                    std::is_same<CollectCopyFn, est::identity>());
        reset(al, new_obj);
        return prev->next;
    } catch (...) {
        new_obj.destruct(al);
        throw;
    }
}

template<typename CharT, typename Alloc>
template<typename CollectFn, typename CollectCopyFn>
std::size_t object_t<CharT, Alloc>::extract_impl(alloc_type& al, key_type key, CollectFn&& collect_fn,
                                                 CollectCopyFn&& collect_copy_fn) {
    std::size_t count = 0;
    const std::size_t hash_code = hasher_t{}(key);
    if (p_->ref_count == 1) {
        list_links_t** p_bucket_next = &p_->hashtbl()[hash_code % p_->bucket_count];
        while (*p_bucket_next != nullptr) {
            node_t& node = *node_t::from_links(*p_bucket_next);
            if (node.hash_code_ == hash_code && node.key() == key) {
                dllist_remove(&node.links_);
                *p_bucket_next = node.bucket_next_;
                --p_->size;
                collect_fn(node);
                ++count;
            } else if (count == 0) {
                p_bucket_next = &node.bucket_next_;
            } else {
                break;
            }
        }
    } else {
        object_t new_obj;
        new_obj.p_ = alloc(al, std::max<std::size_t>(size(), 1));
        try {
            for (list_links_t* links = cbegin(); links != cend(); links = links->next) {
                node_t& node = *node_t::from_links(links);
                if (node.hash_code_ == hash_code && node.key() == key) {
                    collect_copy_fn(node);
                    ++count;
                } else {
                    new_obj.append_copy(al, node);
                }
            }
            reset(al, new_obj);
        } catch (...) {
            new_obj.destruct(al);
            throw;
        }
    }
    return count;
}

template<typename CharT, typename Alloc>
list_links_t* object_t<CharT, Alloc>::erase(alloc_type& al, list_links_t* first, list_links_t* last) {
    return extract_impl(al, first, last, [&al](node_t& node) { node_t::destroy(al, &node); });
}

template<typename CharT, typename Alloc>
std::size_t object_t<CharT, Alloc>::erase(alloc_type& al, key_type key) {
    return extract_impl(al, key, [&al](node_t& node) { node_t::destroy(al, &node); });
}

template<typename CharT, typename Alloc>
auto object_t<CharT, Alloc>::extract(alloc_type& al, list_links_t* pos)
    -> extract_return_type<node_handle, list_links_t*> {
    node_t* extracted_node = nullptr;
    list_links_t* next = extract_impl(
        al, pos, pos->next, [&extracted_node](node_t& node) { extracted_node = &node; },
        [&al, &extracted_node](node_t& node) { extracted_node = &node.copy(al); });
    return {node_handle(al, extracted_node), next};
}

template<typename CharT, typename Alloc>
auto object_t<CharT, Alloc>::extract(alloc_type& al, list_links_t* first, list_links_t* last, node_chain& chain)
    -> list_links_t* {
    return extract_impl(
        al, first, last, [&chain](node_t& node) { chain.append(node); },
        [&al, &chain](node_t& node) { chain.append(node.copy(al)); });
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::extract(alloc_type& al, key_type key, node_chain& chain) {
    extract_impl(
        al, key, [&chain](node_t& node) { chain.append(node); },
        [&al, &chain](node_t& node) { chain.append(node.copy(al)); });
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::extract_all(alloc_type& al, node_chain& chain) {
    chain.check_allocator(al);
    if (p_->ref_count == 1) {
        if (size() == 0) { return; }
        chain.append(cbegin(), cend(), size());
        p_->clear();
    } else {
        for (list_links_t* links = cbegin(); links != cend(); links = links->next) {
            chain.append(node_t::from_links(links)->copy(al));
        }
        reset(al, make(al));
    }
}

template<typename CharT, typename Alloc>
void object_t<CharT, Alloc>::clear(alloc_type& al) {
    if (p_->ref_count == 1) {
        remove_all_nodes(al);
    } else {
        reset(al, make(al));
    }
}

}  // namespace detail

//-----------------------------------------------------------------------------

namespace detail {
template<typename CharT, typename Alloc>
bool is_object(std::initializer_list<basic_value<CharT, Alloc>> init_list) noexcept {
    return std::all_of(init_list.begin(), init_list.end(), [](const basic_value<CharT, Alloc>& v) {
        return v.is_array() && v.size() == 2 && v[0].is_string();
    });
}
}  // namespace detail

template<typename CharT, typename Alloc>
basic_value<CharT, Alloc>::basic_value(std::initializer_list<value_type> init_list, const Alloc& al) : basic_value(al) {
    if (!detail::is_object(init_list)) {
        init(value_array_t::make(*this, init_list.begin(), init_list.end()));
    } else {
        init(object_t::make(*this, init_list));
    }
}

template<typename CharT, typename Alloc>
basic_value<CharT, Alloc>::basic_value(array_tag_t, std::initializer_list<value_type> init_list, const Alloc& al)
    : basic_value(al) {
    init(value_array_t::make(*this, init_list.begin(), init_list.end()));
}

template<typename CharT, typename Alloc>
basic_value<CharT, Alloc>::basic_value(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list,
                                       const Alloc& al)
    : basic_value(al) {
    init(object_t::make(*this, init_list.begin(), init_list.end()));
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::assign(std::initializer_list<value_type> init_list) {
    if (!detail::is_object(init_list)) {
        assign(array_tag, init_list.begin(), init_list.end());
    } else if (type_ == dtype::object) {
        value_.obj.assign(*this, init_list);
    } else {
        reset(object_t::make(*this, init_list));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::assign(array_tag_t, std::initializer_list<value_type> init_list) {
    assign(array_tag, init_list.begin(), init_list.end());
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::assign(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list) {
    assign(object_tag, init_list.begin(), init_list.end());
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::append(std::initializer_list<value_type> init_list) {
    if (!detail::is_object(init_list)) {
        append(array_tag, init_list.begin(), init_list.end());
    } else if (type_ == dtype::object) {
        value_.obj.append(*this, init_list);
    } else {
        if (type_ != dtype::null) { detail::report_not_an_object_error(); }
        init(object_t::make(*this, init_list));
    }
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::append(array_tag_t, std::initializer_list<value_type> init_list) {
    append(array_tag, init_list.begin(), init_list.end());
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::append(object_tag_t, std::initializer_list<std::pair<key_type, value_type>> init_list) {
    append(object_tag, init_list.begin(), init_list.end());
}

template<typename CharT, typename Alloc>
void basic_value<CharT, Alloc>::insert(size_type pos, std::initializer_list<value_type> init_list) {
    insert(pos, init_list.begin(), init_list.end());
}

// --------------------------

namespace detail {
inline bool is_integral(double d) noexcept {
    double integral_part = 0.;
    return std::modf(d, &integral_part) == 0.;
}
}  // namespace detail

template<typename CharT, typename Alloc>
est::optional<bool> basic_value<CharT, Alloc>::get_bool() const {
    switch (type_) {
        case dtype::boolean: return value_.b;
        case dtype::integer: return value_.i != 0;
        case dtype::unsigned_integer: return value_.u != 0;
        case dtype::long_integer: return value_.i64 != 0;
        case dtype::unsigned_long_integer: return value_.u64 != 0;
        case dtype::double_precision: return value_.dbl != 0;
        case dtype::string: {
            est::optional<bool> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
est::optional<std::int32_t> basic_value<CharT, Alloc>::get_int() const {
    switch (type_) {
        case dtype::integer: return value_.i;
        case dtype::unsigned_integer:
            return value_.u <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ?
                       est::make_optional(static_cast<std::int32_t>(value_.u)) :
                       est::nullopt;
        case dtype::long_integer:
            return value_.i64 >= std::numeric_limits<std::int32_t>::min() &&
                           value_.i64 <= std::numeric_limits<std::int32_t>::max() ?
                       est::make_optional(static_cast<std::int32_t>(value_.i64)) :
                       est::nullopt;
        case dtype::unsigned_long_integer:
            return value_.u64 <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()) ?
                       est::make_optional(static_cast<std::int32_t>(value_.u64)) :
                       est::nullopt;
        case dtype::double_precision:
            return value_.dbl >= std::numeric_limits<std::int32_t>::min() &&
                           value_.dbl <= std::numeric_limits<std::int32_t>::max() ?
                       est::make_optional(static_cast<std::int32_t>(value_.dbl)) :
                       est::nullopt;
        case dtype::string: {
            est::optional<std::int32_t> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
est::optional<std::uint32_t> basic_value<CharT, Alloc>::get_uint() const {
    switch (type_) {
        case dtype::integer:
            return value_.i >= 0 ? est::make_optional(static_cast<std::uint32_t>(value_.i)) : est::nullopt;
        case dtype::unsigned_integer: return value_.u;
        case dtype::long_integer:
            return value_.i64 >= 0 &&
                           value_.i64 <= static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max()) ?
                       est::make_optional(static_cast<std::uint32_t>(value_.i64)) :
                       est::nullopt;
        case dtype::unsigned_long_integer:
            return value_.u64 <= std::numeric_limits<std::uint32_t>::max() ?
                       est::make_optional(static_cast<std::uint32_t>(value_.u64)) :
                       est::nullopt;
        case dtype::double_precision:
            return value_.dbl >= 0 && value_.dbl <= std::numeric_limits<std::uint32_t>::max() ?
                       est::make_optional(static_cast<std::uint32_t>(value_.dbl)) :
                       est::nullopt;
        case dtype::string: {
            est::optional<std::uint32_t> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
est::optional<std::int64_t> basic_value<CharT, Alloc>::get_int64() const {
    switch (type_) {
        case dtype::integer: return value_.i;
        case dtype::unsigned_integer: return static_cast<std::int64_t>(value_.u);
        case dtype::long_integer: return value_.i64;
        case dtype::unsigned_long_integer:
            return value_.u64 <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ?
                       est::make_optional(static_cast<std::int64_t>(value_.u64)) :
                       est::nullopt;
        case dtype::double_precision:
            // Note that double(2^63 - 1) will be rounded up to 2^63, so maximum is excluded
            return value_.dbl >= static_cast<double>(std::numeric_limits<std::int64_t>::min()) &&
                           value_.dbl < static_cast<double>(std::numeric_limits<std::int64_t>::max()) ?
                       est::make_optional(static_cast<std::int64_t>(value_.dbl)) :
                       est::nullopt;
        case dtype::string: {
            est::optional<std::int64_t> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
est::optional<std::uint64_t> basic_value<CharT, Alloc>::get_uint64() const {
    switch (type_) {
        case dtype::integer:
            return value_.i >= 0 ? est::make_optional(static_cast<std::uint64_t>(value_.i)) : est::nullopt;
        case dtype::unsigned_integer: return value_.u;
        case dtype::long_integer:
            return value_.i64 >= 0 ? est::make_optional(static_cast<std::uint64_t>(value_.i64)) : est::nullopt;
        case dtype::unsigned_long_integer: return value_.u64;
        case dtype::double_precision:
            // Note that double(2^64 - 1) will be rounded up to 2^64, so maximum is excluded
            return value_.dbl >= 0 && value_.dbl < static_cast<double>(std::numeric_limits<std::uint64_t>::max()) ?
                       est::make_optional(static_cast<std::uint64_t>(value_.dbl)) :
                       est::nullopt;
        case dtype::string: {
            est::optional<std::uint64_t> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
est::optional<double> basic_value<CharT, Alloc>::get_double() const {
    switch (type_) {
        case dtype::integer: return value_.i;
        case dtype::unsigned_integer: return value_.u;
        case dtype::long_integer: return static_cast<double>(value_.i64);
        case dtype::unsigned_long_integer: return static_cast<double>(value_.u64);
        case dtype::double_precision: return value_.dbl;
        case dtype::string: {
            est::optional<double> result(est::in_place);
            return from_string_v(value_.str.cview(), *result) ? result : est::nullopt;
        } break;
        default: return est::nullopt;
    }
}

template<typename CharT, typename Alloc>
auto basic_value<CharT, Alloc>::get_string() const -> est::optional<std::basic_string<char_type>> {
    switch (type_) {
        case dtype::null: {
            return est::make_optional<std::basic_string<char_type>>(string_literal<char_type, 'n', 'u', 'l', 'l'>{}());
        } break;
        case dtype::boolean: {
            return est::make_optional<std::basic_string<char_type>>(
                value_.b ? string_literal<char_type, 't', 'r', 'u', 'e'>{}() :
                           string_literal<char_type, 'f', 'a', 'l', 's', 'e'>{}());
        } break;
        case dtype::integer: {
            basic_dynbuffer<char_type> buf;
            sconv::fmt_integer(buf, value_.i);
            return est::make_optional<std::basic_string<char_type>>(buf.data(), buf.size());
        } break;
        case dtype::unsigned_integer: {
            basic_dynbuffer<char_type> buf;
            sconv::fmt_integer(buf, value_.u);
            return est::make_optional<std::basic_string<char_type>>(buf.data(), buf.size());
        } break;
        case dtype::long_integer: {
            basic_dynbuffer<char_type> buf;
            sconv::fmt_integer(buf, value_.i64);
            return est::make_optional<std::basic_string<char_type>>(buf.data(), buf.size());
        } break;
        case dtype::unsigned_long_integer: {
            basic_dynbuffer<char_type> buf;
            sconv::fmt_integer(buf, value_.u64);
            return est::make_optional<std::basic_string<char_type>>(buf.data(), buf.size());
        } break;
        case dtype::double_precision: {
            basic_dynbuffer<char_type> buf;
            sconv::fmt_float(buf, value_.dbl);
            return est::make_optional<std::basic_string<char_type>>(buf.data(), buf.size());
        } break;
        case dtype::string: return est::make_optional<std::basic_string<char_type>>(value_.str.cview());
        default: return est::nullopt;
    }
}

// --------------------------

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_int() const noexcept {
    switch (type_) {
        case dtype::integer: return true;
        case dtype::unsigned_integer:
            return value_.u <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
        case dtype::long_integer:
            return value_.i64 >= std::numeric_limits<std::int32_t>::min() &&
                   value_.i64 <= std::numeric_limits<std::int32_t>::max();
        case dtype::unsigned_long_integer:
            return value_.u64 <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max());
        case dtype::double_precision:
            return value_.dbl >= std::numeric_limits<std::int32_t>::min() &&
                   value_.dbl <= std::numeric_limits<std::int32_t>::max() && detail::is_integral(value_.dbl);
        default: break;
    }
    return false;
}

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_uint() const noexcept {
    switch (type_) {
        case dtype::integer: return value_.i >= 0;
        case dtype::unsigned_integer: return true;
        case dtype::long_integer:
            return value_.i64 >= 0 &&
                   value_.i64 <= static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
        case dtype::unsigned_long_integer: return value_.u64 <= std::numeric_limits<std::uint32_t>::max();
        case dtype::double_precision:
            return value_.dbl >= 0 && value_.dbl <= std::numeric_limits<std::uint32_t>::max() &&
                   detail::is_integral(value_.dbl);
        default: break;
    }
    return false;
}

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_int64() const noexcept {
    switch (type_) {
        case dtype::integer:
        case dtype::unsigned_integer:
        case dtype::long_integer: return true;
        case dtype::unsigned_long_integer:
            return value_.u64 <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        case dtype::double_precision:
            // Note that double(2^63 - 1) will be rounded up to 2^63, so maximum is excluded
            return value_.dbl >= static_cast<double>(std::numeric_limits<std::int64_t>::min()) &&
                   value_.dbl < static_cast<double>(std::numeric_limits<std::int64_t>::max()) &&
                   detail::is_integral(value_.dbl);
        default: break;
    }
    return false;
}

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_uint64() const noexcept {
    switch (type_) {
        case dtype::integer: return value_.i >= 0;
        case dtype::unsigned_integer: return true;
        case dtype::long_integer: return value_.i64 >= 0;
        case dtype::unsigned_long_integer: return true;
        case dtype::double_precision:
            // Note that double(2^64 - 1) will be rounded up to 2^64, so maximum is excluded
            return value_.dbl >= 0 && value_.dbl < static_cast<double>(std::numeric_limits<std::uint64_t>::max()) &&
                   detail::is_integral(value_.dbl);
        default: break;
    }
    return false;
}

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_integral() const noexcept {
    switch (type_) {
        case dtype::integer:
        case dtype::unsigned_integer:
        case dtype::long_integer:
        case dtype::unsigned_long_integer: return true;
        case dtype::double_precision:
            // Note that double(2^64 - 1) will be rounded up to 2^64, so maximum is excluded
            return value_.dbl >= static_cast<double>(std::numeric_limits<std::int64_t>::min()) &&
                   value_.dbl < static_cast<double>(std::numeric_limits<std::uint64_t>::max()) &&
                   detail::is_integral(value_.dbl);
        default: break;
    }
    return false;
}

//-----------------------------------------------------------------------------

template<typename CharT, typename Alloc>
bool basic_value<CharT, Alloc>::is_equal_to(const basic_value& other) const noexcept {
    static const auto compare_long_integer = +[](std::int64_t lhs, const basic_value& rhs) {
        switch (rhs.type_) {
            case dtype::integer: return lhs == rhs.value_.i;
            case dtype::unsigned_integer: return lhs == static_cast<std::int64_t>(rhs.value_.u);
            case dtype::long_integer: return lhs == rhs.value_.i64;
            case dtype::unsigned_long_integer: {
                return rhs.value_.u64 <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) &&
                       lhs == static_cast<std::int64_t>(rhs.value_.u64);
            } break;
            default: return false;
        }
    };

    static const auto compare_unsigned_long_integer = +[](std::uint64_t lhs, const basic_value& rhs) {
        switch (rhs.type_) {
            case dtype::integer: return rhs.value_.i >= 0 && lhs == static_cast<std::uint64_t>(rhs.value_.i);
            case dtype::unsigned_integer: return lhs == rhs.value_.u;
            case dtype::long_integer: return rhs.value_.i64 >= 0 && lhs == static_cast<std::uint64_t>(rhs.value_.i64);
            case dtype::unsigned_long_integer: return lhs == rhs.value_.u64;
            default: return false;
        }
    };

    switch (type_) {
        case dtype::null: return other.type_ == dtype::null;
        case dtype::boolean: return other.type_ == dtype::boolean && value_.b == other.value_.b;
        case dtype::integer: return compare_long_integer(value_.i, other);
        case dtype::unsigned_integer: return compare_unsigned_long_integer(value_.u, other);
        case dtype::long_integer: return compare_long_integer(value_.i64, other);
        case dtype::unsigned_long_integer: return compare_unsigned_long_integer(value_.u64, other);
        case dtype::double_precision: return other.type_ == dtype::double_precision && value_.dbl == other.value_.dbl;
        case dtype::string: return other.type_ == dtype::string && value_.str.is_equal_to(other.value_.str);
        case dtype::array: return other.type_ == dtype::array && value_.arr.is_equal_to(other.value_.arr);
        case dtype::object: return other.type_ == dtype::object && value_.obj.is_equal_to(other.value_.obj);
        default: UXS_UNREACHABLE_CODE;
    }
}

//-----------------------------------------------------------------------------

template<typename CharT, typename Alloc, bool Const>
void detail::value_iterator_proxy<CharT, Alloc, Const>::create_index_string() const noexcept {
    const std::size_t index = static_cast<const value_type*>(ptr_) - static_cast<const value_type*>(begin_);
    index_string_len_ = static_cast<std::uint8_t>(sconv::fmt_index(index_string_, index));
    index_string_[index_string_len_] = '\0';
}

}  // namespace db
}  // namespace uxs

#define UXS_DB_VALUE_INSTANTIATE_IMPLEMENTATION(char_type, alloc_type) \
    template class UXS_EXPORT uxs::db::detail::flexarray_t<char_type, alloc_type>; \
    template class UXS_EXPORT uxs::db::detail::flexarray_t<uxs::db::basic_value<char_type, alloc_type>, alloc_type>; \
    template class uxs::db::detail::object_t<char_type, alloc_type>; \
    template class uxs::db::detail::object_node<char_type, alloc_type>; \
    template class uxs::db::detail::value_iterator_proxy<char_type, alloc_type, false>; \
    template class uxs::db::detail::value_iterator_proxy<char_type, alloc_type, true>; \
    template class uxs::db::basic_value<char_type, alloc_type>
