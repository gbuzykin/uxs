#pragma once

#include "uxs/byteseq.h"
#include "uxs/crc32.h"
#include "uxs/dllist.h"

#if UXS_USE_ZLIB != 0
#    define ZLIB_CONST
#    include <zlib.h>
#endif  // UXS_USE_ZLIB != 0

#include <algorithm>
#include <cstring>

namespace uxs {

template<typename Alloc>
void basic_byteseq<Alloc>::clear() noexcept {
    if (!head_) { return; }
    delete_chunks();
    size_ = 0;
    dllist_make_cycle(head_);
    head_->endp = head_->data();
}

template<typename Alloc>
std::uint32_t basic_byteseq<Alloc>::calc_crc32() const noexcept {
    std::uint32_t crc32 = 0xffffffff;
    scan(size_, [&crc32](est::span<const std::uint8_t> src) {
        crc32 = crc32_calc{}(src.data(), src.data() + src.size(), crc32);
    });
    return crc32;
}

template<typename Alloc>
basic_byteseq<Alloc>& basic_byteseq<Alloc>::assign(const basic_byteseq& other) {
    return assign(other.size_, [&other](est::span<std::uint8_t> dst) {
        other.copy_to_flat(dst);
        return dst.size();
    });
}

template<typename Alloc>
basic_byteseq<Alloc>& basic_byteseq<Alloc>::assign(est::span<const std::uint8_t> v) {
    return assign(v.size(), [v](est::span<std::uint8_t> dst) {
        std::memcpy(dst.data(), v.data(), dst.size());
        return dst.size();
    });
}

template<typename Alloc>
void basic_byteseq<Alloc>::copy_to_flat(est::span<std::uint8_t> v) const {
    std::uint8_t* dst = v.data();
    scan(v.size(), [&dst](est::span<const std::uint8_t> src) {
        std::memcpy(dst, src.data(), src.size());
        dst += src.size();
    });
}

template<typename Alloc>
void basic_byteseq<Alloc>::resize(std::size_t count) {
    if (count > size_) {
        if (!head_) { create_head_chunk(); }
        while (count - size_ > head_->avail()) {
            std::memset(head_->endp, 0, head_->avail());
            create_next_chunk();
        }
        const std::size_t extra = count - size_;
        std::memset(head_->endp, 0, extra);
        head_->endp += extra;
    } else {
        while (size_ - count > head_->size()) {
            chunk_t* prev = head_->prev;
            size_ -= head_->size();
            dllist_remove(head_);
            chunk_t::dealloc(*this, head_);
            head_ = prev;
        }
        head_->endp -= size_ - count;
    }
    size_ = count;
}

template<typename Alloc>
bool basic_byteseq<Alloc>::compress(unsigned level) {
    if (empty()) { return true; }
    auto seq = make_compressed(level);
    if (seq.empty()) { return false; }
    *this = std::move(seq);
    return true;
}

template<typename Alloc>
bool basic_byteseq<Alloc>::uncompress() {
    if (empty()) { return true; }
    auto seq = make_uncompressed();
    if (seq.empty()) { return false; }
    *this = std::move(seq);
    return true;
}

#if UXS_USE_ZLIB != 0
template<typename Alloc>
basic_byteseq<Alloc> basic_byteseq<Alloc>::make_compressed(unsigned level) const {
    if (empty()) { return {}; }

    basic_byteseq seq;
    seq.create_head_chunk();

    z_stream zstr;
    std::memset(&zstr, 0, sizeof(z_stream));
    ::deflateInit(&zstr, level > 0 ? static_cast<int>(level) : Z_DEFAULT_COMPRESSION);

    try {
        const chunk_t* chunk = head_->next;
        zstr.next_in = chunk->data();
        zstr.next_out = seq.head_->data();

        while (true) {
            if (zstr.next_in == chunk->endp && chunk != head_) {
                chunk = chunk->next;
                zstr.next_in = chunk->data();
            }

            zstr.avail_in = static_cast<uInt>(std::min<std::size_t>(chunk->endp - zstr.next_in, max_avail_count));
            zstr.avail_out = static_cast<uInt>(seq.head_->boundary - zstr.next_out);

            const int ret = ::deflate(&zstr, zstr.avail_in ? Z_NO_FLUSH : Z_FINISH);
            if (ret != Z_OK) {
                if (::deflateEnd(&zstr) == Z_OK && ret == Z_STREAM_END) {
                    seq.head_->endp = zstr.next_out;
                    seq.size_ += seq.head_->size();
                    return seq;
                }
                break;
            }

            if (zstr.next_out == seq.head_->boundary) {
                seq.create_next_chunk();
                zstr.next_out = seq.head_->data();
            }
        }
    } catch (...) {
        ::deflateEnd(&zstr);
        throw;
    }

    return {};
}

template<typename Alloc>
basic_byteseq<Alloc> basic_byteseq<Alloc>::make_uncompressed() const {
    if (empty()) { return {}; }

    basic_byteseq seq;
    seq.create_head_chunk();

    z_stream zstr;
    std::memset(&zstr, 0, sizeof(z_stream));
    ::inflateInit(&zstr);

    try {
        const chunk_t* chunk = head_->next;
        zstr.next_in = chunk->data();
        zstr.next_out = seq.head_->data();

        while (true) {
            if (zstr.next_in == chunk->endp && chunk != head_) {
                chunk = chunk->next;
                zstr.next_in = chunk->data();
            }

            zstr.avail_in = static_cast<uInt>(std::min<std::size_t>(chunk->endp - zstr.next_in, max_avail_count));
            zstr.avail_out = static_cast<uInt>(seq.head_->boundary - zstr.next_out);

            const int ret = ::inflate(&zstr, zstr.avail_in ? Z_NO_FLUSH : Z_FINISH);
            if (ret != Z_OK) {
                if (::inflateEnd(&zstr) == Z_OK && ret == Z_STREAM_END) {
                    seq.head_->endp = zstr.next_out;
                    seq.size_ += seq.head_->size();
                    return seq;
                }
                break;
            }

            if (zstr.next_out == seq.head_->boundary) {
                seq.create_next_chunk();
                zstr.next_out = seq.head_->data();
            }
        }
    } catch (...) {
        ::deflateEnd(&zstr);
        throw;
    }

    return {};
}
#else   // UXS_USE_ZLIB != 0
template<typename Alloc>
basic_byteseq<Alloc> basic_byteseq<Alloc>::make_compressed(unsigned /*level*/) const {
    return *this;
}
template<typename Alloc>
basic_byteseq<Alloc> basic_byteseq<Alloc>::make_uncompressed() const {
    return *this;
}
#endif  // UXS_USE_ZLIB != 0

template<typename Alloc>
void basic_byteseq<Alloc>::tidy() noexcept {
    delete_chunks();
    chunk_t::dealloc(*this, head_);
}

template<typename Alloc>
void basic_byteseq<Alloc>::delete_chunks() noexcept {
    chunk_t* chunk = head_->next;
    while (chunk != head_) {
        chunk_t* next = chunk->next;
        chunk_t::dealloc(*this, chunk);
        chunk = next;
    }
}

template<typename Alloc>
void basic_byteseq<Alloc>::clear_and_reserve(std::size_t capacity) {
    if (head_) {
        delete_chunks();
        size_ = 0;
        // delete chunks excepts of the last
        if (head_->capacity() < capacity) {
            // create new head buffer
            chunk_t::dealloc(*this, head_);
            head_ = nullptr;
            create_head(capacity);
        } else {  // reuse head buffer
            dllist_make_cycle(head_);
            head_->endp = head_->data();
        }
    } else if (capacity) {
        create_head(capacity);
    }
}

template<typename Alloc>
auto basic_byteseq<Alloc>::chunk_t::alloc(alloc_type& al, std::size_t capacity) -> chunk_t* {
    const std::size_t alloc_sz = get_alloc_sz(capacity);
    chunk_t* chunk = reinterpret_cast<chunk_t*>(alloc_traits::allocate(al, alloc_sz));
    chunk->boundary = chunk->data() + alloc_sz * sizeof(typename alloc_traits::value_type) -
                      offsetof(chunk_t, data_buf);
    assert(chunk->capacity() >= capacity && get_alloc_sz(chunk->capacity()) == alloc_sz);
    return chunk;
}

template<typename Alloc>
void basic_byteseq<Alloc>::create_head(std::size_t capacity) {
    if (capacity > chunk_t::max_size(*this)) { report_too_much_to_allocate_error(); }
    head_ = chunk_t::alloc(*this, capacity);
    dllist_make_cycle(head_);
    head_->endp = head_->data();
}

template<typename Alloc>
void basic_byteseq<Alloc>::create_head_chunk() {
    head_ = chunk_t::alloc(*this, min_chunk_size);
    dllist_make_cycle(head_);
    head_->endp = head_->data();
}

template<typename Alloc>
void basic_byteseq<Alloc>::create_next_chunk() {
    size_ += head_->avail();
    head_->endp = head_->boundary;
    chunk_t* chunk = chunk_t::alloc(*this, std::max<std::size_t>(size_ >> 1, min_chunk_size));
    dllist_insert_after(head_, chunk);
    chunk->endp = chunk->data();
    head_ = chunk;
}

}  // namespace uxs

#define UXS_IO_BYTESEQ_INSTANTIATE_IMPLEMENTATION(alloc_type) template class uxs::basic_byteseq<alloc_type>
