#pragma once

#include "uxs/chars.h"
#include "uxs/db/xml.h"
#include "uxs/dynarray.h"
#include "uxs/string_conv.h"

#include <cmath>

namespace uxs {
namespace db {
namespace xml {

namespace lex_detail {
#include "xml_lex_defs.h"
extern std::uint8_t symb2meta[];
extern std::int8_t Dtran[];
extern int accept[];
}  // namespace lex_detail

namespace detail {

[[noreturn]] inline void report_inf_of_nan_error() { throw xml_error("floating point number is inf of nan"); }

template<typename CharT>
std::uint32_t parse_uint32(const CharT* p, const CharT* end) noexcept {
    std::uint32_t result = static_cast<unsigned>(*p - '0');
    while (++p != end) { result = 10U * result + static_cast<unsigned>(*p - '0'); }
    return result;
}

template<typename CharT>
std::pair<std::uint64_t, bool> parse_uint64(const CharT* p, const CharT* end) noexcept {
    std::uint64_t result = static_cast<unsigned>(*p - '0');
    while (++p != end) {
        std::uint64_t result0 = result;
        result = 10U * result + static_cast<unsigned>(*p - '0');
        if (result < result0) { return {0, false}; }
    }
    return {result, true};
}

template<typename CharT>
bool is_equal_to_string_nocase(std::basic_string_view<CharT> s, std::basic_string_view<CharT> ref) {
    if (s.size() != ref.size()) { return false; }
    return std::equal(s.begin(), s.end(), ref.begin(), [](CharT l, CharT r) { return to_lower{}(l) == r; });
}

template<typename CharT>
std::int8_t get_next_state_dispatch(int state, CharT ch, std::true_type /* one byte */) noexcept {
    return lex_detail::Dtran[lex_detail::dtran_width * state + lex_detail::symb2meta[static_cast<std::uint8_t>(ch)]];
}

template<typename CharT>
std::int8_t get_next_state_dispatch(int state, CharT ch, std::false_type /* one byte */) noexcept {
    if ((ch & ~0xff) != 0) { return -1; }
    return lex_detail::Dtran[lex_detail::dtran_width * state + lex_detail::symb2meta[static_cast<std::uint8_t>(ch)]];
}

template<typename CharT, typename = std::enable_if_t<std::is_integral<CharT>::value>>
std::int8_t get_next_state(int state, CharT ch) noexcept {
    return get_next_state_dispatch(state, ch, std::bool_constant<sizeof(CharT) == 1>());
}

template<typename CharT>
lex_token_t char_to_token_dispatch(CharT ch, std::true_type /* one byte */) noexcept {
    return static_cast<lex_token_t>(static_cast<std::uint8_t>(ch));
}

template<typename CharT>
lex_token_t char_to_token_dispatch(CharT ch, std::false_type /* one byte */) noexcept {
    if ((ch & ~0xff) != 0) { return lex_token_t::wide_char; }
    return static_cast<lex_token_t>(static_cast<std::uint8_t>(ch));
}

template<typename CharT, typename = std::enable_if_t<std::is_integral<CharT>::value>>
lex_token_t char_to_token(CharT ch) noexcept {
    return char_to_token_dispatch(ch, std::bool_constant<sizeof(CharT) == 1>());
}

template<typename CharT>
CharT* normalize_string(CharT* dst, const CharT* first, const CharT* last) {
    CharT* dst0 = dst;
    for (; first != last; ++dst) {
        if (*first == '\n') {
            ++first;
            using char_tbl_t = uxs::detail::char_tbl_t;
            while (dst != dst0 && char_tbl_t::has_bits(*(dst - 1), char_tbl_t::bits::json_ws)) { --dst; }
            while (first != last && char_tbl_t::has_bits(*first, char_tbl_t::bits::json_ws)) { ++first; }
            *dst = ' ';
        } else {
            *dst = *first++;
        }
    }
    return dst;
}

template<typename CharT>
lex_token_t lexer<CharT>::lex(string_view_type& lval) {
    constexpr CharT is_not_a_string = '\0';
    CharT string_quot = is_not_a_string;
    bool need_to_normalize_string = false;

    while (in.peek() != ibuf::traits_type::eof()) {
        using char_tbl_t = uxs::detail::char_tbl_t;
        std::int8_t state = 0;

        if (string_quot == is_not_a_string) {
            const CharT* curr = in.curr();
            if (char_tbl_t::has_bits(*curr, char_tbl_t::bits::json_ws)) {  // skip whitespaces
                if (*curr == '\n') { ++ln; }
                curr = std::find_if(curr + 1, in.last(), [this](CharT ch) {
                    if (ch != '\n') { return !char_tbl_t::has_bits(ch, char_tbl_t::bits::json_ws); }
                    ++ln;
                    return false;
                });
                in.setpos(curr - in.first());
                if (in.avail() == 0) { continue; }
            }

            // process the first character
            state = get_next_state(lex_detail::sc_initial, *curr);
            if (state < 0) {  // just process a single character if it can't be recognized with analyzer
                in.advance(1);
                if (*curr != '\"' && *curr != '\'') { return char_to_token(*curr); }
                string_quot = *curr;
                continue;
            }
        } else {  // parse string
            const CharT* curr0 = in.curr();
            const CharT* curr = std::find_if(curr0, in.last(), [this, &need_to_normalize_string, string_quot](CharT ch) {
                if (ch != '\n') { return char_tbl_t::has_bits(ch, char_tbl_t::bits::xml_special) || ch == string_quot; }
                ++ln;
                need_to_normalize_string = true;
                return false;
            });

            in.setpos(curr - in.first());
            if (in.avail() == 0) {
                stash.append(curr0, curr);
                continue;
            }

            if (*curr == string_quot) {
                if (stash.empty()) {
                    lval = to_string_view(curr0, curr);
                } else {
                    stash.append(curr0, curr);
                    lval = to_string_view(stash.data(), stash.size());
                    stash.clear();  // it resets the stash, but retains the contents
                }
                if (need_to_normalize_string) {
                    stash.reserve(lval.size());
                    CharT* endp = normalize_string(stash.data(), lval.data(), lval.data() + lval.size());
                    lval = to_string_view(stash.data(), endp);
                }
                in.advance(1);
                return lex_token_t::string;
            }

            stash.append(curr0, curr);

            if (*curr != '&') { break; }

            // process '&' character
            state = get_next_state(lex_detail::sc_initial, '&');
        }

        int pat = 0;

        // accept the first character
        std::size_t llen = 1;
        const std::size_t stash_sz0 = stash.size();
        const CharT* first0 = in.curr() + 1;

        while (true) {
            const CharT* first = first0;
            for (; first != in.last(); ++first) {
                const std::int8_t next_state = get_next_state(state, *first);
                if (next_state < 0) { break; }
                state = next_state;
            }

            llen += static_cast<std::size_t>(first - first0);

            if (first != in.last() || !in) {
                pat = lex_detail::accept[state];
                if (pat <= 0) { report_error(ln, "invalid token or escape sequence"); }
                break;
            }

            // append lexeme in stash
            stash.append(in.curr(), in.last());
            in.setpos(in.capacity());
            // read more characters from input
            in.peek();
            first0 = in.curr();
        }

        const CharT* lexeme = in.curr();
        if (stash.size() == stash_sz0) {  // no stashed lexeme parts
            in.advance(llen);
        } else {
            if (llen >= stash.size() - stash_sz0) {  // concatenate full lexeme in stash
                const std::size_t len_rest = stash_sz0 + llen - stash.size();
                stash.append(in.curr(), len_rest);
                in.advance(len_rest);
            }
            lexeme = stash.endp() - llen;
            stash.setsize(stash_sz0);  // it restores stash position, but retains the contents
        }

        switch (pat) {
            // ------ entities
            case lex_detail::pat_amp: {
                if (string_quot == is_not_a_string) {
                    lval = string_literal<CharT, '&'>{}();
                    return lex_token_t::predef_entity;
                }
                stash += '&';
            } break;
            case lex_detail::pat_lt: {
                if (string_quot == is_not_a_string) {
                    lval = string_literal<CharT, '<'>{}();
                    return lex_token_t::predef_entity;
                }
                stash += '<';
            } break;
            case lex_detail::pat_gt: {
                if (string_quot == is_not_a_string) {
                    lval = string_literal<CharT, '>'>{}();
                    return lex_token_t::predef_entity;
                }
                stash += '>';
            } break;
            case lex_detail::pat_apos: {
                if (string_quot == is_not_a_string) {
                    lval = string_literal<CharT, '\''>{}();
                    return lex_token_t::predef_entity;
                }
                stash += '\'';
            } break;
            case lex_detail::pat_quot: {
                if (string_quot == is_not_a_string) {
                    lval = string_literal<CharT, '\"'>{}();
                    return lex_token_t::predef_entity;
                }
                stash += '\"';
            } break;
            case lex_detail::pat_entity: {
                if (string_quot == is_not_a_string) {
                    lval = to_string_view(lexeme + 1, llen - 2);
                    return lex_token_t::entity;
                }
                report_error(ln, "unknown entity name");
            } break;
            case lex_detail::pat_dcode:
            case lex_detail::pat_hcode: {
                std::uint32_t unicode = 0;
                if (pat == lex_detail::pat_dcode) {
                    for (const CharT ch : to_string_view(lexeme + 2, llen - 3)) {
                        unicode = 10 * unicode + dig_v{}(ch);
                    }
                } else {
                    for (const CharT ch : to_string_view(lexeme + 3, llen - 4)) {
                        unicode = (unicode << 4) + dig_v{}(ch);
                    }
                }
                stash.reserve(stash.size() + utf_codec<CharT>::max_code_length);
                const std::size_t length = utf_codec<CharT>{}.encode(unicode, stash.endp()).count;
                if (string_quot == is_not_a_string) {
                    lval = to_string_view(stash.endp(), length);
                    return lex_token_t::predef_entity;
                }
                stash.advance(length);
            } break;

            // ------ tags
            case lex_detail::pat_name: {
                lval = to_string_view(lexeme, llen);
                return lex_token_t::name;
            } break;
            case lex_detail::pat_start_element_open: {
                lval = to_string_view(lexeme + 1, llen - 1);
                return lex_token_t::start_element_open;
            } break;
            case lex_detail::pat_end_element_open: {
                lval = to_string_view(lexeme + 2, llen - 2);
                return lex_token_t::end_element_open;
            } break;
            case lex_detail::pat_pi_open: {
                lval = to_string_view(lexeme + 2, llen - 2);
                return lex_token_t::pi_open;
            } break;
            case lex_detail::pat_end_element_close: return lex_token_t::end_element_close;
            case lex_detail::pat_pi_close: return lex_token_t::pi_close;

            // ------ comment
            case lex_detail::pat_comment: return lex_token_t::comment;

            default: UXS_UNREACHABLE_CODE;
        }
    }

    if (string_quot != is_not_a_string) { report_error(ln, "unterminated string or unexpected string character"); }

    return lex_token_t::eof;
}

}  // namespace detail

template<typename InCharT>
auto parser<InCharT>::next_impl() -> std::pair<token_t, string_view_type> {
    if (is_end_element_pending_) {
        is_end_element_pending_ = false;
        return {token_t::end_element, element_name_};
    }

    while (lexer_.in.peek() != ibuf::traits_type::eof()) {
        string_view_type lval;
        const InCharT* curr0 = lexer_.in.curr();

        if (*curr0 == '<') {
            if (attrs_.is_object()) { attrs_.extract_all(attr_cache_); }

            const auto add_attribute = [this](string_view_type lval) {
                if (attr_cache_.empty()) { return attrs_.append_new(lval, {}); }
                auto node = attr_cache_.pop_front();
                node.set_key(lval);
                return attrs_.append_new(std::move(node));
            };

            const auto parse_attribute = [this, &add_attribute](string_view_type lval) {
                const auto it = add_attribute(lval);

                if (lexer_.lex(lval) != detail::lex_token_t::eq) { detail::report_error(lexer_.ln, "expected `=`"); }
                if (lexer_.lex(lval) != detail::lex_token_t::string) {
                    detail::report_error(lexer_.ln, "expected valid attribute value");
                }

                (*it).value() = lval;
            };

            switch (lexer_.lex(lval)) {
                case detail::lex_token_t::start_element_open: {  // <name n1=v1 n2=v2...> or <name n1=v1 n2=v2.../>
                    element_name_.assign(lval.data(), lval.size());
                    while (true) {
                        auto tt = lexer_.lex(lval);
                        if (tt == detail::lex_token_t::name) {
                            parse_attribute(lval);
                        } else if (tt == detail::lex_token_t::close) {
                            return {token_t::start_element, element_name_};
                        } else if (tt == detail::lex_token_t::end_element_close) {
                            is_end_element_pending_ = true;
                            return {token_t::start_element, element_name_};
                        } else {
                            detail::report_error(lexer_.ln, "expected name, `>` or `/>`");
                        }
                    }
                } break;

                case detail::lex_token_t::end_element_open: {  // </name>
                    if (lexer_.lex(lval) != detail::lex_token_t::close) {
                        detail::report_error(lexer_.ln, "expected `>`");
                    }
                    return {token_t::end_element, lval};
                } break;

                case detail::lex_token_t::pi_open: {  // <?xml n1=v1 n2=v2...?>
                    if (!detail::is_equal_to_string_nocase(lval, string_literal<InCharT, 'x', 'm', 'l'>{}())) {
                        detail::report_error(lexer_.ln, "invalid document declaration");
                    }
                    element_name_.assign(lval.data(), lval.size());
                    while (true) {
                        auto tt = lexer_.lex(lval);
                        if (tt == detail::lex_token_t::name) {
                            parse_attribute(lval);
                        } else if (tt == detail::lex_token_t::pi_close) {
                            return {token_t::preamble, element_name_};
                        } else {
                            detail::report_error(lexer_.ln, "expected name or `?>`");
                        }
                    }
                } break;

                case detail::lex_token_t::comment: {  // comment <!--....-->
                    std::size_t dash_count = 0;
                    while (true) {
                        const int ch = lexer_.in.get();
                        if (ch == ibuf::traits_type::eof() || ch == 0) { return {token_t::eof, {}}; }
                        if (ch == '\n') { ++lexer_.ln; }
                        if (dash_count >= 2 && ch == '>') { break; }
                        dash_count = (ch == '-' ? dash_count + 1 : 0);
                    }
                } break;

                default: break;
            }
        } else if (*curr0 == '&') {
            if (lexer_.lex(lval) == detail::lex_token_t::predef_entity) { return {token_t::plain_text, lval}; }
            return {token_t::entity, lval};
        } else if (*curr0 == '\0') {
            return {token_t::eof, {}};
        } else {
            using char_tbl_t = uxs::detail::char_tbl_t;
            if (*curr0 == '\n') { ++lexer_.ln; }
            const InCharT* curr = std::find_if(curr0 + 1, lexer_.in.last(), [this](InCharT ch) {
                if (ch != '\n') { return char_tbl_t::has_bits(ch, char_tbl_t::bits::xml_special); }
                ++lexer_.ln;
                return false;
            });
            lexer_.in.setpos(curr - lexer_.in.first());
            return {token_t::plain_text, to_string_view(curr0, curr)};
        }
    }

    return {token_t::eof, {}};
}

template<typename InCharT>
value_class parser<InCharT>::classify_value(const string_view_type& sval) noexcept {
    std::int8_t state = lex_detail::sc_value;
    for (const InCharT ch : sval) { state = detail::get_next_state(state, ch); }
    switch (lex_detail::accept[state]) {
        case lex_detail::pat_null: return value_class::null_value;
        case lex_detail::pat_true: return value_class::true_value;
        case lex_detail::pat_false: return value_class::false_value;
        case lex_detail::pat_decimal: return value_class::integral_number;
        case lex_detail::pat_neg_decimal: return value_class::negative_integral_number;
        case lex_detail::pat_real: return value_class::floating_point_number;
        case lex_detail::pat_ws_with_nl: return value_class::ws_with_nl;
        case lex_detail::pat_other_value: return value_class::other;
        default: return value_class::empty;
    }
}

template<typename InCharT>
template<typename CharT, typename Alloc>
basic_value<CharT, Alloc> parser<InCharT>::parse(string_view_type root_element, const Alloc& al) {
    using value_type = basic_value<CharT, Alloc>;

    static const auto text_to_value = [&al](string_view_type sval, value_type& val) {
        switch (classify_value(sval)) {
            case value_class::empty:
            case value_class::null_value: val = null_tag; break;
            case value_class::true_value: val = true; break;
            case value_class::false_value: val = false; break;
            case value_class::integral_number: {
                if (sval.size() <= 9) {
                    val = detail::parse_uint32(sval.data(), sval.data() + sval.size());
                    break;
                }
                const auto result = detail::parse_uint64(sval.data(), sval.data() + sval.size());
                if (result.second) {
                    if (result.first <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
                        val = static_cast<std::int32_t>(result.first);
                    } else if (result.first <= std::numeric_limits<std::uint32_t>::max()) {
                        val = static_cast<std::uint32_t>(result.first);
                    } else if (result.first <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
                        val = static_cast<std::int64_t>(result.first);
                    } else {
                        val = result.first;
                    }
                    break;
                }
                // too big integer - treat as double
                val = from_string<double>(sval);
            } break;
            case value_class::negative_integral_number: {
                if (sval.size() <= 10) {
                    const std::uint32_t abs_val = detail::parse_uint32(sval.data() + 1, sval.data() + sval.size());
                    val = static_cast<std::int32_t>(~abs_val + 1);
                    break;
                }
                const auto abs_result = detail::parse_uint64(sval.data() + 1, sval.data() + sval.size());
                if (abs_result.second) {
                    if (abs_result.first <= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()) + 1) {
                        val = static_cast<std::int32_t>(~abs_result.first + 1);
                        break;
                    }
                    if (abs_result.first <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1) {
                        val = static_cast<std::int64_t>(~abs_result.first + 1);
                        break;
                    }
                }
                // too big integer - treat as double
                val = from_string<double>(sval);
            } break;
            case value_class::floating_point_number: val = from_string<double>(sval); break;
            case value_class::ws_with_nl: val = value_type(object_tag, al); break;
            case value_class::other: {
                val.append(string_tag, utf_string_adapter<CharT>{}.count(sval.begin(), sval.end()),
                           [sval](est::span<CharT> s) {
                               utf_string_adapter<CharT>{}.transform(sval.begin(), sval.end(), s.data());
                               return s.size();
                           });
            } break;
            default: UXS_UNREACHABLE_CODE;
        }
    };

