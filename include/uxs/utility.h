#pragma once

#include "type_traits.h"  // IWYU pragma: keep

#include <cstdint>
#include <utility>

#define UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM_(ty, modifiers) \
    modifiers ty operator|(ty lhs, ty rhs) { \
        return static_cast<ty>(static_cast<typename std::underlying_type<ty>::type>(lhs) | \
                               static_cast<typename std::underlying_type<ty>::type>(rhs)); \
    } \
    modifiers ty operator&(ty lhs, ty rhs) { \
        return static_cast<ty>(static_cast<typename std::underlying_type<ty>::type>(lhs) & \
                               static_cast<typename std::underlying_type<ty>::type>(rhs)); \
    } \
    modifiers ty operator^(ty lhs, ty rhs) { \
        return static_cast<ty>(static_cast<typename std::underlying_type<ty>::type>(lhs) ^ \
                               static_cast<typename std::underlying_type<ty>::type>(rhs)); \
    } \
    modifiers ty operator~(ty flags) { \
        return static_cast<ty>(~static_cast<typename std::underlying_type<ty>::type>(flags)); \
    } \
    modifiers bool operator!(ty flags) { return static_cast<typename std::underlying_type<ty>::type>(flags) == 0; } \
    modifiers ty& operator|=(ty& lhs, ty rhs) { return lhs = lhs | rhs; } \
    modifiers ty& operator&=(ty& lhs, ty rhs) { return lhs = lhs & rhs; } \
    modifiers ty& operator^=(ty& lhs, ty rhs) { return lhs = lhs ^ rhs; } \
    static_assert(true, "")
#define UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM(ty)        UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM_(ty, UXS_CONSTEXPR)
#define UXS_IMPLEMENT_FRIEND_BITWISE_OPS_FOR_ENUM(ty) UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM_(ty, friend UXS_CONSTEXPR)

#if __cplusplus < 201703L
namespace est {
namespace detail {
template<std::size_t... Indices>
struct index_sequence {};
template<std::size_t I, std::size_t... Next>
struct make_index_sequence : make_index_sequence<I - 1U, I - 1U, Next...> {};
template<std::size_t... Next>
struct make_index_sequence<0U, Next...> {
    using type = index_sequence<Next...>;
};
}  // namespace detail
}  // namespace est
namespace std {
#    if __cplusplus < 201402L && !defined(__cpp_lib_integer_sequence)
template<std::size_t... Indices>
using index_sequence = est::detail::index_sequence<Indices...>;
template<std::size_t I>
using make_index_sequence = typename est::detail::make_index_sequence<I>::type;
template<typename... Ts>
using index_sequence_for = std::make_index_sequence<sizeof...(Ts)>;
#    endif  // integer sequence
#    if !defined(__cpp_lib_as_const)
template<typename Ty>
std::add_const_t<Ty>& as_const(Ty& t) {
    return t;
}
template<typename Ty>
void as_const(const Ty&&) = delete;
#    endif  // as const
}  // namespace std
#endif  // __cplusplus < 201703L

namespace est {

struct in_place_t {
    explicit constexpr in_place_t() = default;
};

template<typename Ty>
struct in_place_type_t {
    explicit constexpr in_place_type_t() = default;
};

constexpr in_place_t in_place{};
#if __cplusplus >= 201402L
template<typename Ty>
constexpr in_place_type_t<Ty> in_place_type{};
#endif  // __cplusplus >= 201402L

template<typename... V>
struct sum {};
template<typename V>
struct sum<V> : std::integral_constant<typename V::value_type, V::value> {};
template<typename V1, typename V2, typename... Rest>
struct sum<V1, V2, Rest...> : std::integral_constant<typename V1::value_type, V1::value + sum<V2, Rest...>::value> {};

template<typename... V>
struct minimum {};
template<typename V>
struct minimum<V> : V {};
template<typename V1, typename V2, typename... Rest>
struct minimum<V1, V2, Rest...> : minimum<std::conditional_t<(V1::value < V2::value), V1, V2>, Rest...> {};

template<typename... V>
struct maximum {};
template<typename V>
struct maximum<V> : V {};
template<typename V1, typename V2, typename... Rest>
struct maximum<V1, V2, Rest...> : maximum<std::conditional_t<(V1::value < V2::value), V2, V1>, Rest...> {};

#if __cplusplus >= 201402L
template<typename... V>
constexpr auto sum_v = sum<V...>::value;
template<typename... V>
constexpr auto minimum_v = minimum<V...>::value;
template<typename... V>
constexpr auto maximum_v = maximum<V...>::value;
#endif  // __cplusplus >= 201402L

constexpr unsigned bit(unsigned n) { return 1U << n; }
constexpr unsigned genmask(unsigned h, unsigned l) { return (1U << h) + (1U << h) - (1U << l); }

template<typename Ty, typename = std::enable_if_t<std::is_integral<Ty>::value>>
UXS_CONSTEXPR bool is_odd(Ty v) noexcept {
    return (v & 1) != 0;
}

struct identity {
    using is_transparent = int;
    template<typename Ty>
    UXS_CONSTEXPR auto operator()(Ty&& v) const -> decltype(std::forward<Ty>(v)) {
        return std::forward<Ty>(v);
    }
};

struct true_fn {
    using is_transparent = int;
    template<typename... Ty>
    UXS_CONSTEXPR bool operator()(const Ty&...) const {
        return true;
    }
};

struct grow {
    using is_transparent = int;
    template<typename TyL, typename TyR>
    UXS_CONSTEXPR TyL& operator()(TyL& lhs, const TyR& rhs) const {
        return lhs += rhs;
    }
};

template<std::size_t Alignment>
struct align_up {
    template<std::size_t V>
    using type = std::integral_constant<std::size_t, (V + Alignment - 1) & ~(Alignment - 1)>;
    UXS_CONSTEXPR std::size_t operator()(std::size_t v) const noexcept {
        return (v + Alignment - 1) & ~(Alignment - 1);
    }
};

namespace detail {
template<typename... Ts>
UXS_CONSTEXPR void dummy_variadic(Ts&&...) {}
#if __cplusplus < 201703L
template<typename Ty>
bool and_variadic(const Ty& v1) {
    return !!v1;
}
template<typename Ty, typename... Ts>
bool and_variadic(const Ty& v1, const Ts&... vn) {
    return (!!v1 && and_variadic(vn...));
}
template<typename Ty>
bool or_variadic(const Ty& v1) {
    return !!v1;
}
template<typename Ty, typename... Ts>
bool or_variadic(const Ty& v1, const Ts&... vn) {
    return (!!v1 || or_variadic(vn...));
}
#else   // __cplusplus < 201703L
template<typename Ty, typename... Ts>
constexpr bool and_variadic(const Ty& v1, const Ts&... vn) {
    return (!!v1 && ... && !!vn);
}
template<typename Ty, typename... Ts>
constexpr bool or_variadic(const Ty& v1, const Ts&... vn) {
    return (!!v1 || ... || !!vn);
}
#endif  // __cplusplus < 201703L
}  // namespace detail

}  // namespace est

namespace uxs {

template<typename Ty, std::size_t Offset, typename MemberTy>
Ty* get_containing_record(MemberTy* member_ptr) {
    return reinterpret_cast<Ty*>(reinterpret_cast<std::uint8_t*>(member_ptr) - Offset);
}

}  // namespace uxs
