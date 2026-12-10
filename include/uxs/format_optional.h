#pragma once

#include "format_common.h"

#if __cplusplus < 201703L || !UXS_HAS_INCLUDE(<optional>)
#    error Header file `format_optional.h` requires C++17 and <optional> header
#endif  // __cplusplus < 201703L

#include <optional>

namespace uxs {

template<typename Ty, typename CharT>
struct formatter<std::optional<Ty>, CharT, std::enable_if_t<is_formattable<Ty, CharT>::value>> {
 private:
    formatter_t<Ty, CharT> underlying_;

 public:
    template<typename Formatter_ = formatter_t<Ty, CharT>>
    constexpr std::void_t<decltype(std::declval<Formatter_&>().set_debug_format())> set_debug_format() {
        underlying_.set_debug_format();
    }

    template<typename ParseCtx>
    constexpr typename ParseCtx::iterator parse(ParseCtx& ctx) {
        return underlying_.parse(ctx);
    }

    template<typename FmtCtx>
    void format(FmtCtx& ctx, const std::optional<Ty>& val) const {
        if (val) {
            underlying_.format(ctx, *val);
        } else {
            ctx.out() += string_literal<CharT, 'n', 'u', 'l', 'l', 'o', 'p', 't'>{}();
        }
    }
};

}  // namespace uxs