    auto tt = token_type();
    while (!eof() && !(tt == token_t::start_element && name() == root_element)) { tt = next(); }
    if (eof()) { detail::report_error(lexer_.ln, "no such element"); }

    basic_dynbuffer<InCharT> txt;
    dynarray<std::pair<value_type*, std::basic_string<InCharT>>, 64> stack;

    value_type val(al);
    stack.emplace_back(&val, root_element);

    tt = next();

    while (true) {
        auto& top = stack.back();
        switch (tt) {
            case token_t::eof: detail::report_error(lexer_.ln, "unexpected end of file");
            case token_t::preamble: detail::report_error(lexer_.ln, "unexpected document preamble");
            case token_t::entity: detail::report_error(lexer_.ln, "unknown entity name");
            case token_t::plain_text: {
                if (!top.first->is_object()) { txt += text(); }
            } break;
            case token_t::start_element: {
                txt.clear();

                const auto add_value = [&al](value_type& parent, typename value_type::key_type key) -> value_type& {
                    auto result = parent.append_unique(key, value_type(al));
                    auto& val = (*result.position).value();
                    if (result.appended) { return val; }
                    if (!val.is_array()) { val = value_type(array_tag, {val}, al); }
                    return val.push_back(std::move(result.value));
                };

                stack.emplace_back(&add_value(*top.first, utf_string_adapter<CharT>{}(name())), name());
                for (const auto& attr : attributes()) {
                    text_to_value(attr.value().as_string_view(),
                                  add_value(*stack.back().first, utf_string_adapter<CharT>{}(attr.key())));
                }
            } break;
            case token_t::end_element: {
                if (top.second != name()) { detail::report_error(lexer_.ln, "unexpected end element"); }
                if (!top.first->is_object() && !txt.empty()) {
                    text_to_value(string_view_type(txt.data(), txt.size()), *(top.first));
                }
                stack.pop_back();
                if (stack.empty()) { return val; }
            } break;
            default: break;
        }
        tt = next();
    }
}

// --------------------------

namespace detail {

template<typename ValueTy>
struct writer_stack_item_t {
    using array_iterator = typename ValueTy::const_array_range::iterator;
    using object_iterator = typename ValueTy::const_object_range::iterator;
    using string_view_type = std::basic_string_view<typename ValueTy::char_type>;

