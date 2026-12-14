#pragma once

#include "chars.h"
#include "format_common.h"
#include "string_conv.h"

#if __cplusplus < 202002L || !UXS_HAS_INCLUDE(<chrono>)
#    error Header file `format_chrono.h` requires C++20 and <chrono> header
#endif  // __cplusplus < 202002L

#include <chrono>
#include <ctime>
#include <ios>
#include <ostream>
#include <ratio>
#include <streambuf>

namespace uxs {

namespace fmt_chrono {

enum class chrono_specifier {
    end_of_format = 0,
    ordinary_char,
    percent,
    new_line,
    tab,
    // --- year ---
    century,
    year_yy,
    year_yyyy,
    // --- month ---
    month_brief,
    month_full,
    month_mm,
    // --- day ---
    day_zero,
    day_space,
    // --- day of the week ---
    weekday_brief,
    weekday_full,
    weekday_1_7,
    weekday_0_6,
    // -- ISO 8601 week-based year
    year_iso8601_yy,
    year_iso8601_yyyy,
    week_of_the_year_iso8601,
    // --- day/week of the year ---
    day_of_the_year,
    week_of_the_year_monday_first,
    week_of_the_year_sunday_first,
    // --- date ---
    month_day_year,
    year_month_day,
    locale_date,
    // --- time of day ---
    hours,
    hours_12,
    minutes,
    seconds,
    hours_am_pm,
    hours_minutes,
    hours_minutes_seconds,
    locale_time_12,
    locale_time,
    // --- ticks ---
    ticks,
    unit_suffix,
    // --- time zone ---
    time_zone,
    time_zone_abbreviation,
    // --- miscellaneous ---
    locale_date_time,
};

struct chrono_specs {
    chrono_specifier spec;
    char spec_char;
    char modifier;
    fmt_opts opts;
};

template<typename Duration, bool PrintZoneByDefault = false>
struct local_time_format_t {
    std::chrono::sys_time<Duration> time{};
    std::string tz_abbrev;
    std::chrono::seconds tz_offset{0};
};

[[noreturn]] inline void report_out_of_bounds_error() { throw format_error("time point is out-of-bounds"); }
[[noreturn]] inline void report_failed_to_format_time_error() { throw format_error("failed to format time"); }
[[noreturn]] inline void report_last_february_day_without_a_year_error() {
    throw format_error("cannot print the last day of February without a year");
}
[[noreturn]] inline void report_unacceptable_specifier_error() { throw format_error("unacceptable chrono specifier"); }
[[noreturn]] inline void report_cannot_print_non_unique_local_info_error() {
    throw format_error("cannot print non-unique local_info");
}

template<typename... CharTs>
constexpr bool check_modifier(char modifier) noexcept {
    return modifier == '\0';
}

template<typename... CharTs>
constexpr bool check_modifier(char modifier, char m, CharTs... others) noexcept {
    return modifier == m || check_modifier(modifier, others...);
}

template<typename InputIt>
constexpr std::pair<InputIt, chrono_specifier> parse_format_spec(InputIt first, InputIt last, char& modifier) noexcept {
    if (first == last || *first == '{' || *first == '}') { return {first, chrono_specifier::end_of_format}; }
    if (*first != '%') { return {first + 1, chrono_specifier::ordinary_char}; }
    if (++first == last) { return {first, chrono_specifier::end_of_format}; }
    switch (*first) {
        case '%': return {first + 1, chrono_specifier::percent};
        case 'n': return {first + 1, chrono_specifier::new_line};
        case 't': return {first + 1, chrono_specifier::tab};
        case 'O':
        case 'E': {
            modifier = static_cast<char>(*first);
            if (++first == last) { return {first, chrono_specifier::end_of_format}; }
        } break;
        default: modifier = '\0'; break;
    }
    switch (*first++) {
        // --- year ---
        case 'C': {
            if (check_modifier(modifier, 'E')) { return {first, chrono_specifier::century}; }
        } break;
        case 'y': {
            if (check_modifier(modifier, 'O', 'E')) { return {first, chrono_specifier::year_yy}; }
        } break;
        case 'Y': {
            if (check_modifier(modifier, 'E')) { return {first, chrono_specifier::year_yyyy}; }
        } break;
        // --- month ---
        case 'b':
        case 'h': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::month_brief}; }
        } break;
        case 'B': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::month_full}; }
        } break;
        case 'm': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::month_mm}; }
        } break;
        // --- day ---
        case 'd': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::day_zero}; }
        } break;
        case 'e': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::day_space}; }
        } break;
        // --- day of the week ---
        case 'a': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::weekday_brief}; }
        } break;
        case 'A': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::weekday_full}; }
        } break;
        case 'u': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::weekday_1_7}; }
        } break;
        case 'w': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::weekday_0_6}; }
        } break;
        // -- ISO 8601 week-based year
        case 'g': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::year_iso8601_yy}; }
        } break;
        case 'G': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::year_iso8601_yyyy}; }
        } break;
        case 'V': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::week_of_the_year_iso8601}; }
        } break;
        // --- day/week of the year ---
        case 'j': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::day_of_the_year}; }
        } break;
        case 'U': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::week_of_the_year_monday_first}; }
        } break;
        case 'W': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::week_of_the_year_sunday_first}; }
        } break;
        // --- date ---
        case 'D': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::month_day_year}; }
        } break;
        case 'F': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::year_month_day}; }
        } break;
        case 'x': {
            if (check_modifier(modifier, 'E')) { return {first, chrono_specifier::locale_date}; }
        } break;
        // --- time of day ---
        case 'H': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::hours}; }
        } break;
        case 'I': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::hours_12}; }
        } break;
        case 'M': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::minutes}; }
        } break;
        case 'S': {
            if (check_modifier(modifier, 'O')) { return {first, chrono_specifier::seconds}; }
        } break;
        case 'p': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::hours_am_pm}; }
        } break;
        case 'R': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::hours_minutes}; }
        } break;
        case 'T': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::hours_minutes_seconds}; }
        } break;
        case 'r': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::locale_time_12}; }
        } break;
        case 'X': {
            if (check_modifier(modifier, 'E')) { return {first, chrono_specifier::locale_time}; }
        } break;
        // --- ticks ---
        case 'Q': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::ticks}; }
        } break;
        case 'q': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::unit_suffix}; }
        } break;
        // --- time zone ---
        case 'z': {
            if (check_modifier(modifier, 'O', 'E')) { return {first, chrono_specifier::time_zone}; }
        } break;
        case 'Z': {
            if (check_modifier(modifier)) { return {first, chrono_specifier::time_zone_abbreviation}; }
        } break;
        // --- miscellaneous ---
        case 'c': {
            if (check_modifier(modifier, 'E')) { return {first, chrono_specifier::locale_date_time}; }
        } break;
        default: break;
    }
    return {last, chrono_specifier::end_of_format};
}

template<typename FmtCtx, typename StreamBuf>
class formatbuf : public StreamBuf {
 public:
    using char_type = typename StreamBuf::char_type;
    using int_type = typename StreamBuf::int_type;
    using traits_type = typename StreamBuf::traits_type;

    explicit formatbuf(FmtCtx& ctx) : ctx_(ctx) {}

 private:
    FmtCtx& ctx_;

    int_type overflow(int_type ch) override {
        if (!traits_type::eq_int_type(ch, traits_type::eof())) { ctx_.out() += static_cast<char_type>(ch); }
        return ch;
    }

