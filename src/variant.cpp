#include "uxs/variant.h"

#include "uxs/raii_caller.h"

using namespace uxs;

const char* bad_variant_access::what() const noexcept { return "bad variant access"; }

UXS_IMPLEMENT_VARIANT_TYPE(std::string, nullptr, nullptr);
UXS_IMPLEMENT_VARIANT_TYPE_WITH_STRING_CONVERTER(bool);
UXS_IMPLEMENT_VARIANT_TYPE(std::int32_t, convert_from, convert_to);
UXS_IMPLEMENT_VARIANT_TYPE(std::uint32_t, convert_from, convert_to);
UXS_IMPLEMENT_VARIANT_TYPE(std::int64_t, convert_from, convert_to);
UXS_IMPLEMENT_VARIANT_TYPE(std::uint64_t, convert_from, convert_to);
UXS_IMPLEMENT_VARIANT_TYPE(double, convert_from, convert_to);

detail::variant_vtable_t* variant::vtables_[static_cast<unsigned>(variant_id::max_type_id)] = {};

variant::variant(variant_id_t type, const variant& other) : vtable_(get_vtable(type)) {
    if (vtable_ == nullptr) { return; }
    if (vtable_ == other.vtable_) {
        vtable_->construct_copy(&data_, &other.data_);
    } else {
        void* tgt = vtable_->construct_default(&data_);
        if (other.vtable_ == nullptr) { return; }
        assert(vtable_ != nullptr && other.vtable_ != nullptr);
        try {
            if (vtable_->type > other.vtable_->type) {
                if (vtable_->convert_from != nullptr) {
                    vtable_->convert_from(other.vtable_->type, tgt, other.vtable_->get_value_const_ptr(&other.data_));
                }
            } else if (other.vtable_->convert_to != nullptr) {
                other.vtable_->convert_to(vtable_->type, tgt, other.vtable_->get_value_const_ptr(&other.data_));
            }
        } catch (...) {
            vtable_->destroy(&data_);
            throw;
        }
    }
}

variant& variant::operator=(const variant& other) {
    if (&other == this) { return *this; }
    if (vtable_ == other.vtable_) {
        if (vtable_ != nullptr) { vtable_->assign_copy(&data_, &other.data_); }
    } else {
        if (vtable_ == nullptr) {
            assert(other.vtable_ != nullptr);
            other.vtable_->construct_copy(&data_, &other.data_);
        } else if (other.vtable_ == nullptr) {
            assert(vtable_ != nullptr);
            vtable_->destroy(&data_);
        } else {
            assert(vtable_ != nullptr && other.vtable_ != nullptr);
            detail::variant_storage_t tmp;
            other.vtable_->construct_copy(&tmp, &other.data_);
            vtable_->destroy(&data_);
            other.vtable_->construct_move(&data_, &tmp);
            other.vtable_->destroy(&tmp);
        }
        vtable_ = other.vtable_;
    }
    return *this;
}

variant& variant::operator=(variant&& other) noexcept {
    if (&other == this) { return *this; }
    if (vtable_ == other.vtable_) {
        if (vtable_ != nullptr) { vtable_->assign_move(&data_, &other.data_); }
    } else {
        if (vtable_ != nullptr) { vtable_->destroy(&data_); }
        if (other.vtable_ != nullptr) { other.vtable_->construct_move(&data_, &other.data_); }
        vtable_ = other.vtable_;
    }
    return *this;
}

bool variant::convert(variant_id_t type) {
    auto* tgt_vtable = get_vtable(type);
    if (vtable_ == tgt_vtable) { return true; }
    if (tgt_vtable == nullptr) {
        if (vtable_ != nullptr) { vtable_->destroy(&data_); }
    } else {
        if (vtable_ == nullptr) {
            tgt_vtable->construct_default(&data_);
        } else {
            assert(vtable_ != nullptr && tgt_vtable != nullptr);
            detail::variant_storage_t tmp;
            void* tgt = tgt_vtable->construct_default(&tmp);
            const auto destroy_guard = make_raii_caller(tgt_vtable->destroy, &tmp);
            if (vtable_->type > tgt_vtable->type) {
                if (vtable_->convert_to == nullptr ||
                    !vtable_->convert_to(tgt_vtable->type, tgt, vtable_->get_value_const_ptr(&data_))) {
                    return false;
                }
            } else {
                if (tgt_vtable->convert_from == nullptr ||
                    !tgt_vtable->convert_from(vtable_->type, tgt, vtable_->get_value_const_ptr(&data_))) {
                    return false;
                }
            }
            vtable_->destroy(&data_);
            tgt_vtable->construct_move(&data_, &tmp);
        }
    }
    vtable_ = tgt_vtable;
    return true;
}