    struct array_range_t {
        array_iterator first;
        array_iterator last;
        bool empty() const noexcept { return first == last; }
        const ValueTy& get_and_advance() noexcept { return *first++; }
        const ValueTy& prev() const noexcept { return *std::prev(first); }
    };

    struct object_range_t {
        object_iterator first;
        object_iterator last;
        bool empty() const noexcept { return first == last; }
        typename ValueTy::key_type key() const noexcept { return first->key(); }
        const ValueTy& get_and_advance() noexcept { return (first++)->value(); }
        const ValueTy& prev() const noexcept { return std::prev(first)->value(); }
    };

    string_view_type element;
    bool is_object;
    union {
        array_range_t arr;
        object_range_t obj;
    };

    bool empty() const noexcept { return is_object ? obj.empty() : arr.empty(); }
    const ValueTy& get_and_advance() noexcept { return is_object ? obj.get_and_advance() : arr.get_and_advance(); }
    const ValueTy& prev() const noexcept { return is_object ? obj.prev() : arr.prev(); }

    explicit writer_stack_item_t(array_iterator first, array_iterator last) noexcept
        : is_object(false), arr{first, last} {}
    explicit writer_stack_item_t(object_iterator first, object_iterator last) noexcept
        : is_object(true), obj{first, last} {}
};

template<typename OutCharT, typename CharT>
void write_text(basic_membuffer<OutCharT>& out, std::basic_string_view<CharT> text) {
    std::basic_string_view<OutCharT> special;
    auto it0 = text.begin();
    for (auto it = it0; it != text.end(); ++it) {
        using char_tbl_t = uxs::detail::char_tbl_t;
        if (!char_tbl_t::has_bits(*it, char_tbl_t::bits::xml_special) && *it != '>') { continue; }
        switch (*it) {
            case '&': special = string_literal<OutCharT, '&', 'a', 'm', 'p', ';'>{}(); break;
            case '<': special = string_literal<OutCharT, '&', 'l', 't', ';'>{}(); break;
            case '>': special = string_literal<OutCharT, '&', 'g', 't', ';'>{}(); break;
            case '\0': special = string_literal<OutCharT, '&', '#', '0', ';'>{}(); break;
        }
        utf_string_adapter<OutCharT>{}.append(out, to_string_view(it0, it));
        out += special;
        it0 = it + 1;
    }
    utf_string_adapter<OutCharT>{}.append(out, to_string_view(it0, text.end()));
}

template<typename StrTy, typename StackTy>
struct value_visitor {
    using char_type = typename StrTy::value_type;