    std::streamsize xsputn(const char_type* s, std::streamsize count) override {
        ctx_.out().append(s, count);
        return count;
    }
};

template<typename FmtCtx>
void format_locale(FmtCtx& ctx, const std::tm& tm, char spec, char modifier, fmt_opts opts) {
    using char_type = typename FmtCtx::char_type;
    formatbuf<FmtCtx, std::basic_streambuf<char_type>> format_buf(ctx);
    std::basic_ostream<char_type> os(&format_buf);
    auto loc = !!(opts.flags & fmt_flags::localize) ? *ctx.locale() : std::locale::classic();
    os.imbue(loc);
    const auto& facet = std::use_facet<std::time_put<char_type>>(loc);
    auto end = facet.put(os, os, ' ', &tm, spec, modifier);
    if (end.failed()) { report_failed_to_format_time_error(); }
}

template<typename FmtCtx>
void format_locale(FmtCtx& ctx, const std::tm& tm, const chrono_specs& specs) {
    format_locale(ctx, tm, specs.spec_char, specs.modifier, specs.opts);
}

inline bool is_locale_classic(locale_ref loc, fmt_opts opts) noexcept {
    return !(opts.flags & fmt_flags::localize) || *loc == std::locale::classic();
}

template<typename StrTy>
void append_2digs(StrTy& out, int v) {
    assert(v >= 0 && v < 100);
    const char* digs = uxs::detail::char_tbl_t::digs100(v);
    if constexpr (std::is_same_v<typename StrTy::value_type, char>) {
        out.append(digs, 2);
    } else {
        out += digs[0];
        out += digs[1];
    }
}

// --- year ---

template<typename StrTy>
void format_century(StrTy& out, std::chrono::year y) {
    const int year = std::min(std::max(static_cast<int>(y), -9900), 9999);
    int century = (year >= 0 ? year : year - 99) / 100;
    if (century < 0) {
        out += '-';
        century = -century;
    }
    append_2digs(out, century);
}

template<typename StrTy>
void format_year_yy(StrTy& out, std::chrono::year y) {
    const int year = static_cast<int>(y) % 100;
    append_2digs(out, year >= 0 ? year : year + 100);
}

template<typename StrTy>
void format_year_yyyy(StrTy& out, std::chrono::year y) {
    int year = std::min(std::max(static_cast<int>(y), -9999), 9999);
    if (year < 0) {
        out += '-';
        year = -year;
    }
    append_2digs(out, year / 100);
    append_2digs(out, year % 100);
}

template<typename FmtCtx>
void format_year(FmtCtx& ctx, std::chrono::year y, const chrono_specs& specs) {
    if (specs.modifier == '\0') {
        switch (specs.spec) {
            case chrono_specifier::century: format_century(ctx.out(), y); return;
            case chrono_specifier::year_yy: format_year_yy(ctx.out(), y); return;
            case chrono_specifier::year_yyyy: format_year_yyyy(ctx.out(), y); return;
            default: break;
        }
    }
    if (!y.ok()) { report_out_of_bounds_error(); }
    std::tm tm{};
    tm.tm_year = static_cast<int>(y) - 1900;
    format_locale(ctx, tm, specs);
}

// --- month ---

template<typename StrTy>
void format_month_brief(StrTy& out, std::chrono::month m) {
    using char_type = typename StrTy::value_type;
    const unsigned month = static_cast<unsigned>(m);
    assert(month >= 1 && month <= 12);
    static constexpr std::basic_string_view<char_type> brief_name_list[] = {
        string_literal<char_type, 'J', 'a', 'n'>{}(), string_literal<char_type, 'F', 'e', 'b'>{}(),
        string_literal<char_type, 'M', 'a', 'r'>{}(), string_literal<char_type, 'A', 'p', 'r'>{}(),
        string_literal<char_type, 'M', 'a', 'y'>{}(), string_literal<char_type, 'J', 'u', 'n'>{}(),
        string_literal<char_type, 'J', 'u', 'l'>{}(), string_literal<char_type, 'A', 'u', 'g'>{}(),
        string_literal<char_type, 'S', 'e', 'p'>{}(), string_literal<char_type, 'O', 'c', 't'>{}(),
        string_literal<char_type, 'N', 'o', 'v'>{}(), string_literal<char_type, 'D', 'e', 'c'>{}(),
    };
    out += brief_name_list[month - 1];
}

template<typename StrTy>
void format_month_full(StrTy& out, std::chrono::month m) {
    using char_type = typename StrTy::value_type;
    const unsigned month = static_cast<unsigned>(m);
    assert(month >= 1 && month <= 12);
    static constexpr std::basic_string_view<char_type> full_name_list[] = {
        string_literal<char_type, 'J', 'a', 'n', 'u', 'a', 'r', 'y'>{}(),
        string_literal<char_type, 'F', 'e', 'b', 'r', 'u', 'a', 'r', 'y'>{}(),
        string_literal<char_type, 'M', 'a', 'r', 'c', 'h'>{}(),
        string_literal<char_type, 'A', 'p', 'r', 'i', 'l'>{}(),
        string_literal<char_type, 'M', 'a', 'y'>{}(),
        string_literal<char_type, 'J', 'u', 'n', 'e'>{}(),
        string_literal<char_type, 'J', 'u', 'l', 'y'>{}(),
        string_literal<char_type, 'A', 'u', 'g', 'u', 's', 't'>{}(),
        string_literal<char_type, 'S', 'e', 'p', 't', 'e', 'm', 'b', 'e', 'r'>{}(),
        string_literal<char_type, 'O', 'c', 't', 'o', 'b', 'e', 'r'>{}(),
        string_literal<char_type, 'N', 'o', 'v', 'e', 'm', 'b', 'e', 'r'>{}(),
        string_literal<char_type, 'D', 'e', 'c', 'e', 'm', 'b', 'e', 'r'>{}(),
    };
    out += full_name_list[month - 1];
}

template<typename StrTy>
void format_month_mm(StrTy& out, std::chrono::month m) {
    const unsigned month = std::min(static_cast<unsigned>(m), 99U);
    append_2digs(out, month);
}

template<typename FmtCtx>
void format_month(FmtCtx& ctx, std::chrono::month m, const chrono_specs& specs) {
    if (specs.modifier == '\0') {
        const bool is_classic = is_locale_classic(ctx.locale(), specs.opts);
        switch (specs.spec) {
            case chrono_specifier::month_brief: {
                if (is_classic) {
                    if (!m.ok()) { report_out_of_bounds_error(); }
                    format_month_brief(ctx.out(), m);
                    return;
                }
            } break;
            case chrono_specifier::month_full: {
                if (is_classic) {
                    if (!m.ok()) { report_out_of_bounds_error(); }
                    format_month_full(ctx.out(), m);
                    return;
                }
            } break;
            case chrono_specifier::month_mm: format_month_mm(ctx.out(), m); return;
            default: break;
        }
    }
    if (!m.ok()) { report_out_of_bounds_error(); }
    std::tm tm{};
    tm.tm_mon = static_cast<int>(static_cast<unsigned>(m) - 1);
    format_locale(ctx, tm, specs);
}

// --- day ---

template<typename StrTy>
void format_day_dd(StrTy& out, std::chrono::day d) {
    append_2digs(out, std::min(static_cast<unsigned>(d), 99U));
}