bool variant::is_equal_to(const variant& other) const {
    if (vtable_ == other.vtable_) { return vtable_ == nullptr || vtable_->is_equal(&data_, &other.data_); }
    if (vtable_ == nullptr || other.vtable_ == nullptr) { return false; }
    assert(vtable_ != nullptr && other.vtable_ != nullptr);
    detail::variant_storage_t tmp;
    // Two variants are compared as values of type with greater identifier
    if (vtable_->type > other.vtable_->type) {
        if (vtable_->convert_from != nullptr) {
            void* tgt = vtable_->construct_default(&tmp);
            const auto destroy_guard = make_raii_caller(vtable_->destroy, &tmp);
            return vtable_->convert_from(other.vtable_->type, tgt, other.vtable_->get_value_const_ptr(&other.data_)) &&
                   vtable_->is_equal(&tmp, &data_);
        }
    } else if (other.vtable_->convert_from != nullptr) {
        void* tgt = other.vtable_->construct_default(&tmp);
        const auto destroy_guard = make_raii_caller(other.vtable_->destroy, &tmp);
        return other.vtable_->convert_from(vtable_->type, tgt, vtable_->get_value_const_ptr(&data_)) &&
               other.vtable_->is_equal(&tmp, &other.data_);
    }
    return false;
}

namespace uxs {
bibuf& operator>>(bibuf& is, variant& v) {
    variant_id_t type = variant_id::invalid;
    if (!(is >> type)) { return is; }
    auto* tgt_vtable = variant::get_vtable(type);
    if (v.vtable_ != tgt_vtable) {
        v.reset();
        if (tgt_vtable != nullptr) { tgt_vtable->construct_default(&v.data_); }
        v.vtable_ = tgt_vtable;
    }
    if (v.vtable_ != nullptr) { v.vtable_->deserialize(is, &v.data_); }
    return is;
}
biobuf& operator<<(biobuf& os, const variant& v) {
    if (v.vtable_ == nullptr) { return os << variant_id::invalid; }
    os << v.vtable_->type;
    v.vtable_->serialize(os, &v.data_);
    return os;
}
}  // namespace uxs

// --------------------------
// Basic type convertors

