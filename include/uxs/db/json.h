#pragma once

#include "value.h"

#include "uxs/dynarray.h"
#include "uxs/io/iflatbuf.h"
#include "uxs/io/iomembuffer.h"
#include "uxs/string_conv_common.h"

namespace uxs {
namespace db {
namespace json {

enum class token_t {
    eof = '\0',
    array = '[',
    array_close = ']',
    object = '{',
    object_close = '}',
    comma = ',',
    colon = ':',
    wide_char = 256,
    null_value,
    true_value,
    false_value,
    integral_number,
    negative_integral_number,
    floating_point_number,
    string,
};

enum class parse_step { into = 0, over, stop };

struct json_fmt_opts {
    std::uint8_t object_ws_char = ' ';
    std::uint8_t array_ws_char = ' ';
    std::uint8_t indent_char = ' ';
    unsigned indent_size = 2;
};

class UXS_EXPORT_ALL_STUFF_FOR_GNUC json_error : public std::runtime_error {
 public:
    UXS_EXPORT explicit json_error(const char* message);
    UXS_EXPORT explicit json_error(const std::string& message);
    UXS_EXPORT const char* what() const noexcept override;
};

namespace detail {
template<typename CharT>
struct lexer {
    using string_view_type = std::basic_string_view<CharT>;
    basic_ibuf<CharT>& in;
    unsigned ln = 1;
    basic_dynbuffer<CharT> stash;
    explicit lexer(basic_ibuf<CharT>& in) : in(in) {}
    UXS_EXPORT token_t lex(string_view_type& lval);
};

[[noreturn]] UXS_EXPORT void report_error(unsigned ln, const char* message);
}  // namespace detail

template<typename CharT, typename ValueFn, typename ArrItemFn, typename ObjItemFn, typename PopFn>
void parse(basic_ibuf<CharT>& in, ValueFn&& value_fn, ArrItemFn&& arr_item_fn, ObjItemFn&& obj_item_fn, PopFn&& pop_fn) {
    using string_view_type = std::basic_string_view<CharT>;
    detail::lexer<CharT> lexer(in);
    dynarray<token_t, 64> stack;

    const auto value_checked_fn = [&lexer, &value_fn](token_t tt, string_view_type sval) -> parse_step {
        if (tt >= token_t::null_value || tt == token_t::array || tt == token_t::object) { return value_fn(tt, sval); }
        detail::report_error(lexer.ln, "invalid value or unexpected character");
    };

    string_view_type lval;
    auto current_tt = lexer.lex(lval);
    if (value_checked_fn(current_tt, lval) != parse_step::into) { return; }
    if (current_tt >= token_t::null_value) { return; }

    bool comma = false;

    stack.push_back(token_t::eof);

loop:
    auto tt = lexer.lex(lval);
    if (current_tt == token_t::array) {
        if (comma || tt != token_t::array_close) {
            while (true) {
                arr_item_fn();
                const auto ret = value_checked_fn(tt, lval);
                if (ret == parse_step::into) {
                    if (tt < token_t::null_value) {
                        stack.push_back(token_t::array);
                        current_tt = tt;
                        comma = false;
                        goto loop;
                    }
                } else if (ret == parse_step::stop) {
                    return;
                }
                tt = lexer.lex(lval);
                if (tt == token_t::array_close) { break; }
                if (tt != token_t::comma) { detail::report_error(lexer.ln, "expected `,` or `]`"); }
                tt = lexer.lex(lval);
            }
        }
    } else if (comma || tt != token_t::object_close) {
        while (true) {
            if (tt != token_t::string) { detail::report_error(lexer.ln, "expected valid string"); }
            obj_item_fn(lval);
            if (lexer.lex(lval) != token_t::colon) { detail::report_error(lexer.ln, "expected `:`"); }
            tt = lexer.lex(lval);
            const auto ret = value_checked_fn(tt, lval);
            if (ret == parse_step::into) {
                if (tt < token_t::null_value) {
                    stack.push_back(token_t::object);
                    current_tt = tt;
                    comma = false;
                    goto loop;
                }
            } else if (ret == parse_step::stop) {
                return;
            }
            tt = lexer.lex(lval);
            if (tt == token_t::object_close) { break; }
            if (tt != token_t::comma) { detail::report_error(lexer.ln, "expected `,` or `}`"); }
            tt = lexer.lex(lval);
        }
    }

    while (true) {
        const auto parent_tt = stack.back();
        pop_fn(current_tt, parent_tt);
        if (parent_tt == token_t::eof) { return; }
        current_tt = parent_tt;
        stack.pop_back();
        tt = lexer.lex(lval);
        if (current_tt == token_t::array ? (tt != token_t::array_close) : (tt != token_t::object_close)) {
            if (tt != token_t::comma) { detail::report_error(lexer.ln, "expected `,`, `]`, or `}`"); }
            comma = true;
            goto loop;
        }
    }
}

template<typename CharT = char, typename Alloc = std::allocator<CharT>, typename InCharT>
UXS_EXPORT basic_value<CharT, Alloc> parse(basic_ibuf<InCharT>& in, const Alloc& al = Alloc());

template<typename CharT = char, typename Alloc = std::allocator<CharT>, typename StrLikeTy,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
basic_value<CharT, Alloc> parse(const StrLikeTy& s, const Alloc& al = Alloc()) {
    basic_iflatbuf<string_char_type<StrLikeTy>> in(to_string_view(s));
    return parse<CharT, Alloc>(in, al);
}

#if __cplusplus >= 201402L
namespace literals {
#    define UXS_DB_JSON_IMPLEMENT_LITERALS(char_type) \
        inline basic_value<char_type> operator""_json(char_type const* s, std::size_t len) { \
            basic_iflatbuf<char_type> in(est::as_span(s, len)); \
            return parse<char_type>(in); \
        } \
        static_assert(true, "")
UXS_DB_JSON_IMPLEMENT_LITERALS(char);
#    if UXS_USE_WCHAR_T != 0
UXS_DB_JSON_IMPLEMENT_LITERALS(wchar_t);
#    endif  // UXS_USE_WCHAR_T != 0
#    undef UXS_DB_JSON_IMPLEMENT_LITERALS
}  // namespace literals
#endif  // __cplusplus >= 201402L

namespace detail {
template<typename OutCharT, typename CharT, typename Alloc>
UXS_EXPORT void write_impl(basic_membuffer<OutCharT>& out, const basic_value<CharT, Alloc>& val);
template<typename OutCharT, typename CharT, typename Alloc>
UXS_EXPORT void write_formatted_impl(basic_membuffer<OutCharT>& out, const basic_value<CharT, Alloc>& val,
                                     json_fmt_opts opts, unsigned indent);
}  // namespace detail

template<typename OutCharT, typename CharT, typename Alloc>
void write(basic_iobuf<OutCharT>& out, const basic_value<CharT, Alloc>& val) {
    basic_iomembuffer<OutCharT> buf(out);
    detail::write_impl(buf, val);
}

template<typename OutCharT, typename CharT, typename Alloc>
void write_formatted(basic_iobuf<OutCharT>& out, const basic_value<CharT, Alloc>& val, json_fmt_opts opts = {},
                     unsigned indent = 0) {
    basic_iomembuffer<OutCharT> buf(out);
    detail::write_formatted_impl(buf, val, opts, indent);
}

}  // namespace json
}  // namespace db

template<typename CharT, typename Alloc, typename InCharT>
struct from_string_impl<db::basic_value<CharT, Alloc>, InCharT> {
    from_chars_result<InCharT> operator()(const InCharT* first, const InCharT* last,
                                          db::basic_value<CharT, Alloc>& val) const {
        if (first == last) { return {first, sconv_errc::empty}; }
        basic_iflatbuf<InCharT> in(est::as_span(first, static_cast<std::size_t>(last - first)));
        try {
            val = db::json::parse<CharT, Alloc>(in);
            return {in.curr(), sconv_errc::ok};
        } catch (const uxs::db::json::json_error&) { return {first, sconv_errc::invalid}; }
    }
};

template<typename CharT, typename Alloc, typename OutCharT>
struct to_string_impl<db::basic_value<CharT, Alloc>, OutCharT> {
    void operator()(basic_membuffer<OutCharT>& out, const db::basic_value<CharT, Alloc>& val) const {
        db::json::detail::write_impl(out, val);
    }
    template<typename StrTy, typename = std::enable_if_t<
                                 !std::is_convertible<StrTy&, basic_membuffer<typename StrTy::value_type>&>::value>>
    void operator()(StrTy& out, const db::basic_value<CharT, Alloc>& val) const {
        basic_dynbuffer<typename StrTy::value_type> buf;
        db::json::detail::write_impl(buf, val);
        out.append(buf.data(), buf.size());
    }
};

template<typename CharT, typename Alloc, typename OutCharT>
struct format_kind<db::basic_value<CharT, Alloc>, OutCharT>
    : std::integral_constant<range_format, range_format::disabled> {};

template<typename CharT, typename Alloc, typename OutCharT>
struct formatter<db::basic_value<CharT, Alloc>, OutCharT> {
 private:
    db::json::json_fmt_opts opts_;
    bool condensed_ = false;