template<typename StrTy>
void format_day_dd_space(StrTy& out, std::chrono::day d) {
    const unsigned day = std::min(static_cast<unsigned>(d), 99U);
    if (day < 10) {
        out += ' ';
        out += '0' + day;
    } else {
        append_2digs(out, day);
    }
}

template<typename FmtCtx>
void format_day(FmtCtx& ctx, std::chrono::day d, const chrono_specs& specs) {
    if (specs.modifier == '\0') {
        switch (specs.spec) {
            case chrono_specifier::day_zero: format_day_dd(ctx.out(), d); return;
            case chrono_specifier::day_space: format_day_dd_space(ctx.out(), d); return;
            default: break;
        }
    }
    if (!d.ok()) { report_out_of_bounds_error(); }
    std::tm tm{};
    tm.tm_mday = static_cast<int>(static_cast<unsigned>(d));
    format_locale(ctx, tm, specs);
}

template<typename FmtCtx>
void format_month_day_last(FmtCtx& ctx, std::chrono::month m, const chrono_specs& specs) {
    static constexpr unsigned last_day_list[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (!m.ok()) { report_out_of_bounds_error(); }
    if (m == std::chrono::February) { report_last_february_day_without_a_year_error(); }
    format_day(ctx, std::chrono::day{last_day_list[static_cast<unsigned>(m) - 1]}, specs);
}

// --- day of the week ---

template<typename StrTy>
void format_weekday_brief(StrTy& out, std::chrono::weekday wd) {
    using char_type = typename StrTy::value_type;
    assert(wd.c_encoding() <= 6);
    static constexpr std::basic_string_view<char_type> brief_name_list[] = {
        string_literal<char_type, 'S', 'u', 'n'>{}(), string_literal<char_type, 'M', 'o', 'n'>{}(),
        string_literal<char_type, 'T', 'u', 'e'>{}(), string_literal<char_type, 'W', 'e', 'd'>{}(),
        string_literal<char_type, 'T', 'h', 'u'>{}(), string_literal<char_type, 'F', 'r', 'i'>{}(),
        string_literal<char_type, 'S', 'a', 't'>{}(),
    };
    out += brief_name_list[wd.c_encoding()];
}

template<typename StrTy>
void format_weekday_full(StrTy& out, std::chrono::weekday wd) {
    using char_type = typename StrTy::value_type;
    assert(wd.c_encoding() <= 6);
    static constexpr std::basic_string_view<char_type> full_name_list[] = {
        string_literal<char_type, 'S', 'u', 'n', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'M', 'o', 'n', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'T', 'u', 'e', 's', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'W', 'e', 'd', 'n', 'e', 's', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'T', 'h', 'u', 'r', 's', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'F', 'r', 'i', 'd', 'a', 'y'>{}(),
        string_literal<char_type, 'S', 'a', 't', 'u', 'r', 'd', 'a', 'y'>{}(),
    };
    out += full_name_list[wd.c_encoding()];
}

template<typename FmtCtx>
void format_weekday(FmtCtx& ctx, std::chrono::weekday wd, const chrono_specs& specs) {
    if (!wd.ok()) { report_out_of_bounds_error(); }
    if (specs.modifier == '\0') {
        const bool is_classic = is_locale_classic(ctx.locale(), specs.opts);
        switch (specs.spec) {
            case chrono_specifier::weekday_brief: {
                if (is_classic) {
                    format_weekday_brief(ctx.out(), wd);
                    return;
                }
            } break;
            case chrono_specifier::weekday_full: {
                if (is_classic) {
                    format_weekday_full(ctx.out(), wd);
                    return;
                }
            } break;
            case chrono_specifier::weekday_1_7: ctx.out() += '0' + wd.iso_encoding(); return;
            case chrono_specifier::weekday_0_6: ctx.out() += '0' + wd.c_encoding(); return;
            default: break;
        }
    }
    std::tm tm{};
    tm.tm_wday = static_cast<int>(wd.c_encoding());
    format_locale(ctx, tm, specs);
}

// --- date ---

template<typename StrTy>
void format_yyyy_mm_dd(StrTy& out, std::chrono::year_month_day ymd) {
    format_year_yyyy(out, ymd.year());
    out += '-';
    format_month_mm(out, ymd.month());
    out += '-';
    format_day_dd(out, ymd.day());
}

template<typename StrTy>
void format_mm_dd_yy(StrTy& out, std::chrono::year_month_day ymd) {
    format_month_mm(out, ymd.month());
    out += '/';
    format_day_dd(out, ymd.day());
    out += '/';
    format_year_yy(out, ymd.year());
}

template<typename StrTy>
void format_day_of_the_year(StrTy& out, std::chrono::year_month_day ymd) {
    const std::chrono::sys_days days{ymd};
    const int yday = static_cast<int>((days - std::chrono::sys_days{ymd.year() / std::chrono::January / 0}).count());
    out += '0' + yday / 100;
    append_2digs(out, yday % 100);
}

inline void make_tm_for_date(std::tm& tm, std::chrono::year_month_day ymd) {
    const std::chrono::sys_days days{ymd};
    tm.tm_year = static_cast<int>(ymd.year()) - 1900;
    tm.tm_mon = static_cast<int>(static_cast<unsigned>(ymd.month()) - 1);
    tm.tm_mday = static_cast<int>(static_cast<unsigned>(ymd.day()));
    tm.tm_yday = static_cast<int>((days - std::chrono::sys_days{ymd.year() / std::chrono::January / 0}).count());
    tm.tm_wday = static_cast<int>(std::chrono::weekday{days}.c_encoding());
}

template<typename FmtCtx>
void format_date(FmtCtx& ctx, std::chrono::year_month_day ymd, const chrono_specs& specs) {
    switch (specs.spec) {
        // --- year ---
        case chrono_specifier::century:
        case chrono_specifier::year_yy:
        case chrono_specifier::year_yyyy: format_year(ctx, ymd.year(), specs); return;
        // --- month ---
        case chrono_specifier::month_brief:
        case chrono_specifier::month_full:
        case chrono_specifier::month_mm: format_month(ctx, ymd.month(), specs); return;
        // --- day ---
        case chrono_specifier::day_zero:
        case chrono_specifier::day_space: format_day(ctx, ymd.day(), specs); return;
        // --- day of the week ---
        case chrono_specifier::weekday_brief:
        case chrono_specifier::weekday_full:
        case chrono_specifier::weekday_1_7:
        case chrono_specifier::weekday_0_6: format_weekday(ctx, std::chrono::weekday{ymd}, specs); return;
        // --- day/week of the year ---
        case chrono_specifier::day_of_the_year: format_day_of_the_year(ctx.out(), ymd); return;
        // --- date ---
        case chrono_specifier::year_month_day: format_yyyy_mm_dd(ctx.out(), ymd); return;
        case chrono_specifier::month_day_year: format_mm_dd_yy(ctx.out(), ymd); return;
        default: break;
    }
    std::tm tm{};
    make_tm_for_date(tm, ymd);
    format_locale(ctx, tm, specs);
}

// --- time of day ---

template<typename StrTy>
void format_hours(StrTy& out, std::chrono::hours h) {
    const auto hours = h.count();
    assert(hours >= 0);
    if (hours >= 100) { sconv::fmt_integer(out, hours / 100); }
    append_2digs(out, hours % 100);
}

template<typename StrTy>
void format_hours_12(StrTy& out, std::chrono::hours h) {
    const int hours = static_cast<int>(h.count() % 24);
    assert(hours >= 0);
    const int hours_12 = hours <= 12 ? hours : hours - 12;
    append_2digs(out, hours_12 > 0 ? hours_12 : 12);
}

template<typename StrTy>
void format_am_pm(StrTy& out, std::chrono::hours h) {
    using char_type = typename StrTy::value_type;
    const int hours = static_cast<int>(h.count() % 24);
    assert(hours >= 0);
    out += hours < 12 ? string_literal<char_type, 'A', 'M'>{}() : string_literal<char_type, 'P', 'M'>{}();
}

template<typename StrTy>
void format_minutes(StrTy& out, std::chrono::minutes m) {
    const auto minutes = m.count();
    assert(minutes >= 0 && minutes < 60);
    append_2digs(out, static_cast<int>(minutes));
}

template<typename FmtCtx, typename Duration>
void format_seconds(FmtCtx& ctx, std::chrono::hh_mm_ss<Duration> hms, fmt_opts opts) {
    const auto seconds = hms.seconds().count();
    assert(seconds >= 0 && seconds < 60);
    append_2digs(ctx.out(), static_cast<int>(seconds));
    if constexpr (std::chrono::hh_mm_ss<Duration>::fractional_width != 0) {
        const auto subsecs = static_cast<long long>(hms.subseconds().count());
        using char_type = typename FmtCtx::char_type;
        const char_type dec_point = !!(opts.flags & fmt_flags::localize) ?
                                        std::use_facet<std::numpunct<char_type>>(*ctx.locale()).decimal_point() :
                                        static_cast<char_type>('.');
        ctx.out() += dec_point;
        sconv::fmt_integer(ctx.out(), subsecs,
                           fmt_opts(fmt_flags::leading_zeroes, -1, std::chrono::hh_mm_ss<Duration>::fractional_width));
    }
}

template<typename StrTy, typename Duration>
void format_hh_mm(StrTy& out, std::chrono::hh_mm_ss<Duration> hms) {
    format_hours(out, hms.hours());
    out += ':';
    format_minutes(out, hms.minutes());
}

template<typename FmtCtx, typename Duration>
void format_hh_mm_ss(FmtCtx& ctx, std::chrono::hh_mm_ss<Duration> hms, fmt_opts opts) {
    format_hours(ctx.out(), hms.hours());
    ctx.out() += ':';
    format_minutes(ctx.out(), hms.minutes());
    ctx.out() += ':';
    format_seconds(ctx, hms, opts);
}

template<typename Duration>
void make_tm_for_time(std::tm& tm, std::chrono::hh_mm_ss<Duration> hms) {
    tm.tm_hour = static_cast<int>(hms.hours().count() % 24);
    tm.tm_min = static_cast<int>(hms.minutes().count());
    tm.tm_sec = static_cast<int>(hms.seconds().count());
}

template<typename FmtCtx, typename Duration>
void format_time(FmtCtx& ctx, std::chrono::hh_mm_ss<Duration> hms, const chrono_specs& specs) {
    if (hms.is_negative()) { ctx.out() += '-'; }
    if (specs.modifier == '\0') {
        const bool is_classic = is_locale_classic(ctx.locale(), specs.opts);
        switch (specs.spec) {
            case chrono_specifier::hours: format_hours(ctx.out(), hms.hours()); return;
            case chrono_specifier::hours_12: format_hours_12(ctx.out(), hms.hours()); return;
            case chrono_specifier::minutes: format_minutes(ctx.out(), hms.minutes()); return;
            case chrono_specifier::seconds: format_seconds(ctx, hms, specs.opts); return;
            case chrono_specifier::hours_am_pm: {
                if (is_classic) {
                    format_am_pm(ctx.out(), hms.hours());
                    return;
                }
            } break;
            case chrono_specifier::hours_minutes: format_hh_mm(ctx.out(), hms); return;
            case chrono_specifier::hours_minutes_seconds: format_hh_mm_ss(ctx, hms, specs.opts); return;
            default: break;
        }
    }
    std::tm tm{};
    make_tm_for_time(tm, hms);
    format_locale(ctx, tm, specs);
}

// --- date & time ---

template<typename FmtCtx, typename Duration>
void format_date_time(FmtCtx& ctx, std::chrono::sys_time<Duration> t, const chrono_specs& specs) {
    const auto days = std::chrono::floor<std::chrono::days>(t);
    if (specs.spec >= chrono_specifier::century && specs.spec <= chrono_specifier::locale_date) {
        format_date(ctx, std::chrono::year_month_day{days}, specs);
        return;
    }
    if (specs.spec >= chrono_specifier::hours && specs.spec <= chrono_specifier::locale_time) {
        format_time(ctx, std::chrono::hh_mm_ss{t - days}, specs);
        return;
    }
    std::tm tm{};
    make_tm_for_date(tm, std::chrono::year_month_day{days});
    make_tm_for_time(tm, std::chrono::hh_mm_ss{t - days});
    format_locale(ctx, tm, specs);
}

template<typename FmtCtx, typename Duration>
void format_yyyy_mm_dd_hh_mm_ss(FmtCtx& ctx, std::chrono::sys_time<Duration> t, fmt_opts opts) {
    const auto days = std::chrono::floor<std::chrono::days>(t);
    format_yyyy_mm_dd(ctx.out(), std::chrono::year_month_day{days});
    ctx.out() += ' ';
    format_hh_mm_ss(ctx, std::chrono::hh_mm_ss{t - days}, opts);
}

template<typename StrTy>
void format_time_zone(StrTy& out, std::chrono::seconds offset, const chrono_specs& specs) {
    const std::chrono::hh_mm_ss hms{offset};
    out += hms.is_negative() ? '-' : '+';
    fmt_chrono::append_2digs(out, static_cast<int>(hms.hours().count() % 100));
    if (specs.modifier != '\0') { out += ':'; }
    fmt_chrono::append_2digs(out, static_cast<int>(hms.minutes().count()));
}

template<typename StrTy>
void format_tz_abbrev_dispatch(StrTy& out, std::string_view abbrev, std::true_type /* same char type */) {
    out += abbrev;
}

template<typename StrTy>
void format_tz_abbrev_dispatch(StrTy& out, std::string_view abbrev, std::false_type /* same char type */) {
    for (const std::uint8_t ch : abbrev) { out += static_cast<typename StrTy::value_type>(ch); }
}

template<typename StrTy>
void format_tz_abbrev(StrTy& out, std::string_view abbrev) {
    format_tz_abbrev_dispatch(out, abbrev, std::is_same<typename StrTy::value_type, char>());
}

// --------------------------

template<typename Ty, typename = void>
struct is_floating_point_duration : std::false_type {};
template<typename Rep, typename Period>
struct is_floating_point_duration<std::chrono::duration<Rep, Period>,
                                  std::enable_if_t<std::is_floating_point<Rep>::value>> : std::true_type {};

template<typename Period, typename = void>
struct duration_suffix_writer {
    template<typename StrTy>
    void operator()(StrTy& out) const {
        out += '[';
        sconv::fmt_integer(out, Period::type::num);
        out += '/';
        sconv::fmt_integer(out, Period::type::den);
        out += string_literal<typename StrTy::value_type, ']', 's'>{}();
    }
};

template<typename Period>
struct duration_suffix_writer<Period, std::enable_if_t<Period::type::den == 1>> {
    template<typename StrTy>
    void operator()(StrTy& out) const {
        out += '[';
        sconv::fmt_integer(out, Period::type::num);
        out += string_literal<typename StrTy::value_type, ']', 's'>{}();
    }
};

#define UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(ratio, ...) \
    template<> \
    struct duration_suffix_writer<ratio> { \
        template<typename StrTy> \
        void operator()(StrTy& out) const { \
            out += string_literal<typename StrTy::value_type, __VA_ARGS__>{}(); \
        } \
    }
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::atto, 'a', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::femto, 'f', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::pico, 'p', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::nano, 'n', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::micro, 'u', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::milli, 'm', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::centi, 'c', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::deci, 'd', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::ratio<1>, 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::deca, 'd', 'a', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::hecto, 'h', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::kilo, 'k', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::mega, 'M', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::giga, 'G', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::tera, 'T', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::peta, 'P', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::exa, 'E', 's');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::ratio<60>, 'm', 'i', 'n');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::ratio<3600>, 'h');
UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX(std::ratio<86400>, 'd');
#undef UXS_FMT_IMPLEMENT_CHRONO_DURATION_SUFFIX

