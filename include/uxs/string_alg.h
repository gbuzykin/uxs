#pragma once

#include "chars.h"
#include "string_util.h"

#include <vector>

namespace uxs {

namespace detail {

template<typename CharTraits>
struct char_finder {
    using is_finder = int;
    using char_type = typename CharTraits::char_type;
    using iterator = typename std::basic_string_view<char_type, CharTraits>::const_iterator;
    char_type ch;
    explicit UXS_CONSTEXPR char_finder(char_type ch) : ch(ch) {}
    UXS_CONSTEXPR std::pair<iterator, iterator> operator()(iterator first, iterator last) const {
        for (; first != last; ++first) {
            if (CharTraits::eq(*first, '\\')) {
                if (++first == last) { break; }
            } else if (CharTraits::eq(*first, ch)) {
                return std::make_pair(first, first + 1);
            }
        }
        return std::make_pair(last, last);
    }
};

template<typename CharTraits>
struct reverse_char_finder {
    using is_reverse_finder = int;
    using char_type = typename CharTraits::char_type;
    using iterator = typename std::basic_string_view<char_type, CharTraits>::const_iterator;
    char_type ch;
    explicit UXS_CONSTEXPR reverse_char_finder(char_type ch) : ch(ch) {}
    UXS_CONSTEXPR std::pair<iterator, iterator> operator()(iterator first, iterator last) const {
        while (first != last) {
            --last;
            if (first != last && CharTraits::eq(*(last - 1), '\\')) {
            } else if (CharTraits::eq(*last, ch)) {
                return std::make_pair(last, last + 1);
            }
        }
        return std::make_pair(first, first);
    }
};

template<typename CharTraits>
struct string_finder {
    using is_finder = int;
    using char_type = typename CharTraits::char_type;
    using iterator = typename std::basic_string_view<char_type, CharTraits>::const_iterator;
    std::basic_string_view<char_type, CharTraits> s;
    explicit UXS_CONSTEXPR string_finder(std::basic_string_view<char_type, CharTraits> s) : s(s) {}
    UXS_CONSTEXPR std::pair<iterator, iterator> operator()(iterator first, iterator last) const {
        if (static_cast<std::size_t>(last - first) < s.size()) { return std::make_pair(last, last); }
        if (s.empty()) { return std::make_pair(first, first); }
        const iterator last0 = last;
        last -= s.size() - 1;
        for (; first != last; ++first) {
            if (std::equal(s.begin(), s.end(), first, CharTraits::eq)) {
                return std::make_pair(first, first + s.size());
            }
        }
        return std::make_pair(last0, last0);
    }
};

template<typename CharTraits>
struct reverse_string_finder {
    using is_reverse_finder = int;
    using char_type = typename CharTraits::char_type;
    using iterator = typename std::basic_string_view<char_type, CharTraits>::const_iterator;
    std::basic_string_view<char_type, CharTraits> s;
    explicit UXS_CONSTEXPR reverse_string_finder(std::basic_string_view<char_type, CharTraits> s) : s(s) {}
    UXS_CONSTEXPR std::pair<iterator, iterator> operator()(iterator first, iterator last) const {
        if (static_cast<std::size_t>(last - first) < s.size()) { return std::make_pair(first, first); }
        if (s.empty()) { return std::make_pair(last, last); }
        last -= s.size() - 1;
        for (; first != last; --last) {
            if (std::equal(s.begin(), s.end(), last - 1, CharTraits::eq)) {
                return std::make_pair(last - 1, last - 1 + s.size());
            }
        }
        return std::make_pair(first, first);
    }
};

}  // namespace detail

template<typename CharT, typename Traits = std::char_traits<CharT>,
         typename = std::enable_if_t<est::is_character<CharT>::value>>
UXS_CONSTEXPR detail::char_finder<Traits> sfinder(CharT ch) {
    return detail::char_finder<Traits>(ch);
}

template<typename CharT, typename Traits = std::char_traits<CharT>,
         typename = std::enable_if_t<est::is_character<CharT>::value>>
UXS_CONSTEXPR detail::reverse_char_finder<Traits> rsfinder(CharT ch) {
    return detail::reverse_char_finder<Traits>(ch);
}

template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR detail::string_finder<string_char_traits_t<StrLikeTy>> sfinder(const StrLikeTy& s) {
    return detail::string_finder<string_char_traits_t<StrLikeTy>>(to_string_view(s));
}

template<typename StrLikeTy, typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR detail::reverse_string_finder<string_char_traits_t<StrLikeTy>> rsfinder(const StrLikeTy& s) {
    return detail::reverse_string_finder<string_char_traits_t<StrLikeTy>>(to_string_view(s));
}

// --------------------------

template<typename StrLikeTy, typename IsSpaceFn = is_space, typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR auto trim_string(const StrLikeTy& s, IsSpaceFn is_space_fn = IsSpaceFn{}) -> decltype(to_string_view(s)) {
    const auto sv = to_string_view(s);
    auto p1 = sv.begin();
    auto p2 = sv.end();
    while (p1 != p2 && is_space_fn(*p1)) { ++p1; }
    while (p1 != p2 && is_space_fn(*(p2 - 1))) { --p2; }
    return sv.substr(p1 - sv.begin(), p2 - p1);
}

// --------------------------

template<typename StrTy, typename StrLikeTy, typename Finder, typename WithTy,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>,
         typename = std::void_t<typename Finder::is_finder>>
void replace_strings_append(StrTy& out, const StrLikeTy& s, Finder finder, const WithTy& with) {
    const auto sv = to_string_view(s);
    auto p = sv.begin();
    while (p != sv.end()) {
        const auto sub = finder(p, sv.end());
        out += sv.substr(p - sv.begin(), sub.first - p);
        if (sub.first != sub.second) { out += with; }
        p = sub.second;
    }
}

template<typename StrLikeTy, typename Finder, typename WithTy,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>,
         typename = std::void_t<typename Finder::is_finder>>
auto replace_strings(const StrLikeTy& s, Finder finder, const WithTy& with) -> decltype(make_string(s)) {
    decltype(make_string(s)) result;
    const auto sv = to_string_view(s);
    result.reserve(sv.size());
    replace_strings_append(result, sv, finder, with);
    return result;
}

// --------------------------

template<typename StrTy, typename Range, typename SepTy, typename JoinFn = est::grow>
void join_strings_append(StrTy& out, const Range& r, const SepTy& sep, JoinFn fn = JoinFn{}) {
    auto first = std::begin(r);
    const auto last = std::end(r);
    if (first == last) { return; }
    while (true) {
        fn(out, *first);
        ++first;
        if (first == last) { return; }
        out += sep;
    }
}

template<typename CharT = char, typename Range, typename SepTy, typename JoinFn = est::grow>
std::basic_string<CharT> join_strings(const Range& r, const SepTy& sep,
                                      est::type_identity_t<std::basic_string<CharT>> prefix = {},
                                      JoinFn fn = JoinFn{}) {
    join_strings_append(prefix, r, sep, std::move(fn));
    return prefix;
}

// --------------------------

template<typename StrLikeTy, typename Finder, typename OutputIt, typename OutputFn = est::identity,
         typename Pred = est::true_fn, typename = std::enable_if_t<is_string_like<StrLikeTy>::value>,
         typename = std::void_t<typename Finder::is_finder>>
UXS_CONSTEXPR OutputIt split_string_to(const StrLikeTy& s, Finder finder, OutputIt out, OutputFn fn = OutputFn{},
                                       Pred pred = Pred{}) {
    const auto sv = to_string_view(s);
    auto p = sv.begin();
    while (true) {
        const auto sub = finder(p, sv.end());
        if (pred(p, sub.first)) {
            *out = fn(sv.substr(p - sv.begin(), sub.first - p));
            ++out;
        }
        if (sub.first == sv.end()) { return out; }
        p = sub.second;
    }
}

template<typename StrLikeTy, typename Finder, typename OutputFn = est::identity, typename Pred = est::true_fn,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
auto split_string(const StrLikeTy& s, Finder finder, OutputFn fn = OutputFn{}, Pred pred = Pred{})
    -> std::vector<std::decay_t<decltype(fn(to_string_view(s)))>> {
    std::vector<std::decay_t<decltype(fn(to_string_view(s)))>> result;
    split_string_to(s, finder, std::back_inserter(result), std::move(fn), std::move(pred));
    return result;
}

// --------------------------

template<typename StrLikeTy, typename Finder, typename Pred = est::true_fn,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR auto string_section(const StrLikeTy& s, Finder finder,
                                  est::type_identity_t<std::size_t, typename Finder::is_finder> start,
                                  std::size_t count = 0, Pred pred = Pred{}) -> decltype(to_string_view(s)) {
    std::size_t n = 0;
    const auto sv = to_string_view(s);
    auto p = sv.begin();
    auto from = sv.end();
    const std::size_t fin = count != 0 ? start + count - 1 : std::numeric_limits<std::size_t>::max();
    while (true) {
        const auto sub = finder(p, sv.end());
        if (pred(p, sub.first)) {
            if (n == start) { from = p; }
            if (n == fin) { return sv.substr(from - sv.begin(), sub.first - from); }
            ++n;
        }
        if (sub.first == sv.end()) { return sv.substr(from - sv.begin(), sv.end() - from); }
        p = sub.second;
    }
}

template<typename StrLikeTy, typename Finder, typename Pred = est::true_fn,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR auto string_section(const StrLikeTy& s, Finder finder,
                                  est::type_identity_t<std::size_t, typename Finder::is_reverse_finder> start,
                                  std::size_t count = 0, Pred pred = Pred{}) -> decltype(to_string_view(s)) {
    std::size_t n = 0;
    const auto sv = to_string_view(s);
    auto p = sv.end();
    auto to = sv.begin();
    const std::size_t fin = count != 0 ? start - count + 1 : 0;
    while (true) {
        const auto sub = finder(sv.begin(), p);
        if (pred(sub.second, p)) {
            if (n == fin) { to = p; }
            if (n == start) { return sv.substr(sub.second - sv.begin(), to - sub.second); }
            ++n;
        }
        if (sub.second == sv.begin()) { return sv.substr(0, to - sv.begin()); }
        p = sub.first;
    }
}

// --------------------------

template<typename StrLikeTy, typename OutputIt, typename OutputFn = est::identity, typename Pred = est::true_fn,
         typename IsSpaceFn = is_space, typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
UXS_CONSTEXPR OutputIt string_to_words_to(const StrLikeTy& s, string_char_type<StrLikeTy> sep, OutputIt out,
                                          OutputFn fn = OutputFn{}, Pred pred = Pred{},
                                          IsSpaceFn is_space_fn = IsSpaceFn{}) {
    using char_traits_t = string_char_traits_t<StrLikeTy>;
    enum class state_t { start = 0, sep_found, skip_next_sep } state = state_t::start;
    const auto sv = to_string_view(s);
    for (auto p = sv.begin();; ++p) {
        while (p != sv.end() && is_space_fn(*p)) { ++p; }  // skip spaces
        const auto p0 = p;
        if (p != sv.end()) {
            const state_t prev_state = state;
            do {  // find separator or blank
                if (char_traits_t::eq(*p, '\\')) {
                    if (++p == sv.end()) { break; }
                } else if (is_space_fn(*p)) {
                    state = state_t::skip_next_sep;
                    break;
                } else if (char_traits_t::eq(*p, sep)) {
                    state = state_t::sep_found;
                    break;
                }
            } while (++p != sv.end());
            if (p == p0 && prev_state == state_t::skip_next_sep) { continue; }
        } else if (state != state_t::sep_found) {
            return out;
        }
        if (pred(p0, p)) {
            *out = fn(sv.substr(p0 - sv.begin(), p - p0));
            ++out;
        }
        if (p == sv.end()) { return out; }
    }
}

template<typename StrLikeTy, typename OutputFn = est::identity, typename Pred = est::true_fn,
         typename = std::enable_if_t<is_string_like<StrLikeTy>::value>>
auto string_to_words(const StrLikeTy& s, string_char_type<StrLikeTy> sep, OutputFn fn = OutputFn{}, Pred pred = Pred{})
    -> std::vector<std::decay_t<decltype(fn(to_string_view(s)))>> {
    std::vector<std::decay_t<decltype(fn(to_string_view(s)))>> result;
    string_to_words_to(s, sep, std::back_inserter(result), std::move(fn), std::move(pred));
    return result;
}

}  // namespace uxs