    StrTy& out;
    StackTy& stack;

    value_visitor(StrTy& out, StackTy& stack) : out(out), stack(stack) {}

    template<typename Ty>
    bool operator()(null_tag_t, const Ty&) const {
        out += string_literal<char_type, 'n', 'u', 'l', 'l'>{}();
        return false;
    }

    bool operator()(scalar_tag_t, bool b) const {
        out += b ? string_literal<char_type, 't', 'r', 'u', 'e'>{}() :
                   string_literal<char_type, 'f', 'a', 'l', 's', 'e'>{}();
        return false;
    }

    template<typename Ty>
    bool operator()(scalar_tag_t, Ty v) const {
        sconv::fmt_integer(out, v);
        return false;
    }

    bool operator()(scalar_tag_t, double f) const {
        if (!std::isfinite(f)) { report_inf_of_nan_error(); }
        sconv::fmt_float(out, f, fmt_flags::mandatory_frac);
        return false;
    }

    template<typename Ty>
    bool operator()(string_tag_t, const Ty& v) const {
        detail::write_text<char_type>(out, v.as_string_view());
        return false;
    }

    template<typename Ty>
    bool operator()(array_tag_t, const Ty& v) const {
        const auto r = v.as_array();
        stack.emplace_back(r.begin(), r.end());
        return true;
    }

