#pragma once

#include "common.h"

#include <cstddef>
#include <type_traits>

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
#    endif
#    if !defined(__cpp_lib_bool_constant)
template<bool B>
using bool_constant = std::integral_constant<bool, B>;
#    endif  // bool constant
#    if !defined(__cpp_lib_void_t)
template<typename... Ts>
using void_t = typename est::type_identity<void, Ts...>::type;
#    endif  // void_t
#    if !defined(__cpp_lib_logical_traits)
template<typename... B>
struct conjunction : std::true_type {};
template<typename B>
struct conjunction<B> : B {};
template<typename B, typename... Rest>
struct conjunction<B, Rest...> : std::conditional_t<B::value, std::conjunction<Rest...>, B> {};
template<typename... B>
struct disjunction : std::false_type {};
template<typename B>
struct disjunction<B> : B {};
template<typename B, typename... Rest>
struct disjunction<B, Rest...> : std::conditional_t<B::value, B, std::disjunction<Rest...>> {};
template<typename B>
struct negation : std::bool_constant<!B::value> {};
#        if __cplusplus >= 201402L
template<typename... B>
constexpr bool conjunction_v = conjunction<B...>::value;
template<typename... B>
constexpr bool disjunction_v = disjunction<B...>::value;
template<typename B>
constexpr bool negation_v = negation<B>::value;
#        endif  // __cplusplus >= 201402L
#    endif      // logical traits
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

template<typename Ty, typename = void>
struct is_defined : std::false_type {};
template<typename Ty>
struct is_defined<Ty, std::void_t<typename Ty::type>> : std::true_type {};
#if __cplusplus >= 201402L
template<typename Ty>
constexpr bool is_defined_v = is_defined<Ty>::value;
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

#if __cplusplus < 201703L
template<typename Func, typename... Args>
using invoke_result_t = typename std::result_of<Func(Args...)>::type;
#else   // __cplusplus < 201703L
template<typename Func, typename... Args>
using invoke_result_t = std::invoke_result_t<Func, Args...>;
#endif  // __cplusplus < 201703L

template<std::size_t I, typename... Ts>
struct type_pack_element {};
template<std::size_t I, typename Ty, typename... Rest>
struct type_pack_element<I, Ty, Rest...> : type_pack_element<I - 1, Rest...> {};
template<typename Ty, typename... Rest>
struct type_pack_element<0, Ty, Rest...> {
    using type = Ty;
};
template<std::size_t I, typename... Ts>
using type_pack_element_t = typename type_pack_element<I, Ts...>::type;

template<typename Ty>
using size_of = std::integral_constant<std::size_t, sizeof(Ty)>;
#if __cplusplus >= 201402L
template<typename Ty>
constexpr std::size_t size_of_v = size_of<Ty>::value;
#endif  // __cplusplus >= 201402L

}  // namespace est
