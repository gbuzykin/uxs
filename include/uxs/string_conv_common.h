#pragma once

#include "membuffer.h"
#include "string_utf.h"

#include <locale>

namespace uxs {

enum class sconv_errc { ok = 0, out_of_range, invalid, empty };

template<typename CharT>
struct from_chars_result {
    const CharT* ptr;
    sconv_errc ec;
    explicit UXS_CONSTEXPR operator bool() const noexcept { return ec == sconv_errc::ok; }
    friend UXS_CONSTEXPR bool operator==(const from_chars_result& lhs, const from_chars_result& rhs) noexcept {
        return lhs.ptr == rhs.ptr && lhs.ec == rhs.ec;
    }
    friend UXS_CONSTEXPR bool operator!=(const from_chars_result& lhs, const from_chars_result& rhs) noexcept {
        return !(lhs == rhs);
    }
};

struct from_string_result {
    std::size_t count;
    sconv_errc ec;
    explicit UXS_CONSTEXPR operator bool() const noexcept { return ec == sconv_errc::ok; }
    friend UXS_CONSTEXPR bool operator==(const from_string_result& lhs, const from_string_result& rhs) noexcept {
        return lhs.count == rhs.count && lhs.ec == rhs.ec;
    }
    friend UXS_CONSTEXPR bool operator!=(const from_string_result& lhs, const from_string_result& rhs) noexcept {
        return !(lhs == rhs);
    }
};

enum class fmt_flags : unsigned {
    none = 0,
    dec,
    bin,
    oct,
    hex,
    base_field = est::genmask(2, 0),
    uppercase = est::bit(3),
    fixed = 1 * est::bit(4),
    scientific = 2 * est::bit(4),
    general = 3 * est::bit(4),
    float_field = est::genmask(5, 4),
    sign_neg = 1 * est::bit(6),
    sign_pos = 2 * est::bit(6),
    sign_align = 3 * est::bit(6),
    sign_field = est::genmask(7, 6),
    left = 1 * est::bit(8),
    right = 2 * est::bit(8),
    internal = 3 * est::bit(8),
    adjust_field = est::genmask(9, 8),
    leading_zeroes = est::bit(10),
    alternate = est::bit(11),
    localize = est::bit(12),
    debug_format = est::bit(13),
    mandatory_frac = est::bit(14),
};
UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM(fmt_flags);

struct fmt_opts {
    fmt_flags flags = fmt_flags::none;
    int prec = -1;
    unsigned width = 0;
    std::uint8_t fill = ' ';
    UXS_CONSTEXPR fmt_opts() noexcept = default;
    explicit UXS_CONSTEXPR fmt_opts(fmt_flags flags) noexcept : flags(flags) {}
    explicit UXS_CONSTEXPR fmt_opts(fmt_flags flags, int prec) noexcept : flags(flags), prec(prec) {}
    explicit UXS_CONSTEXPR fmt_opts(fmt_flags flags, int prec, unsigned width) noexcept
        : flags(flags), prec(prec), width(width) {}
    explicit UXS_CONSTEXPR fmt_opts(fmt_flags flags, int prec, unsigned width, int fill) noexcept
        : flags(flags), prec(prec), width(width), fill(fill) {}
};

class locale_ref {
 public:
    locale_ref() noexcept = default;
    explicit locale_ref(const std::locale& loc) noexcept : ref_(&loc) {}
    explicit operator bool() const noexcept { return ref_ != nullptr; }
    std::locale operator*() const noexcept { return ref_ != nullptr ? *ref_ : std::locale(); }