template<typename FmtCtx, typename Rep, typename Period>
void format_duration_default(FmtCtx& ctx, std::chrono::duration<Rep, Period> d, fmt_opts opts) {
    to_string_append(ctx.out(), *ctx.locale(), d.count(), fmt_opts(opts.flags, opts.prec));
    fmt_chrono::duration_suffix_writer<typename Period::type>{}(ctx.out());
}

// --------------------------

template<typename DerivedFormatterTy, typename Ty, typename CharT>
struct chrono_formatter {
 private:
    friend DerivedFormatterTy;
    chrono_formatter() = default;

    fmt_opts opts_;
    std::basic_string_view<CharT> fmt_;

    template<typename FmtCtx>
    void format_impl(FmtCtx& ctx, const Ty& val) const {
        if (fmt_.empty()) {
            DerivedFormatterTy::template format_value_default<FmtCtx>(ctx, val, opts_);
            return;
        }
        auto it0 = fmt_.begin();
        auto it = it0;
        while (true) {
            char modifier = '\0';
            const auto result = parse_format_spec(it, fmt_.end(), modifier);
            if (result.second == chrono_specifier::end_of_format) { break; }
            if (result.second != chrono_specifier::ordinary_char) {
                ctx.out() += to_string_view(it0, it);
                it0 = result.first;
                switch (result.second) {
                    case chrono_specifier::percent: ctx.out() += '%'; break;
                    case chrono_specifier::new_line: ctx.out() += '\n'; break;
                    case chrono_specifier::tab: ctx.out() += '\t'; break;
                    default: {
                        const char spec_char = static_cast<char>(*(result.first - 1));
                        const chrono_specs specs{result.second, spec_char, modifier, opts_};
                        DerivedFormatterTy::template format_value<FmtCtx>(ctx, val, specs);
                    } break;
                }
            }
            it = result.first;
        }
        ctx.out() += to_string_view(it0, fmt_.end());
    }