 public:
    template<typename ParseCtx>
    UXS_CONSTEXPR typename ParseCtx::iterator parse(ParseCtx& ctx) {
        auto it = ctx.begin();
        if (*it != ':') { return it; }
        if (++it == ctx.end()) { return it; }
        if (*it == '.') {
            const auto result = ParseCtx::parse_integral_parameter(ctx, it + 1, opts_.indent_size);
            if (!result.second) { return it; }
            it = result.first;
            if (it == ctx.end()) { return it; }
        }
        switch (*it) {
            case 't': {
                if (it + 1 == ctx.end() || (*(it + 1) != 'p' && *(it + 1) != 'P')) { return it; }
                ++it;
                opts_.indent_char = '\t';
                opts_.object_ws_char = '\n';
                if (*it == 'P') { opts_.array_ws_char = '\n'; }
            } break;
            case 'c': condensed_ = true; break;
            case 'p': opts_.object_ws_char = '\n'; break;
            case 'P': {
                opts_.object_ws_char = '\n';
                opts_.array_ws_char = '\n';
            } break;
            default: return it;
        }
        return it + 1;
    }

    template<typename FmtCtx>
    void format(FmtCtx& ctx, const db::basic_value<CharT, Alloc>& val) const {
        return condensed_ ? db::json::detail::write_impl(ctx.out(), val) :
                            db::json::detail::write_formatted_impl(ctx.out(), val, opts_, 0);
    }
};

}  // namespace uxs
