#pragma once

#include "iobuf.h"
#include "iodevice.h"

#include "uxs/raw_ptr.h"

namespace uxs {

template<typename CharT, typename Alloc = std::allocator<CharT>>
class basic_devbuf : protected std::allocator_traits<Alloc>::template rebind_alloc<std::max_align_t>,
                     public basic_iobuf<CharT> {
 protected:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<std::max_align_t>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    using char_type = typename basic_iobuf<CharT>::char_type;
    using traits_type = typename basic_iobuf<CharT>::traits_type;
    using size_type = typename basic_iobuf<CharT>::size_type;
    using int_type = typename basic_iobuf<CharT>::int_type;
    using pos_type = typename basic_iobuf<CharT>::pos_type;
    using off_type = typename basic_iobuf<CharT>::off_type;
    using allocator_type = Alloc;

    explicit basic_devbuf(iodevice& dev) noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : alloc_type(), basic_iobuf<CharT>(iomode::none, iostate_bits::fail), dev_(&dev) {}
    basic_devbuf(iodevice& dev, const Alloc& al) noexcept
        : alloc_type(al), basic_iobuf<CharT>(iomode::none, iostate_bits::fail), dev_(&dev) {}
    basic_devbuf(iodevice& dev, iomode mode, const Alloc& al = Alloc()) : alloc_type(al), dev_(&dev) { initbuf(mode); }
    basic_devbuf(iodevice& dev, iomode mode, size_type bufsz, const Alloc& al = Alloc()) : alloc_type(al), dev_(&dev) {
        initbuf(mode, bufsz);
    }
    UXS_EXPORT ~basic_devbuf() override;
    UXS_EXPORT basic_devbuf(basic_devbuf&& other) noexcept;
    UXS_EXPORT basic_devbuf& operator=(basic_devbuf&& other) noexcept;

    iodevice* dev() const noexcept { return dev_.get(); }
    basic_iobuf<CharT>* tie() const noexcept { return tie_buf_.get(); }
    void settie(basic_iobuf<CharT>* tie) noexcept { tie_buf_ = tie; }

    UXS_EXPORT void initbuf(iomode mode, size_type bufsz = 0);
    UXS_EXPORT void freebuf() noexcept;
    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }

 protected:
    UXS_EXPORT int underflow() override;
    UXS_EXPORT int overflow() override;
    UXS_EXPORT int sync() override;
    UXS_EXPORT int truncate_impl() override;
    UXS_EXPORT pos_type seek_impl(off_type off, seekdir dir) override;

    void setdev(iodevice* dev) { dev_ = dev; }

 private:
    enum : unsigned {
#if UXS_DEBUG_REDUCED_BUFFERS != 0
        min_buf_size = 15,
        cr_reserve_ratio = 7,
#else   // UXS_DEBUG_REDUCED_BUFFERS != 0
        min_buf_size = 16384 / sizeof(char_type),
        cr_reserve_ratio = 16,
#endif  // UXS_DEBUG_REDUCED_BUFFERS != 0
        max_buf_size = 1024 * 1024 * 1024 / sizeof(char_type),
    };

    struct flexbuf_t;
    raw_ptr<iodevice> dev_;
    raw_ptr<flexbuf_t> buf_{nullptr};
    raw_ptr<basic_iobuf<char_type>> tie_buf_{nullptr};

    UXS_EXPORT const char_type* find_end_of_ctrl_esc(const char_type* first, const char_type* last) noexcept;
    UXS_EXPORT int write_buf(const void* data, std::size_t sz);
    UXS_EXPORT int read_buf(void* data, std::size_t sz, std::size_t& n_read);
    UXS_EXPORT int flush_compressed_buf();
    UXS_EXPORT int write_compressed(const void* data, std::size_t sz);
    UXS_EXPORT void finish_compressed();
    UXS_EXPORT int read_compressed(void* data, std::size_t sz, std::size_t& n_read);
    UXS_EXPORT void parse_ctrl_esc(const char_type* first, const char_type* last);
    UXS_EXPORT int flush_buffer();
    UXS_EXPORT std::size_t remove_crlf(char_type* dst, std::size_t count) noexcept;
};

#define UXS_DECLARE_TYPE_ALIASES(type, prefix) using prefix##devbuf = basic_devbuf<type>
UXS_DECLARE_TYPE_ALIASES(char, );
#if UXS_USE_WCHAR_T != 0
UXS_DECLARE_TYPE_ALIASES(wchar_t, w);
#endif  // UXS_USE_WCHAR_T != 0
#if UXS_USE_CHAR8_T != 0
UXS_DECLARE_TYPE_ALIASES(char8_t, u8);
#endif  // UXS_USE_CHAR8_T != 0
UXS_DECLARE_TYPE_ALIASES(char16_t, u16);
UXS_DECLARE_TYPE_ALIASES(char32_t, u32);
UXS_DECLARE_TYPE_ALIASES(std::uint8_t, b);
#undef UXS_DECLARE_TYPE_ALIASES

}  // namespace uxs