 public:
    template<typename ParseCtx>
    constexpr typename ParseCtx::iterator parse(ParseCtx& ctx) {
        auto it = ctx.begin();
        if (*it != ':') { return it; }
        it = ParseCtx::parse_standard(ctx, it + 1, opts_);
        if ((!is_floating_point_duration<Ty>::value && opts_.prec >= 0) ||
            !!(opts_.flags & ~(fmt_flags::adjust_field | fmt_flags::localize))) {
            ParseCtx::report_syntax_error();
        }
        if (it == ctx.end() || *it != '%') { return it; }
        const auto first = it;
        while (true) {
            char modifier = '\0';
            const auto result = parse_format_spec(it, ctx.end(), modifier);
            if (result.second == chrono_specifier::end_of_format) { break; }
            switch (result.second) {
                case chrono_specifier::percent:
                case chrono_specifier::new_line:
                case chrono_specifier::tab: break;
                default: {
                    if (!DerivedFormatterTy::check_spec(result.second)) { report_unacceptable_specifier_error(); }
                } break;
            }
            it = result.first;
        }
        fmt_ = to_string_view(first, it);
        return it;
    }

    template<typename FmtCtx>
    void format(FmtCtx& ctx, const Ty& val) const {
        if (opts_.width == 0) {
            format_impl(ctx, val);
            return;
        }
        basic_dynbuffer<CharT> buf;
        auto buf_ctx = ctx.rebind(buf);
        format_impl(buf_ctx, val);
        const auto fn = [&buf](typename FmtCtx::output_type& out) { out.append(buf.data(), buf.size()); };
        append_adjusted(ctx.out(), fn, buf.size(), opts_);
    }
};

}  // namespace fmt_chrono

