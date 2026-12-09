#pragma once

#include "uxs/io/iflatbuf.h"

namespace uxs {

template<typename CharT>
auto basic_iflatbuf<CharT>::seek_impl(off_type off, seekdir dir) -> pos_type {
    const size_type sz = this->capacity();
    size_type pos = this->pos();
    switch (dir) {
        case seekdir::beg: {
            if (off > 0) {
                pos = off < static_cast<off_type>(sz) ? static_cast<size_type>(off) : sz;
            } else {
                pos = size_type(0);
            }
        } break;
        case seekdir::curr: {
            if (off == 0) { return pos; }
            if (off > 0) {
                pos = off < static_cast<off_type>(sz - pos) ? static_cast<size_type>(pos + off) : sz;
            } else {
                pos = -off < static_cast<off_type>(pos) ? static_cast<size_type>(pos + off) : size_type(0);
            }
        } break;
        case seekdir::end: {
            if (off < 0) {
                pos = -off < static_cast<off_type>(sz) ? static_cast<size_type>(sz + off) : size_type(0);
            } else {
                pos = sz;
            }
        } break;
    }
    this->setpos(pos);
    return static_cast<pos_type>(pos);
}

}  // namespace uxs

#define UXS_IO_IFLATBUF_INSTANTIATE_IMPLEMENTATION(char_type) template class uxs::basic_iflatbuf<char_type>
