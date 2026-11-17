#include "uxs/impl/db/value_impl.h"  // IWYU pragma: keep

uxs::db::bad_value_access::bad_value_access(const char* message) : std::runtime_error(message) {}
uxs::db::bad_value_access::bad_value_access(const std::string& message) : std::runtime_error(message) {}
const char* uxs::db::bad_value_access::what() const noexcept { return std::runtime_error::what(); }

void uxs::db::detail::report_not_a_string_error() { throw bad_value_access("not a string"); }
void uxs::db::detail::report_not_an_array_error() { throw bad_value_access("not an array"); }
void uxs::db::detail::report_not_an_object_error() { throw bad_value_access("not an object"); }
void uxs::db::detail::report_bad_value_access_error() { throw bad_value_access("bad value access"); }
void uxs::db::detail::report_value_index_out_of_range_error() { throw bad_value_access("index out of range"); }
void uxs::db::detail::report_value_key_not_found_error() { throw bad_value_access("key not found"); }

UXS_DB_VALUE_INSTANTIATE_IMPLEMENTATION(char, std::allocator<char>);
#if UXS_USE_WCHAR_T != 0
UXS_DB_VALUE_INSTANTIATE_IMPLEMENTATION(wchar_t, std::allocator<wchar_t>);
#endif  // UXS_USE_WCHAR_T != 0
