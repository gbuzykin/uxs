#pragma once

#include "raw_ptr.h"
#include "span.h"

#include <cstdint>

namespace uxs {

template<typename Alloc>
class basic_byteseqdev;

template<typename Alloc>
class basic_byteseq : protected std::allocator_traits<Alloc>::template rebind_alloc<std::max_align_t> {
 private:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::max_align_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;

    struct chunk_t {
        chunk_t* next;
        chunk_t* prev;
        std::uint8_t* endp;
        std::uint8_t* boundary;
        alignas(std::alignment_of<std::max_align_t>::value) std::uint8_t data_buf[1];

        const std::uint8_t* data() const noexcept { return data_buf; }
        std::uint8_t* data() noexcept { return data_buf; }

        std::size_t size() const noexcept { return static_cast<std::size_t>(endp - data()); }
        std::size_t capacity() const noexcept { return static_cast<std::size_t>(boundary - data()); }
        std::size_t avail() const noexcept { return static_cast<std::size_t>(boundary - endp); }

        static std::size_t max_size(const alloc_type& al) noexcept {
            return alloc_traits::max_size(al) * sizeof(typename alloc_traits::value_type) - offsetof(chunk_t, data_buf);
        }
        static std::size_t get_alloc_sz(std::size_t capacity) noexcept {
            return (offsetof(chunk_t, data_buf) + capacity + sizeof(typename alloc_traits::value_type) - 1) /
                   sizeof(typename alloc_traits::value_type);
        }
        static std::size_t get_actual_capacity(std::size_t alloc_sz) noexcept {
            return alloc_sz * sizeof(typename alloc_traits::value_type) - offsetof(chunk_t, data_buf);
        }

        static raw_ptr<chunk_t> alloc(alloc_type& al, std::size_t capacity);
        static void dealloc(alloc_type& al, raw_ptr<chunk_t> chunk) noexcept {
            alloc_traits::deallocate(al, reinterpret_cast<typename alloc_traits::value_type*>(chunk.get()),
                                     get_alloc_sz(chunk->capacity()));
        }
    };

    using chunk_ptr = raw_ptr<chunk_t>;

 public:
    using allocator_type = Alloc;

    basic_byteseq() noexcept(std::is_nothrow_default_constructible<Alloc>::value) : alloc_type() {}
    explicit basic_byteseq(est::span<const std::uint8_t> v) : alloc_type() { assign(v); }
    explicit basic_byteseq(const Alloc& al) noexcept : alloc_type(al) {}
    basic_byteseq(const Alloc& al, est::span<const std::uint8_t> v) : alloc_type(al) { assign(v); }

    ~basic_byteseq() {
        if (head_) { tidy(); }
    }

    basic_byteseq(const basic_byteseq& other) : alloc_type(static_cast<const alloc_type&>(other)) { assign(other); }

    basic_byteseq(basic_byteseq&& other) noexcept
        : alloc_type(std::move(static_cast<alloc_type&>(other))), size_(other.size_), head_(other.head_) {
        other.size_ = 0;
        other.head_ = nullptr;
    }

    basic_byteseq& operator=(const basic_byteseq& other) {
        if (&other == this) { return *this; }
        assign(other);
        return *this;
    }

    basic_byteseq& operator=(basic_byteseq&& other) noexcept {
        if (&other == this) { return *this; }
        if (head_) { tidy(); }
        alloc_type::operator=(std::move(static_cast<alloc_type&>(other)));
        size_ = other.size_;
        head_ = other.head_;
        other.size_ = 0;
        other.head_ = nullptr;
        return *this;
    }

    bool empty() const noexcept { return size_ == 0; }
    std::size_t size() const noexcept { return size_; }
    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }

    UXS_EXPORT void clear() noexcept;
    UXS_EXPORT std::uint32_t calc_crc32() const noexcept;

    void swap(basic_byteseq& other) noexcept {
        if (&other == this) { return; }
        std::swap(static_cast<alloc_type&>(*this), static_cast<alloc_type&>(other));
        std::swap(size_, other.size_);
        std::swap(head_, other.head_);
    }

    template<typename FillFn>
    void assign(std::size_t max_size, FillFn&& fn) {
        clear_and_reserve(max_size);
        if (head_) {
            size_ = fn(est::as_span(head_->data(), max_size));
            head_->endp = head_->data() + size_;
        }
    }

    template<typename ScanFn>
    void scan(std::size_t count, ScanFn&& fn) const {
        if (size_ == 0 || count == 0) { return; }
        chunk_t* chunk = head_->next;
        do {
            const std::size_t chunk_sz = chunk->size() < count ? chunk->size() : count;
            fn(est::as_span(chunk->data(), chunk_sz));
            count -= chunk_sz;
            chunk = chunk->next;
        } while (count != 0 && chunk != head_->next);
    }

    UXS_EXPORT void assign(est::span<const std::uint8_t> v);
    UXS_EXPORT void copy_to_flat(est::span<std::uint8_t> dst) const;

    UXS_EXPORT void resize(std::size_t count);
    UXS_NODISCARD UXS_EXPORT basic_byteseq make_compressed(unsigned level = 0) const;
    UXS_NODISCARD UXS_EXPORT basic_byteseq make_uncompressed() const;
    UXS_EXPORT bool compress(unsigned level = 0);
    UXS_EXPORT bool uncompress();

 private:
    friend class basic_byteseqdev<Alloc>;

    enum : std::size_t {
        min_chunk_size = 0x100000,
        max_avail_count = 0x40000000,
    };

    std::size_t size_ = 0;
    chunk_ptr head_{nullptr};

    UXS_EXPORT void assign(const basic_byteseq& other);
    UXS_EXPORT void tidy() noexcept;
    UXS_EXPORT void delete_chunks() noexcept;
    UXS_EXPORT void clear_and_reserve(std::size_t capacity);
    UXS_EXPORT void create_head(std::size_t capacity);
    UXS_EXPORT void create_head_chunk();
    UXS_EXPORT void create_next_chunk();
};

using byteseq = basic_byteseq<std::allocator<std::uint8_t>>;

}  // namespace uxs

namespace std {
template<typename Alloc>
void swap(uxs::basic_byteseq<Alloc>& v1, uxs::basic_byteseq<Alloc>& v2) noexcept {
    v1.swap(v2);
}
}  // namespace std