 private:
    const std::locale* ref_ = nullptr;
};

// --------------------------

template<typename Ty, typename CharT = char, typename = void>
struct from_string_impl;

template<typename Ty, typename CharT = char, typename = void>
struct is_from_string_convertible : std::false_type {};
template<typename Ty, typename CharT>
struct is_from_string_convertible<
    Ty, CharT,
    std::enable_if_t<
        std::is_same<decltype(std::declval<const from_string_impl<Ty, CharT>&>()(nullptr, nullptr, std::declval<Ty&>())),
                     from_chars_result<CharT>>::value>> : std::true_type {};

#if __cplusplus >= 201402L
template<typename Ty, typename CharT = char>
constexpr bool is_from_string_convertible_v = is_from_string_convertible<Ty, CharT>::value;
#endif  // __cplusplus >= 201402L
#if __cplusplus >= 202002L && defined(__cpp_concepts)
template<typename Ty, typename CharT = char>
concept from_string_convertible = is_from_string_convertible_v<Ty, CharT>;
#endif  // cpp_concepts

// --------------------------

template<typename Ty, typename CharT = char, typename = void>
struct to_string_impl;

namespace detail {
template<typename Ty, typename StrTy, typename... Args>
struct to_string_convertible_impl {
    template<typename U>
    static auto test(U* out)
        -> est::always_true<decltype(std::declval<const to_string_impl<Ty, typename StrTy::value_type>&>()(
            *out, std::declval<const Ty&>(), std::declval<const Args&>()...))>;
    template<typename U>
    static std::false_type test(...);
    using type = decltype(test<StrTy>(nullptr));
};
}  // namespace detail

template<typename Ty, typename CharT = char, typename... Args>
struct is_to_string_convertible : detail::to_string_convertible_impl<Ty, basic_membuffer<CharT>, Args...>::type {};
#if __cplusplus >= 201402L
template<typename Ty, typename CharT = char>
constexpr bool is_to_string_convertible_v = is_to_string_convertible<Ty, CharT>::value;
#endif  // __cplusplus >= 201402L
#if __cplusplus >= 202002L && defined(__cpp_concepts)
template<typename Ty, typename CharT = char>
concept to_string_convertible = is_to_string_convertible_v<Ty, CharT>;
#endif  // cpp_concepts

// --------------------------

template<typename StrTy, typename PrintFn>
void append_adjusted(StrTy& out, PrintFn&& fn, std::size_t len, fmt_opts opts, bool prefer_right = false) {
    if (len >= opts.width) {
        fn(out);
        return;
    }
    unsigned left = static_cast<unsigned>(opts.width - len);
    unsigned right = left;
    switch (opts.flags & fmt_flags::adjust_field) {
        case fmt_flags::left: left = 0; break;
        case fmt_flags::right: right = 0; break;
        case fmt_flags::internal: {
            left >>= 1;
            right -= left;
        } break;
        default: {
            if (prefer_right) {
                right = 0;
            } else {
                left = 0;
            }
        } break;
    }
    out.append(left, opts.fill);
    fn(out);
    out.append(right, opts.fill);
}

template<typename StrTy, typename Range>
void append_formatted_string(StrTy& out, const Range& s, fmt_opts opts) {
    using char_type = typename StrTy::value_type;
    const std::size_t max_width = opts.prec >= 0 ? opts.prec : std::numeric_limits<std::size_t>::max();
    if (!(opts.flags & fmt_flags::debug_format)) {
        std::size_t width = 0;
        auto first = std::begin(s);
        auto last = std::end(s);
        if (opts.prec >= 0 || opts.width > 0) {
            auto limit = first;
            while (limit != last) {
                std::uint32_t code = 0;
                const auto next = utf_codec<est::range_element_t<Range>>{}.decode(limit, last, code).iter;
                const unsigned w = get_utf_printable_width(code);
                if (max_width - width < w) { break; }
                width += w;
                limit = next;
            }
            last = limit;
        }
        const auto fn = [first, last](StrTy& out) { utf_string_adapter<char_type>{}.append(out, first, last); };
        append_adjusted(out, fn, width, opts);
    } else if (opts.width == 0) {
        append_escaped_string(out, std::begin(s), std::end(s), '\"', max_width);
    } else {
        basic_dynbuffer<char_type> buf;
        const std::size_t width = append_escaped_string(buf, std::begin(s), std::end(s), '\"', max_width);
        const auto fn = [&buf](StrTy& out) { out.append(buf.data(), buf.size()); };
        append_adjusted(out, fn, width, opts);
    }
}

}  // namespace uxs