bool variant_type_impl<std::int32_t>::convert_from(variant_id_t type, void* to, const void* from) {
    auto& result = *static_cast<std::int32_t*>(to);
    switch (type) {
        case variant_id::string: {
            return !!from_string_v(*static_cast<const std::string*>(from), result);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::int32_t>::convert_to(variant_id_t type, void* to, const void* from) {
    const auto& v = *static_cast<const std::int32_t*>(from);
    switch (type) {
        case variant_id::string: {
            *static_cast<std::string*>(to) = to_string(v);
        } break;
        case variant_id::boolean: {
            *static_cast<bool*>(to) = v != 0;
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::uint32_t>::convert_from(variant_id_t type, void* to, const void* from) {
    auto& result = *static_cast<std::uint32_t*>(to);
    switch (type) {
        case variant_id::string: {
            return !!from_string_v(*static_cast<const std::string*>(from), result);
        } break;
        case variant_id::integer: {
            const auto& v = *static_cast<const std::int32_t*>(from);
            if (v < 0) { return false; }
            result = static_cast<std::uint32_t>(v);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::uint32_t>::convert_to(variant_id_t type, void* to, const void* from) {
    const auto& v = *static_cast<const std::uint32_t*>(from);
    switch (type) {
        case variant_id::string: {
            *static_cast<std::string*>(to) = to_string(v);
        } break;
        case variant_id::boolean: {
            *static_cast<bool*>(to) = v != 0;
        } break;
        case variant_id::integer: {
            if (v > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())) { return false; }
            *static_cast<std::int32_t*>(to) = static_cast<std::int32_t>(v);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::int64_t>::convert_from(variant_id_t type, void* to, const void* from) {
    auto& result = *static_cast<std::int64_t*>(to);
    switch (type) {
        case variant_id::string: {
            return !!from_string_v(*static_cast<const std::string*>(from), result);
        } break;
        case variant_id::integer: {
            result = *static_cast<const std::int32_t*>(from);
        } break;
        case variant_id::unsigned_integer: {
            result = static_cast<std::int64_t>(*static_cast<const std::uint32_t*>(from));
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::int64_t>::convert_to(variant_id_t type, void* to, const void* from) {
    const auto& v = *static_cast<const std::int64_t*>(from);
    switch (type) {
        case variant_id::string: {
            *static_cast<std::string*>(to) = to_string(v);
        } break;
        case variant_id::boolean: {
            *static_cast<bool*>(to) = v != 0;
        } break;
        case variant_id::integer: {
            if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::int32_t>::max()) {
                return false;
            }
            *static_cast<std::int32_t*>(to) = static_cast<std::int32_t>(v);
        } break;
        case variant_id::unsigned_integer: {
            if (v < 0 || v > static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())) { return false; }
            *static_cast<std::uint32_t*>(to) = static_cast<std::uint32_t>(v);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::uint64_t>::convert_from(variant_id_t type, void* to, const void* from) {
    auto& result = *static_cast<std::uint64_t*>(to);
    switch (type) {
        case variant_id::string: {
            return !!from_string_v(*static_cast<const std::string*>(from), result);
        } break;
        case variant_id::integer: {
            const auto& v = *static_cast<const std::int32_t*>(from);
            if (v < 0) { return false; }
            result = static_cast<std::uint64_t>(v);
        } break;
        case variant_id::unsigned_integer: {
            result = *static_cast<const std::uint32_t*>(from);
        } break;
        case variant_id::long_integer: {
            const auto& v = *static_cast<const std::int64_t*>(from);
            if (v < 0) { return false; }
            result = static_cast<std::uint64_t>(v);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<std::uint64_t>::convert_to(variant_id_t type, void* to, const void* from) {
    const auto& v = *static_cast<const std::uint64_t*>(from);
    switch (type) {
        case variant_id::string: {
            *static_cast<std::string*>(to) = to_string(v);
        } break;
        case variant_id::boolean: {
            *static_cast<bool*>(to) = v != 0;
        } break;
        case variant_id::integer: {
            if (v > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) { return false; }
            *static_cast<std::int32_t*>(to) = static_cast<std::int32_t>(v);
        } break;
        case variant_id::unsigned_integer: {
            if (v > std::numeric_limits<std::uint32_t>::max()) { return false; }
            *static_cast<std::uint32_t*>(to) = static_cast<std::uint32_t>(v);
        } break;
        case variant_id::long_integer: {
            if (v > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) { return false; }
            *static_cast<std::int64_t*>(to) = static_cast<std::int64_t>(v);
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<double>::convert_from(variant_id_t type, void* to, const void* from) {
    auto& result = *static_cast<double*>(to);
    switch (type) {
        case variant_id::string: {
            return !!from_string_v(*static_cast<const std::string*>(from), result);
        } break;
        case variant_id::integer: {
            result = *static_cast<const std::int32_t*>(from);
        } break;
        case variant_id::unsigned_integer: {
            result = *static_cast<const std::uint32_t*>(from);
        } break;
        case variant_id::long_integer: {
            result = static_cast<double>(*static_cast<const std::int64_t*>(from));
        } break;
        case variant_id::unsigned_long_integer: {
            result = static_cast<double>(*static_cast<const std::uint64_t*>(from));
        } break;
        default: return false;
    }
    return true;
}

bool variant_type_impl<double>::convert_to(variant_id_t type, void* to, const void* from) {
    const auto& v = *static_cast<const double*>(from);
    switch (type) {
        case variant_id::string: {
            *static_cast<std::string*>(to) = to_string(v);
        } break;
        case variant_id::boolean: {
            *static_cast<bool*>(to) = v != 0;
        } break;
        case variant_id::integer: {
            if (v < std::numeric_limits<std::int32_t>::min() || v > std::numeric_limits<std::int32_t>::max()) {
                return false;
            }
            *static_cast<std::int32_t*>(to) = static_cast<std::int32_t>(v);
        } break;
        case variant_id::unsigned_integer: {
            if (v < 0 || v > std::numeric_limits<std::uint32_t>::max()) { return false; }
            *static_cast<std::uint32_t*>(to) = static_cast<std::uint32_t>(v);
        } break;
        case variant_id::long_integer: {
            // Note that double(2^63 - 1) will be rounded up to 2^63, so maximum is excluded
            if (v < static_cast<double>(std::numeric_limits<std::int64_t>::min()) ||
                v >= static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
                return false;
            }
            *static_cast<std::int64_t*>(to) = static_cast<std::int64_t>(v);
        } break;
        case variant_id::unsigned_long_integer: {
            // Note that double(2^64 - 1) will be rounded up to 2^64, so maximum is excluded
            if (v < 0 || v >= static_cast<double>(std::numeric_limits<std::uint64_t>::max())) { return false; }
            *static_cast<std::uint64_t*>(to) = static_cast<std::uint64_t>(v);
        } break;
        default: return false;
    }
    return true;
}
