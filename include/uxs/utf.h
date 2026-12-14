#pragma once

#include "utility.h"  // IWYU pragma: keep

namespace uxs {

enum class utf_errc { wellformed = 0, invalid, empty };

template<typename InputIt>
struct from_utf_result {
    InputIt iter;
    utf_errc ec;
    explicit UXS_CONSTEXPR operator bool() const noexcept { return ec == utf_errc::wellformed; }
};

template<typename OutputIt>
struct to_utf_result {
    OutputIt out;
    unsigned count;
};

constexpr bool is_utf_surrogate(std::uint32_t code) { return (code & ~0x7ff) == 0xd800; }
constexpr bool is_utf_lower_surrogate(std::uint32_t code) { return (code & ~0x3ff) == 0xd800; }
constexpr bool is_utf_upper_surrogate(std::uint32_t code) { return (code & ~0x3ff) == 0xdc00; }
constexpr std::uint32_t combine_utf_surrogate_code(std::uint32_t lower, std::uint32_t upper) {
    return 0x10000 + (((lower & 0x3ff) << 10) | (upper & 0x3ff));
}

template<typename Ty, typename = std::enable_if_t<std::is_integral<Ty>::value>>
UXS_CONSTEXPR bool is_utf_wellformed(Ty code) {
    return static_cast<typename std::make_unsigned<Ty>::type>(code) < 0x110000 &&
           !is_utf_surrogate(static_cast<typename std::make_unsigned<Ty>::type>(code));
}

UXS_CONSTEXPR unsigned count_utf8(std::uint32_t code) {
    if (code < 0x80) { return 1; }
    if (code < 0x800) { return 2; }
    return code < 0x10000 || code >= 0x110000 ? 3 : 4;
}

UXS_CONSTEXPR unsigned count_utf16(std::uint32_t code) { return code < 0x10000 || code >= 0x110000 ? 1 : 2; }

template<typename InputIt>
UXS_CONSTEXPR from_utf_result<InputIt> from_utf8(InputIt first, InputIt last, std::uint32_t& code) {
    if (first == last) { return {first, utf_errc::empty}; }
    using unsigned_ty = typename std::make_unsigned<std::remove_cvref_t<decltype(*first)>>::type;
    unsigned_ty ch0 = static_cast<unsigned_ty>(*first);  // NOLINT(bugprone-signed-char-misuse)
    ++first;
    code = ch0;
    if (ch0 < 0x80) { return {first, utf_errc::wellformed}; }
    unsigned count = 1;
    if ((ch0 & 0xe0) == 0xc0) {
        ch0 &= 0x1f;
    } else if ((ch0 & 0xf0) == 0xe0) {
        count = 2;
        ch0 &= 0xf;
    } else if ((ch0 & 0xf8) == 0xf0) {
        count = 3;
        ch0 &= 0x7;
    } else {
        return {first, utf_errc::invalid};
    }
    std::uint32_t result = ch0;
    const auto first0 = first;
    do {
        if (first == last) { return {first0, utf_errc::invalid}; }
        const unsigned_ty ch = static_cast<unsigned_ty>(*first);  // NOLINT(bugprone-signed-char-misuse)
        if ((ch & 0xc0) != 0x80) { return {first0, utf_errc::invalid}; }
        result = (result << 6) | (ch & 0x3f);
        ++first;
        --count;
    } while (count > 0);
    if (!is_utf_wellformed(result)) { return {first0, utf_errc::invalid}; }
    code = result;
    return {first, utf_errc::wellformed};
}

template<typename OutputIt>
UXS_CONSTEXPR to_utf_result<OutputIt> to_utf8(std::uint32_t code, OutputIt out) {
    unsigned count = 1;
    std::uint8_t ch[4] = {};
    if (code < 0x80) {
        ch[0] = static_cast<std::uint8_t>(code);
    } else if (is_utf_wellformed(code)) {
        ch[0] = 0x80 | static_cast<std::uint8_t>(code & 0x3f);
        code >>= 6;
        if (code < 0x20) {
            count = 2;
            ch[1] = 0xc0 | static_cast<std::uint8_t>(code);
        } else {
            ch[1] = 0x80 | static_cast<std::uint8_t>(code & 0x3f);
            code >>= 6;
            if (code < 0x10) {
                count = 3;
                ch[2] = 0xe0 | static_cast<std::uint8_t>(code);
            } else {
                count = 4;
                ch[2] = 0x80 | static_cast<std::uint8_t>(code & 0x3f);
                ch[3] = 0xf0 | static_cast<std::uint8_t>(code >> 6);
            }
        }
    } else {
        count = 3;
        ch[0] = 0xbd;
        ch[1] = 0xbf;
        ch[2] = 0xef;
    }
    const unsigned n_written = count;
    do {
        --count;
        *out = ch[count];
        ++out;
    } while (count > 0);
    return {std::move(out), n_written};
}

template<typename InputIt>
UXS_CONSTEXPR from_utf_result<InputIt> from_utf16(InputIt first, InputIt last, std::uint32_t& code) {
    if (first == last) { return {first, utf_errc::empty}; }
    using unsigned_ty = typename std::make_unsigned<std::remove_cvref_t<decltype(*first)>>::type;
    const unsigned_ty lower = static_cast<unsigned_ty>(*first);  // NOLINT(bugprone-signed-char-misuse)
    ++first;
    code = lower;
    if (!is_utf_surrogate(lower)) { return {first, utf_errc::wellformed}; }
    if (first == last) { return {first, utf_errc::invalid}; }
    const unsigned_ty upper = static_cast<unsigned_ty>(*first);  // NOLINT(bugprone-signed-char-misuse)
    if (!is_utf_lower_surrogate(lower) || !is_utf_upper_surrogate(upper)) { return {first, utf_errc::invalid}; }
    code = combine_utf_surrogate_code(lower, upper);
    ++first;
    return {first, utf_errc::wellformed};
}

template<typename OutputIt>
UXS_CONSTEXPR to_utf_result<OutputIt> to_utf16(std::uint32_t code, OutputIt out) {
    unsigned count = 1;
    std::uint16_t parts[2] = {};
    if (!is_utf_wellformed(code)) {
        parts[0] = 0xfffd;
    } else if (code < 0x10000) {
        parts[0] = static_cast<std::uint16_t>(code);
    } else {
        count = 2;
        code -= 0x10000;
        parts[0] = 0xdc00 | static_cast<std::uint16_t>(code & 0x3ff);
        parts[1] = 0xd800 | static_cast<std::uint16_t>(code >> 10);
    }
    const unsigned n_written = count;
    do {
        --count;
        *out = parts[count];
        ++out;
    } while (count > 0);
    return {std::move(out), n_written};
}

template<typename InputIt>
UXS_CONSTEXPR from_utf_result<InputIt> from_utf32(InputIt first, InputIt last, std::uint32_t& code) {
    if (first == last) { return {first, utf_errc::empty}; }
    using unsigned_ty = typename std::make_unsigned<std::remove_cvref_t<decltype(*first)>>::type;
    code = static_cast<unsigned_ty>(*first);  // NOLINT(bugprone-signed-char-misuse)
    ++first;
    return {first, is_utf_wellformed(code) ? utf_errc::wellformed : utf_errc::invalid};
}

template<typename OutputIt>
UXS_CONSTEXPR to_utf_result<OutputIt> to_utf32(std::uint32_t code, OutputIt out) {
    *out = is_utf_wellformed(code) ? code : 0xfffd;
    ++out;
    return {std::move(out), 1};
}

template<typename CharT>
struct utf_codec;

template<>
struct utf_codec<char> {
    enum : unsigned { max_code_length = 4 };
    template<typename InputIt>
    UXS_CONSTEXPR from_utf_result<InputIt> decode(InputIt first, InputIt last, std::uint32_t& code) const {
        return from_utf8(first, last, code);
    }
    template<typename OutputIt>
    UXS_CONSTEXPR to_utf_result<OutputIt> encode(std::uint32_t code, OutputIt out) const {
        return to_utf8(code, std::move(out));
    }
    UXS_CONSTEXPR unsigned count(std::uint32_t code) const { return count_utf8(code); }
};

template<>
struct utf_codec<char16_t> {
    enum : unsigned { max_code_length = 2 };
    template<typename InputIt>
    UXS_CONSTEXPR from_utf_result<InputIt> decode(InputIt first, InputIt last, std::uint32_t& code) const {
        return from_utf16(first, last, code);
    }
    template<typename OutputIt>
    UXS_CONSTEXPR to_utf_result<OutputIt> encode(std::uint32_t code, OutputIt out) const {
        return to_utf16(code, std::move(out));
    }
    UXS_CONSTEXPR unsigned count(std::uint32_t code) const { return count_utf16(code); }
};

template<>
struct utf_codec<char32_t> {
    enum : unsigned { max_code_length = 1 };
    template<typename InputIt>
    UXS_CONSTEXPR from_utf_result<InputIt> decode(InputIt first, InputIt last, std::uint32_t& code) const {
        return from_utf32(first, last, code);
    }
    template<typename OutputIt>
    UXS_CONSTEXPR to_utf_result<OutputIt> encode(std::uint32_t code, OutputIt out) const {
        return to_utf32(code, std::move(out));
    }
    UXS_CONSTEXPR unsigned count(std::uint32_t /*code*/) const { return 1; }
};

#if UXS_USE_WCHAR_T != 0
template<>
struct utf_codec<wchar_t> : std::conditional_t<sizeof(wchar_t) == 2, utf_codec<char16_t>, utf_codec<char32_t>> {};
#endif  // UXS_USE_WCHAR_T != 0

#if UXS_USE_CHAR8_T != 0
template<>
struct utf_codec<char8_t> : utf_codec<char> {};
#endif  // UXS_USE_CHAR8_T != 0

UXS_EXPORT bool is_utf_printable_others(std::uint32_t code) noexcept;
UXS_EXPORT unsigned get_utf_printable_width_others(std::uint32_t code) noexcept;

inline bool is_utf_printable(std::uint32_t code) noexcept {
    return (code >= 0x20 && code < 0x80) || is_utf_printable_others(code);
}

inline unsigned get_utf_printable_width(std::uint32_t code) noexcept {
    return code < 0x1100 ? 1 : get_utf_printable_width_others(code);
}

template<typename CharT, typename InputIt>
std::size_t eval_string_printable_width(InputIt first, InputIt last) {
    std::size_t width = 0;
    while (first != last) {
        std::uint32_t code = 0;
        first = utf_codec<CharT>{}.decode(first, last, code).iter;
        width += get_utf_printable_width(code);
    }
    return width;
}

}  // namespace uxs