    template<typename Ty>
    bool operator()(object_tag_t, const Ty& v) const {
        const auto r = v.as_object();
        stack.emplace_back(r.begin(), r.end());
        return true;
    }
};

template<typename StrTy, typename StackTy>
value_visitor<StrTy, StackTy> make_value_visitor(StrTy& out, StackTy& stack) {
    return {out, stack};
}

template<typename OutCharT, typename CharT, typename Alloc>
void write_impl(basic_membuffer<OutCharT>& out, const basic_value<CharT, Alloc>& val,
                std::basic_string_view<CharT> element, xml_fmt_opts opts, unsigned indent) {
    using value_type = basic_value<CharT, Alloc>;

    dynarray<detail::writer_stack_item_t<value_type>, 64> stack;

    const auto visitor = detail::make_value_visitor(out, stack);

    out += '<';
    utf_string_adapter<OutCharT>{}.append(out, element);
    out += '>';
    if (!val.visit(visitor)) {
        out += string_literal<OutCharT, '<', '/'>{}();
        utf_string_adapter<OutCharT>{}.append(out, element);
        out += '>';
        return;
    }

    bool is_first_element = true;
    stack.back().element = element;

loop:
    auto& top = stack.back();

    if (is_first_element && top.is_object) { indent += opts.indent_size; }

    while (true) {
        if (!is_first_element && !top.prev().is_array()) {
            out += string_literal<OutCharT, '<', '/'>{}();
            utf_string_adapter<OutCharT>{}.append(out, element);
            out += '>';
        }
        if (top.empty()) { break; }
        if (top.is_object) { element = top.obj.key(); }
        const auto& value = top.get_and_advance();
        if (!value.is_array()) {
            out += '\n';
            out.append(indent, opts.indent_char);
            out += '<';
            utf_string_adapter<OutCharT>{}.append(out, element);
            out += '>';
        }
        if (value.visit(visitor)) {
            is_first_element = true;
            stack.back().element = element;
            goto loop;
        }
        is_first_element = false;
    }

    if (top.is_object) {
        indent -= opts.indent_size;
        out += '\n';
        out.append(indent, opts.indent_char);
    }

    is_first_element = false;
    element = top.element;
    stack.pop_back();
    if (!stack.empty()) { goto loop; }

    out += string_literal<OutCharT, '<', '/'>{}();
    utf_string_adapter<OutCharT>{}.append(out, element);
    out += '>';
}

}  // namespace detail
}  // namespace xml
}  // namespace db
}  // namespace uxs

#define UXS_DB_XML_INSTANTIATE_LEXER_IMPLEMENTATION(io_char_type) \
    template class uxs::db::xml::parser<io_char_type>; \
    template struct uxs::db::xml::detail::lexer<io_char_type>

#define UXS_DB_XML_INSTANTIATE_IMPLEMENTATION(io_char_type, value_type) \
    template UXS_EXPORT value_type uxs::db::xml::parser<io_char_type>::parse( \
        string_view_type, const typename value_type::allocator_type&); \
    template UXS_EXPORT void uxs::db::xml::detail::write_impl(uxs::basic_membuffer<io_char_type>&, const value_type&, \
                                                              std::basic_string_view<typename value_type::char_type>, \
                                                              uxs::db::xml::xml_fmt_opts, unsigned)
