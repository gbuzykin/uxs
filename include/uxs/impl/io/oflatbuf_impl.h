#pragma once

#include "uxs/io/oflatbuf.h"

namespace uxs {

template<typename CharT, typename Alloc>
basic_oflatbuf<CharT, Alloc>::~basic_oflatbuf() {
    if (this->first() != nullptr) { alloc_traits::deallocate(*this, this->first(), this->capacity()); }
}

template<typename CharT, typename Alloc>
basic_oflatbuf<CharT, Alloc>::basic_oflatbuf(basic_oflatbuf&& other) noexcept
    : alloc_type(std::move(static_cast<alloc_type&>(other))),
      basic_iobuf<CharT>(std::move(static_cast<basic_iobuf<CharT>&>(other))), size_(other.size_) {
    other.size_ = 0;
}

template<typename CharT, typename Alloc>
basic_oflatbuf<CharT, Alloc>& basic_oflatbuf<CharT, Alloc>::operator=(basic_oflatbuf&& other) noexcept {
    if (&other == this) { return *this; }
    if (this->first() != nullptr) { alloc_traits::deallocate(*this, this->first(), this->capacity()); }
    alloc_type::operator=(std::move(static_cast<alloc_type&>(other)));
    basic_iobuf<CharT>::operator=(std::move(static_cast<basic_iobuf<CharT>&>(other)));
    size_ = other.size_;
    other.size_ = 0;
    return *this;
}

template<typename CharT, typename Alloc>
void basic_oflatbuf<CharT, Alloc>::reserve(size_type count) {
    size_ = this->size();
    if (count > this->capacity()) { grow(count - size_); }
}

template<typename CharT, typename Alloc>
int basic_oflatbuf<CharT, Alloc>::overflow() {
    size_ = size();
    grow(1);
    return 0;
}

template<typename CharT, typename Alloc>
int basic_oflatbuf<CharT, Alloc>::sync() {
    return 0;
}

template<typename CharT, typename Alloc>
int basic_oflatbuf<CharT, Alloc>::truncate_impl() {
    size_ = this->pos();
    return 0;
}

template<typename CharT, typename Alloc>
auto basic_oflatbuf<CharT, Alloc>::seek_impl(off_type off, seekdir dir) -> pos_type {
    size_ = size();
    size_type pos = this->pos();
    switch (dir) {
        case seekdir::beg: {
            pos = off > 0 ? static_cast<size_type>(off) : size_type(0);
        } break;
        case seekdir::curr: {
            if (off == 0) { return pos; }
            pos = off > 0 || -off < static_cast<off_type>(pos) ? static_cast<size_type>(pos + off) : size_type(0);
        } break;
        case seekdir::end: {
            pos = off > 0 || -off < static_cast<off_type>(size_) ? static_cast<size_type>(size_ + off) : size_type(0);
        } break;
    }
    if (pos > this->capacity()) { grow(pos - size_); }
    if (pos > size_) { std::fill_n(this->first() + size_, pos - size_, '\0'); }
    this->setpos(pos);
    return static_cast<pos_type>(pos);
}

template<typename CharT, typename Alloc>
void basic_oflatbuf<CharT, Alloc>::grow(size_type extra) {
    size_type delta_sz = std::max(extra, size_ >> 1);
    const size_type max_avail = max_size() - size_;
    if (delta_sz > max_avail) {
        if (extra > max_avail) { report_too_much_to_allocate_error(); }
        delta_sz = std::max(extra, max_avail >> 1);
    }
    const size_type sz = std::max<size_type>(size_ + delta_sz, min_buf_size);
    char_type* first = alloc_traits::allocate(*this, sz);
    if (this->first() != nullptr) {
        std::copy_n(this->first(), size_, first);
        alloc_traits::deallocate(*this, this->first(), this->capacity());
    }
    this->reset(first, this->pos(), sz);
}

}  // namespace uxs

#define UXS_IO_OFLATBUF_INSTANTIATE_IMPLEMENTATION(char_type, alloc_type) \
    template class uxs::basic_oflatbuf<char_type, alloc_type>
