#pragma once

#include "common.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>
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

namespace est {
template<typename... Ts>
struct always_true : std::true_type {};
template<typename Ty, typename... Ts>
struct type_identity {
    using type = Ty;
};
template<typename Ty, typename... Ts>
using type_identity_t = typename type_identity<Ty, Ts...>::type;
}  // namespace est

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
#    if __cplusplus < 201402L
template<bool B, typename Ty = void>
using enable_if_t = typename std::enable_if<B, Ty>::type;
template<typename Ty>
using decay_t = typename std::decay<Ty>::type;
template<typename Ty>
using remove_reference_t = typename std::remove_reference<Ty>::type;
template<typename Ty>
using remove_pointer_t = typename std::remove_pointer<Ty>::type;
template<typename Ty>
using remove_const_t = typename std::remove_const<Ty>::type;
template<typename Ty>
using remove_cv_t = typename std::remove_cv<Ty>::type;
template<typename Ty>
using add_const_t = typename std::add_const<Ty>::type;
template<bool B, typename Ty1, typename Ty2>
using conditional_t = typename std::conditional<B, Ty1, Ty2>::type;
#    endif  // type traits
#    if !defined(__cpp_lib_bool_constant)
template<bool B>
using bool_constant = std::integral_constant<bool, B>;
#    endif  // bool constant
#    if !defined(__cpp_lib_as_const)
template<typename Ty>
std::add_const_t<Ty>& as_const(Ty& t) {
    return t;
}
template<typename Ty>
void as_const(const Ty&&) = delete;
#    endif  // as const
#    if !defined(__cpp_lib_void_t)
template<typename... Ts>
using void_t = typename est::type_identity<void, Ts...>::type;
#    endif  // void_t
#    if __cplusplus < 201402L && !defined(__cpp_lib_integer_sequence)
template<std::size_t... Indices>
using index_sequence = est::detail::index_sequence<Indices...>;
template<std::size_t I>
using make_index_sequence = typename est::detail::make_index_sequence<I>::type;
template<typename... Ts>
using index_sequence_for = std::make_index_sequence<sizeof...(Ts)>;
#    endif  // integer sequence
}  // namespace std
#endif  // __cplusplus < 201703L

#if __cplusplus < 202002L && !defined(__cpp_lib_remove_cvref)
namespace std {
template<typename Ty>
using remove_cvref = std::remove_cv<remove_reference_t<Ty>>;
template<typename Ty>
using remove_cvref_t = typename std::remove_cvref<Ty>::type;
}  // namespace std
#endif  // remove_cvref

namespace est {

constexpr unsigned bit(unsigned n) { return 1U << n; }
constexpr unsigned genmask(unsigned h, unsigned l) { return (1U << h) + (1U << h) - (1U << l); }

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

template<typename Ty, typename... U>
struct is_one_of {};
template<typename Ty, typename U>
struct is_one_of<Ty, U> : std::is_same<Ty, U> {};
template<typename Ty, typename U, typename... Rest>
struct is_one_of<Ty, U, Rest...>
    : std::conditional_t<std::is_same<Ty, U>::value, std::true_type, is_one_of<Ty, Rest...>> {};
#if __cplusplus >= 201402L
template<typename Ty, typename... U>
constexpr bool is_one_of_v = is_one_of<Ty, U...>::value;
#endif  // __cplusplus >= 201402L

template<typename Ty>
using is_boolean = std::is_same<std::remove_cv_t<Ty>, bool>;

template<typename Ty>
using is_character = is_one_of<std::remove_cv_t<Ty>, char,
#if UXS_USE_WCHAR_T != 0
                               wchar_t,
#endif  // UXS_USE_WCHAR_T != 0
#if UXS_USE_CHAR8_T != 0
                               char8_t,
#endif  // UXS_USE_CHAR8_T != 0
                               char16_t, char32_t>;

#if __cplusplus >= 201402L
template<typename Ty>
constexpr bool is_boolean_v = is_boolean<Ty>::value;
template<typename Ty>
constexpr bool is_character_v = is_character<Ty>::value;
#endif  // __cplusplus >= 201402L

template<typename Ty, typename = void>
struct array_element {};
template<typename Ty>
struct array_element<Ty, std::void_t<std::remove_cvref_t<decltype(std::declval<Ty&>()[0])>>> {
    using type = std::remove_cvref_t<decltype(std::declval<Ty&>()[0])>;
};
template<typename Ty>
using array_element_t = typename array_element<Ty>::type;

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
