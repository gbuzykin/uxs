#pragma once

#include "iobuf.h"

namespace uxs {

template<typename CharT, typename Alloc = std::allocator<CharT>>
class basic_oflatbuf : protected std::allocator_traits<Alloc>::template rebind_alloc<CharT>, public basic_iobuf<CharT> {
 protected:
    using alloc_type = typename std::allocator_traits<Alloc>::template rebind_alloc<CharT>;
    using alloc_traits = std::allocator_traits<alloc_type>;

 public:
    using char_type = typename basic_iobuf<CharT>::char_type;
    using traits_type = typename basic_iobuf<CharT>::traits_type;
    using size_type = typename basic_iobuf<CharT>::size_type;
    using pos_type = typename basic_iobuf<CharT>::pos_type;
    using off_type = typename basic_iobuf<CharT>::off_type;
    using allocator_type = Alloc;

    basic_oflatbuf() noexcept(std::is_nothrow_default_constructible<Alloc>::value)
        : alloc_type(), basic_iobuf<CharT>(iomode::out) {}
    explicit basic_oflatbuf(const Alloc& al) noexcept : alloc_type(al), basic_iobuf<CharT>(iomode::out) {}
    UXS_EXPORT ~basic_oflatbuf() override;
    UXS_EXPORT basic_oflatbuf(basic_oflatbuf&& other) noexcept;
    UXS_EXPORT basic_oflatbuf& operator=(basic_oflatbuf&& other) noexcept;

    const char_type* data() const noexcept { return this->first(); }
    size_type size() const noexcept { return std::max(size_, this->pos()); }
    est::span<const char_type> view() const noexcept { return est::as_span(this->first(), size()); }
    allocator_type get_allocator() const noexcept { return allocator_type(static_cast<const alloc_type&>(*this)); }
    size_type max_size() const noexcept { return alloc_traits::max_size(*this); }
    UXS_EXPORT void reserve(size_type count);

 protected:
    UXS_EXPORT int overflow() override;
    UXS_EXPORT int sync() override;
    UXS_EXPORT int truncate_impl() override;
    UXS_EXPORT pos_type seek_impl(off_type off, seekdir dir) override;

 private:
    enum : unsigned {
#if UXS_DEBUG_REDUCED_BUFFERS != 0
        min_buf_size = 7,
#else   // UXS_DEBUG_REDUCED_BUFFERS != 0
        min_buf_size = 512 / sizeof(char_type),
#endif  // UXS_DEBUG_REDUCED_BUFFERS != 0
    };

    size_type size_ = 0;

    UXS_EXPORT void grow(size_type extra);
};

#define UXS_DECLARE_TYPE_ALIASES(type, prefix) using prefix##oflatbuf = basic_oflatbuf<type>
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
