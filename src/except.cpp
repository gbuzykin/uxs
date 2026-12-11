#include "uxs/except.h"

#include <new>
#include <stdexcept>

void uxs::report_too_much_to_allocate_error() { throw std::length_error("too much to allocate"); }
void uxs::report_index_out_of_range_error() { throw std::out_of_range("index out of range"); }
void uxs::report_key_not_found_error() { throw std::out_of_range("key not found"); }
void uxs::report_inconsistent_allocator_error() { throw std::logic_error("inconsistent allocators"); }
void uxs::report_inconsistent_iterator_type_error() { throw std::logic_error("inconsistent iterator type"); }
void uxs::report_bad_alloc_error() { throw std::bad_alloc(); }
