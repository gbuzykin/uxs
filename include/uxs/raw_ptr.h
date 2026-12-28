#pragma once

#include "type_traits.h"  // IWYU pragma: keep

#include <cassert>
#include <memory>

namespace uxs {

template<typename Ty>
class raw_ptr {
 public:
    raw_ptr() noexcept = default;
    explicit raw_ptr(Ty* ptr) noexcept : ptr_(ptr) {}
    explicit raw_ptr(std::nullptr_t) noexcept : ptr_(nullptr) {}

    raw_ptr& operator=(Ty* ptr) noexcept {
        ptr_ = ptr;
        return *this;
    }

    raw_ptr& operator=(std::nullptr_t) noexcept {
        ptr_ = nullptr;
        return *this;
    }

    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    Ty* get() const noexcept { return ptr_; }

    template<typename Ty_ = Ty>
    std::enable_if_t<!std::is_same<Ty_, void>::value, Ty>& operator*() const noexcept {
        assert(ptr_ != nullptr);
        return *ptr_;
    }

    template<typename Ty_ = Ty>
    std::enable_if_t<!std::is_same<Ty_, void>::value, Ty>* operator->() const noexcept {
        return std::addressof(**this);
    }

    friend bool operator==(raw_ptr lhs, raw_ptr rhs) noexcept { return lhs.ptr_ == rhs.ptr_; }
    friend bool operator!=(raw_ptr lhs, raw_ptr rhs) noexcept { return !(lhs == rhs); }

 private:
    Ty* ptr_;
};

}  // namespace uxs
