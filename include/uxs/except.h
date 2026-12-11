#pragma once

#include "common.h"

namespace uxs {

[[noreturn]] UXS_EXPORT void report_too_much_to_allocate_error();
[[noreturn]] UXS_EXPORT void report_index_out_of_range_error();
[[noreturn]] UXS_EXPORT void report_key_not_found_error();
[[noreturn]] UXS_EXPORT void report_inconsistent_allocator_error();
[[noreturn]] UXS_EXPORT void report_inconsistent_iterator_type_error();
[[noreturn]] UXS_EXPORT void report_bad_alloc_error();

}  // namespace uxs