template<typename CharT, typename Rep, typename Period>
struct formatter<std::chrono::duration<Rep, Period>, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::duration<Rep, Period>, CharT>,
                                   std::chrono::duration<Rep, Period>, CharT> {
 private:
    using value_type = std::chrono::duration<Rep, Period>;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::hours && spec <= fmt_chrono::chrono_specifier::unit_suffix;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type d, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec == fmt_chrono::chrono_specifier::ticks) {
            to_string_append(ctx.out(), *ctx.locale(), d.count(), fmt_opts(specs.opts.flags, specs.opts.prec));
        } else if (specs.spec == fmt_chrono::chrono_specifier::unit_suffix) {
            fmt_chrono::duration_suffix_writer<typename Period::type>{}(ctx.out());
        } else {
            fmt_chrono::format_time(ctx, std::chrono::hh_mm_ss{d}, specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type d, fmt_opts opts) {
        fmt_chrono::format_duration_default(ctx, d, opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::year, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year, CharT>, std::chrono::year, CharT> {
 private:
    using value_type = std::chrono::year;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::year_month, CharT>;
    friend struct formatter<std::chrono::year_month_day_last, CharT>;
    friend struct formatter<std::chrono::year_month_weekday, CharT>;
    friend struct formatter<std::chrono::year_month_weekday_last, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::year_yyyy;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type y, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_year(ctx, y, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type y, fmt_opts) {
        fmt_chrono::format_year_yyyy(ctx.out(), y);
        if (y.ok()) { return; }
        ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i', 'd',
                                    ' ', 'y', 'e', 'a', 'r'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::month, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::month, CharT>, std::chrono::month, CharT> {
 private:
    using value_type = std::chrono::month;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::month_day, CharT>;
    friend struct formatter<std::chrono::month_day_last, CharT>;
    friend struct formatter<std::chrono::month_weekday, CharT>;
    friend struct formatter<std::chrono::month_weekday_last, CharT>;
    friend struct formatter<std::chrono::year_month, CharT>;
    friend struct formatter<std::chrono::year_month_weekday, CharT>;
    friend struct formatter<std::chrono::year_month_weekday_last, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::month_brief && spec <= fmt_chrono::chrono_specifier::month_mm;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type m, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_month(ctx, m, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type m, fmt_opts opts) {
        if (m.ok()) {
            if (fmt_chrono::is_locale_classic(ctx.locale(), opts)) {
                fmt_chrono::format_month_brief(ctx.out(), m);
                return;
            }
            std::tm tm{};
            tm.tm_mon = static_cast<int>(static_cast<unsigned>(m) - 1);
            fmt_chrono::format_locale(ctx, tm, 'b', '\0', opts);
            return;
        }
        sconv::fmt_integer(ctx.out(), static_cast<unsigned>(m));
        ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i', 'd',
                                    ' ', 'm', 'o', 'n', 't', 'h'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::day, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::day, CharT>, std::chrono::day, CharT> {
 private:
    using value_type = std::chrono::day;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::month_day, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::day_zero && spec <= fmt_chrono::chrono_specifier::day_space;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type d, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_day(ctx, d, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type d, fmt_opts) {
        fmt_chrono::format_day_dd(ctx.out(), d);
        if (d.ok()) { return; }
        ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i', 'd',
                                    ' ', 'd', 'a', 'y'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::weekday, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::weekday, CharT>, std::chrono::weekday, CharT> {
 private:
    using value_type = std::chrono::weekday;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::weekday_indexed, CharT>;
    friend struct formatter<std::chrono::weekday_last, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::weekday_brief && spec <= fmt_chrono::chrono_specifier::weekday_0_6;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type wd, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_weekday(ctx, wd, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type wd, fmt_opts opts) {
        if (wd.ok()) {
            if (fmt_chrono::is_locale_classic(ctx.locale(), opts)) {
                fmt_chrono::format_weekday_brief(ctx.out(), wd);
                return;
            }
            std::tm tm{};
            tm.tm_wday = static_cast<int>(wd.c_encoding());
            fmt_chrono::format_locale(ctx, tm, 'a', '\0', opts);
            return;
        }
        sconv::fmt_integer(ctx.out(), wd.c_encoding());
        ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i', 'd',
                                    ' ', 'w', 'e', 'e', 'k', 'd', 'a', 'y'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::weekday_indexed, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::weekday_indexed, CharT>, std::chrono::weekday_indexed, CharT> {
 private:
    using value_type = std::chrono::weekday_indexed;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::month_weekday, CharT>;
    friend struct formatter<std::chrono::year_month_weekday, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::weekday_brief && spec <= fmt_chrono::chrono_specifier::weekday_0_6;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type wdi, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_weekday(ctx, wdi.weekday(), specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type wdi, fmt_opts opts) {
        formatter<std::chrono::weekday, CharT>::format_value_default(ctx, wdi.weekday(), opts);
        ctx.out() += '[';
        if (wdi.index() >= 1 && wdi.index() <= 5) {
            ctx.out() += '0' + wdi.index();
        } else {
            sconv::fmt_integer(ctx.out(), wdi.index());
            ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i',
                                        'd', ' ', 'i', 'n', 'd', 'e', 'x'>{}();
        }
        ctx.out() += ']';
    }
};

template<typename CharT>
struct formatter<std::chrono::weekday_last, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::weekday_last, CharT>, std::chrono::weekday_last, CharT> {
 private:
    using value_type = std::chrono::weekday_last;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::month_weekday_last, CharT>;
    friend struct formatter<std::chrono::year_month_weekday_last, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::weekday_brief && spec <= fmt_chrono::chrono_specifier::weekday_0_6;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type wdl, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_weekday(ctx, wdl.weekday(), specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type wdl, fmt_opts opts) {
        formatter<std::chrono::weekday, CharT>::format_value_default(ctx, wdl.weekday(), opts);
        ctx.out() += string_literal<CharT, '[', 'l', 'a', 's', 't', ']'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::month_day, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::month_day, CharT>, std::chrono::month_day, CharT> {
 private:
    using value_type = std::chrono::month_day;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::month_brief && spec <= fmt_chrono::chrono_specifier::day_space;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type md, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec >= fmt_chrono::chrono_specifier::month_brief &&
            specs.spec <= fmt_chrono::chrono_specifier::month_mm) {
            fmt_chrono::format_month(ctx, md.month(), specs);
        } else {
            fmt_chrono::format_day(ctx, md.day(), specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type md, fmt_opts opts) {
        formatter<std::chrono::month, CharT>::format_value_default(ctx, md.month(), opts);
        ctx.out() += '/';
        formatter<std::chrono::day, CharT>::format_value_default(ctx, md.day(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::month_day_last, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::month_day_last, CharT>, std::chrono::month_day_last, CharT> {
 private:
    using value_type = std::chrono::month_day_last;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::year_month_day_last, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::month_brief && spec <= fmt_chrono::chrono_specifier::day_space;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type mdl, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec >= fmt_chrono::chrono_specifier::month_brief &&
            specs.spec <= fmt_chrono::chrono_specifier::month_mm) {
            fmt_chrono::format_month(ctx, mdl.month(), specs);
        } else {
            fmt_chrono::format_month_day_last(ctx, mdl.month(), specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type mdl, fmt_opts opts) {
        formatter<std::chrono::month, CharT>::format_value_default(ctx, mdl.month(), opts);
        ctx.out() += string_literal<CharT, '/', 'l', 'a', 's', 't'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::month_weekday, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::month_weekday, CharT>, std::chrono::month_weekday, CharT> {
 private:
    using value_type = std::chrono::month_weekday;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return (spec >= fmt_chrono::chrono_specifier::month_brief && spec <= fmt_chrono::chrono_specifier::month_mm) ||
               (spec >= fmt_chrono::chrono_specifier::weekday_brief &&
                spec <= fmt_chrono::chrono_specifier::weekday_0_6);
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type mw, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec >= fmt_chrono::chrono_specifier::month_brief &&
            specs.spec <= fmt_chrono::chrono_specifier::month_mm) {
            fmt_chrono::format_month(ctx, mw.month(), specs);
        } else {
            fmt_chrono::format_weekday(ctx, mw.weekday_indexed().weekday(), specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type mw, fmt_opts opts) {
        formatter<std::chrono::month, CharT>::format_value_default(ctx, mw.month(), opts);
        ctx.out() += '/';
        formatter<std::chrono::weekday_indexed, CharT>::format_value_default(ctx, mw.weekday_indexed(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::month_weekday_last, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::month_weekday_last, CharT>, std::chrono::month_weekday_last,
                                   CharT> {
 private:
    using value_type = std::chrono::month_weekday_last;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return (spec >= fmt_chrono::chrono_specifier::month_brief && spec <= fmt_chrono::chrono_specifier::month_mm) ||
               (spec >= fmt_chrono::chrono_specifier::weekday_brief &&
                spec <= fmt_chrono::chrono_specifier::weekday_0_6);
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type mwl, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec >= fmt_chrono::chrono_specifier::month_brief &&
            specs.spec <= fmt_chrono::chrono_specifier::month_mm) {
            fmt_chrono::format_month(ctx, mwl.month(), specs);
        } else {
            fmt_chrono::format_weekday(ctx, mwl.weekday_last().weekday(), specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type mwl, fmt_opts opts) {
        formatter<std::chrono::month, CharT>::format_value_default(ctx, mwl.month(), opts);
        ctx.out() += '/';
        formatter<std::chrono::weekday_last, CharT>::format_value_default(ctx, mwl.weekday_last(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::year_month, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year_month, CharT>, std::chrono::year_month, CharT> {
 private:
    using value_type = std::chrono::year_month;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::month_mm;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type ym, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec >= fmt_chrono::chrono_specifier::century &&
            specs.spec <= fmt_chrono::chrono_specifier::year_yyyy) {
            fmt_chrono::format_year(ctx, ym.year(), specs);
        } else {
            fmt_chrono::format_month(ctx, ym.month(), specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type ym, fmt_opts opts) {
        formatter<std::chrono::year, CharT>::format_value_default(ctx, ym.year(), opts);
        ctx.out() += '/';
        formatter<std::chrono::month, CharT>::format_value_default(ctx, ym.month(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::year_month_day, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year_month_day, CharT>, std::chrono::year_month_day, CharT> {
 private:
    using value_type = std::chrono::year_month_day;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::locale_date;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type ymd, const fmt_chrono::chrono_specs& specs) {
        if (!ymd.ok()) { fmt_chrono::report_out_of_bounds_error(); }
        fmt_chrono::format_date(ctx, ymd, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type ymd, fmt_opts) {
        fmt_chrono::format_yyyy_mm_dd(ctx, ymd);
        if (ymd.ok()) { return; }
        ctx.out() += string_literal<CharT, ' ', 'i', 's', ' ', 'n', 'o', 't', ' ', 'a', ' ', 'v', 'a', 'l', 'i', 'd',
                                    ' ', 'd', 'a', 't', 'e'>{}();
    }
};

template<typename CharT>
struct formatter<std::chrono::year_month_day_last, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year_month_day_last, CharT>, std::chrono::year_month_day_last,
                                   CharT> {
 private:
    using value_type = std::chrono::year_month_day_last;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::locale_date;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type ymdl, const fmt_chrono::chrono_specs& specs) {
        if (!ymdl.ok()) { fmt_chrono::report_out_of_bounds_error(); }
        fmt_chrono::format_date(ctx, ymdl, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type ymdl, fmt_opts opts) {
        formatter<std::chrono::year, CharT>::format_value_default(ctx, ymdl.year(), opts);
        ctx.out() += '/';
        formatter<std::chrono::month_day_last, CharT>::format_value_default(ctx, ymdl.month_day_last(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::year_month_weekday, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year_month_weekday, CharT>, std::chrono::year_month_weekday,
                                   CharT> {
 private:
    using value_type = std::chrono::year_month_weekday;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::locale_date;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type ymw, const fmt_chrono::chrono_specs& specs) {
        if (!ymw.ok()) { fmt_chrono::report_out_of_bounds_error(); }
        fmt_chrono::format_date(ctx, std::chrono::sys_days{ymw}, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type ymw, fmt_opts opts) {
        formatter<std::chrono::year, CharT>::format_value_default(ctx, ymw.year(), opts);
        ctx.out() += '/';
        formatter<std::chrono::month, CharT>::format_value_default(ctx, ymw.month(), opts);
        ctx.out() += '/';
        formatter<std::chrono::weekday_indexed, CharT>::format_value_default(ctx, ymw.weekday_indexed(), opts);
    }
};

template<typename CharT>
struct formatter<std::chrono::year_month_weekday_last, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::year_month_weekday_last, CharT>,
                                   std::chrono::year_month_weekday_last, CharT> {
 private:
    using value_type = std::chrono::year_month_weekday_last;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::century && spec <= fmt_chrono::chrono_specifier::locale_date;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type ymwl, const fmt_chrono::chrono_specs& specs) {
        if (!ymwl.ok()) { fmt_chrono::report_out_of_bounds_error(); }
        fmt_chrono::format_date(ctx, std::chrono::sys_days{ymwl}, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type ymwl, fmt_opts opts) {
        formatter<std::chrono::year, CharT>::format_value_default(ctx, ymwl.year(), opts);
        ctx.out() += '/';
        formatter<std::chrono::month, CharT>::format_value_default(ctx, ymwl.month(), opts);
        ctx.out() += '/';
        formatter<std::chrono::weekday_last, CharT>::format_value_default(ctx, ymwl.weekday_last(), opts);
    }
};

template<typename CharT, typename Duration>
struct formatter<std::chrono::hh_mm_ss<Duration>, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::hh_mm_ss<Duration>, CharT>, std::chrono::hh_mm_ss<Duration>,
                                   CharT> {
 private:
    using value_type = std::chrono::hh_mm_ss<Duration>;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec >= fmt_chrono::chrono_specifier::hours && spec <= fmt_chrono::chrono_specifier::locale_time;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type hms, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_time(ctx, hms, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type hms, fmt_opts opts) {
        fmt_chrono::format_hh_mm_ss(ctx, hms, opts);
    }
};

template<typename CharT, typename Duration, bool PrintZoneByDefault>
struct formatter<fmt_chrono::local_time_format_t<Duration, PrintZoneByDefault>, CharT>
    : fmt_chrono::chrono_formatter<formatter<fmt_chrono::local_time_format_t<Duration, PrintZoneByDefault>, CharT>,
                                   fmt_chrono::local_time_format_t<Duration, PrintZoneByDefault>, CharT> {
 private:
    using value_type = fmt_chrono::local_time_format_t<Duration, PrintZoneByDefault>;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec != fmt_chrono::chrono_specifier::ticks && spec != fmt_chrono::chrono_specifier::unit_suffix;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type t, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec == fmt_chrono::chrono_specifier::time_zone) {
            fmt_chrono::format_time_zone(ctx.out(), t.tz_offset, specs);
        } else if (specs.spec == fmt_chrono::chrono_specifier::time_zone_abbreviation) {
            fmt_chrono::format_tz_abbrev(ctx.out(), t.tz_abbrev);
        } else {
            fmt_chrono::format_date_time(ctx, t.time, specs);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type t, fmt_opts opts) {
        fmt_chrono::format_yyyy_mm_dd_hh_mm_ss(ctx, t.time, opts);
        if constexpr (PrintZoneByDefault) {
            ctx.out() += ' ';
            fmt_chrono::format_tz_abbrev(ctx.out(), t.tz_abbrev);
        }
    }
};

template<typename CharT, typename Duration>
struct formatter<std::chrono::sys_time<Duration>, CharT> : formatter<fmt_chrono::local_time_format_t<Duration>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::sys_time<Duration> t) const {
        using formatter_type = formatter<fmt_chrono::local_time_format_t<Duration>, CharT>;
        formatter_type::format(ctx, {t, std::string("UTC")});
    }
};

template<typename CharT, typename Duration>
struct formatter<std::chrono::local_time<Duration>, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::local_time<Duration>, CharT>,
                                   std::chrono::local_time<Duration>, CharT> {
 private:
    using value_type = std::chrono::local_time<Duration>;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec != fmt_chrono::chrono_specifier::ticks && spec != fmt_chrono::chrono_specifier::unit_suffix &&
               spec != fmt_chrono::chrono_specifier::time_zone &&
               spec != fmt_chrono::chrono_specifier::time_zone_abbreviation;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type t, const fmt_chrono::chrono_specs& specs) {
        fmt_chrono::format_date_time(ctx, std::chrono::sys_time<Duration>{t.time_since_epoch()}, specs);
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type t, fmt_opts opts) {
        fmt_chrono::format_yyyy_mm_dd_hh_mm_ss(ctx, std::chrono::sys_time<Duration>{t.time_since_epoch()}, opts);
    }
};

#if _MSC_VER >= 1930 || __GLIBCXX__ >= 20240904
template<typename CharT, typename Duration>
struct formatter<std::chrono::utc_time<Duration>, CharT> : formatter<fmt_chrono::local_time_format_t<Duration>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::utc_time<Duration> t) const {
        using formatter_type = formatter<fmt_chrono::local_time_format_t<Duration>, CharT>;
        formatter_type::format(ctx, {std::chrono::utc_clock::to_sys(t), std::string("UTC")});
    }
};

template<typename CharT, typename Duration>
struct formatter<std::chrono::tai_time<Duration>, CharT> : formatter<fmt_chrono::local_time_format_t<Duration>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::tai_time<Duration> t) const {
        using formatter_type = formatter<fmt_chrono::local_time_format_t<Duration>, CharT>;
        formatter_type::format(
            ctx, {std::chrono::sys_time<Duration>{t.time_since_epoch()} - std::chrono::days(4383), std::string("TAI")});
    }
};

template<typename CharT, typename Duration>
struct formatter<std::chrono::gps_time<Duration>, CharT> : formatter<fmt_chrono::local_time_format_t<Duration>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::gps_time<Duration> t) const {
        using formatter_type = formatter<fmt_chrono::local_time_format_t<Duration>, CharT>;
        formatter_type::format(
            ctx, {std::chrono::sys_time<Duration>{t.time_since_epoch()} + std::chrono::days(3657), std::string("GPS")});
    }
};
#endif

namespace fmt_chrono {
template<typename Clock, typename Duration>
auto cast_to_system_clock(std::chrono::time_point<Clock, Duration> t) -> decltype(Clock::to_sys(t)) {
    return Clock::to_sys(t);
}
template<typename Clock, typename Duration>
auto cast_to_system_clock(std::chrono::time_point<Clock, Duration> t)
    -> decltype(decltype(Clock::to_utc(t))::clock::to_sys(Clock::to_utc(t))) {
    return decltype(Clock::to_utc(t))::clock::to_sys(Clock::to_utc(t));
}
}  // namespace fmt_chrono

template<typename CharT, typename Duration>
struct formatter<std::chrono::file_time<Duration>, CharT> : formatter<std::chrono::sys_time<Duration>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::file_time<Duration> t) const {
        formatter<std::chrono::sys_time<Duration>, CharT>::format(ctx, fmt_chrono::cast_to_system_clock(t));
    }
};

#if _MSC_VER >= 1930 || __GLIBCXX__ >= 20240904
template<typename CharT>
struct formatter<std::chrono::sys_info, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::sys_info, CharT>, std::chrono::sys_info, CharT> {
 private:
    using value_type = std::chrono::sys_info;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;
    friend struct formatter<std::chrono::local_info, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec == fmt_chrono::chrono_specifier::time_zone ||
               spec == fmt_chrono::chrono_specifier::time_zone_abbreviation;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type si, const fmt_chrono::chrono_specs& specs) {
        if (specs.spec == fmt_chrono::chrono_specifier::time_zone) {
            fmt_chrono::format_time_zone(ctx.out(), si.offset, specs);
        } else {
            fmt_chrono::format_tz_abbrev(ctx.out(), si.abbrev);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type si, fmt_opts opts) {
        ctx.out() += string_literal<CharT, 'b', 'e', 'g', 'i', 'n', ':', ' '>{}();
        fmt_chrono::format_yyyy_mm_dd_hh_mm_ss(ctx, std::chrono::sys_time<std::chrono::seconds>{si.begin}, opts);
        ctx.out() += string_literal<CharT, ',', ' ', 'e', 'n', 'd', ':', ' '>{}();
        fmt_chrono::format_yyyy_mm_dd_hh_mm_ss(ctx, std::chrono::sys_time<std::chrono::seconds>{si.end}, opts);
        ctx.out() += string_literal<CharT, ',', ' ', 'o', 'f', 'f', 's', 'e', 't', ':', ' '>{}();
        fmt_chrono::format_duration_default(ctx, si.offset, opts);
        ctx.out() += string_literal<CharT, ',', ' ', 's', 'a', 'v', 'e', ':', ' '>{}();
        fmt_chrono::format_duration_default(ctx, si.save, opts);
        ctx.out() += string_literal<CharT, ',', ' ', 'a', 'b', 'b', 'r', 'e', 'v', ':', ' '>{}();
        fmt_chrono::format_tz_abbrev(ctx.out(), si.abbrev);
    }
};

template<typename CharT>
struct formatter<std::chrono::local_info, CharT>
    : fmt_chrono::chrono_formatter<formatter<std::chrono::local_info, CharT>, std::chrono::local_info, CharT> {
 private:
    using value_type = std::chrono::local_info;
    friend struct fmt_chrono::chrono_formatter<formatter, value_type, CharT>;

    static constexpr bool check_spec(fmt_chrono::chrono_specifier spec) {
        return spec == fmt_chrono::chrono_specifier::time_zone ||
               spec == fmt_chrono::chrono_specifier::time_zone_abbreviation;
    }

    template<typename FmtCtx>
    static void format_value(FmtCtx& ctx, value_type li, const fmt_chrono::chrono_specs& specs) {
        if (li.result != std::chrono::local_info::unique) {
            fmt_chrono::report_cannot_print_non_unique_local_info_error();
        }
        if (specs.spec == fmt_chrono::chrono_specifier::time_zone) {
            fmt_chrono::format_time_zone(ctx.out(), li.first.offset, specs);
        } else {
            fmt_chrono::format_tz_abbrev(ctx.out(), li.first.abbrev);
        }
    }

    template<typename FmtCtx>
    static void format_value_default(FmtCtx& ctx, value_type li, fmt_opts opts) {
        ctx.out() += string_literal<CharT, 'r', 'e', 's', 'u', 'l', 't', ':', ' '>{}();
        switch (li.result) {
            case std::chrono::local_info::unique: {
                ctx.out() += string_literal<CharT, 'u', 'n', 'i', 'q', 'u', 'e'>{}();
            } break;
            case std::chrono::local_info::nonexistent: {
                ctx.out() += string_literal<CharT, 'n', 'o', 'n', 'e', 'x', 'i', 's', 't', 'e', 'n', 't'>{}();
            } break;
            case std::chrono::local_info::ambiguous: {
                ctx.out() += string_literal<CharT, 'a', 'm', 'b', 'i', 'g', 'u', 'o', 'u', 's'>{}();
            } break;
            default: {
                sconv::fmt_integer(ctx.out(), li.result);
            } break;
        }
        ctx.out() += string_literal<CharT, ',', ' ', 'f', 'i', 'r', 's', 't', ':', ' ', '('>{}();
        formatter<std::chrono::sys_info, CharT>::format_value_default(ctx, li.first, opts);
        ctx.out() += ')';
        if (li.result != std::chrono::local_info::unique) {
            ctx.out() += string_literal<CharT, ',', ' ', 's', 'e', 'c', 'o', 'n', 'd', ':', ' ', '('>{}();
            formatter<std::chrono::sys_info, CharT>::format_value_default(ctx, li.second, opts);
            ctx.out() += ')';
        }
    }
};

template<typename CharT, typename Duration, typename TimeZonePtr>
struct formatter<std::chrono::zoned_time<Duration, TimeZonePtr>, CharT>
    : formatter<fmt_chrono::local_time_format_t<std::common_type_t<Duration, std::chrono::seconds>, true>, CharT> {
    template<typename FmtCtx>
    void format(FmtCtx& ctx, std::chrono::zoned_time<Duration, TimeZonePtr> t) const {
        using common_duration_type = std::common_type_t<Duration, std::chrono::seconds>;
        using formatter_type = formatter<fmt_chrono::local_time_format_t<common_duration_type, true>, CharT>;
        auto zone_info = t.get_info();
        formatter_type::format(ctx, {std::chrono::sys_time<Duration>{t.get_local_time().time_since_epoch()},
                                     std::move(zone_info.abbrev), zone_info.offset});
    }
};
#endif

}  // namespace uxs
