#pragma once

#include <atomic>
#include <cassert>
#include <cstddef>
#include <memory>
#include <utility>

namespace uxs {

template<typename Ty>
class cow_ptr {
 private:
    struct object_body_t {
        std::atomic<std::size_t> ref_count{1};
        Ty obj;
        template<typename... Args>
        explicit object_body_t(Args&&... args) : obj(std::forward<Args>(args)...) {}
    };

 public:
    template<typename... Args>
    explicit cow_ptr(Args&&... args) : ptr_(::new object_body_t(std::forward<Args>(args)...)) {}

    ~cow_ptr() { unref(); }

    cow_ptr(const cow_ptr& other) noexcept : ptr_(other.ptr_) { ref(); }

    cow_ptr(cow_ptr&& other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    cow_ptr& operator=(const cow_ptr& other) noexcept {
        if (&other == this) { return *this; }
        reset(other.ptr_);
        ref();
        return *this;
    }

    cow_ptr& operator=(cow_ptr&& other) noexcept {
        if (&other == this) { return *this; }
        reset(other.ptr_);
        other.ptr_ = nullptr;
        return *this;
    }

    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    void detach() {
        if (ptr_ != nullptr && ptr_->ref_count > 1) { do_detach(); }
    }

    const Ty& operator*() const noexcept {
        assert(ptr_ != nullptr);
        return ptr_->obj;
    }

    Ty& operator*() {
        assert(ptr_ != nullptr);
        if (ptr_->ref_count > 1) { do_detach(); }
        return ptr_->obj;
    }

    const Ty* operator->() const noexcept { return std::addressof(**this); }
    Ty* operator->() { return std::addressof(**this); }

    friend bool operator==(const cow_ptr& lhs, const cow_ptr& rhs) noexcept { return lhs.ptr_ == rhs.ptr_; }
    friend bool operator!=(const cow_ptr& lhs, const cow_ptr& rhs) noexcept { return !(lhs == rhs); }

 private:
    object_body_t* ptr_;

    void ref() noexcept {
        if (ptr_ != nullptr) { ++ptr_->ref_count; }
    }

    void unref() noexcept {
        if (ptr_ != nullptr && --ptr_->ref_count == 0) { delete ptr_; }
    }

    void reset(object_body_t* ptr) noexcept {
        unref();
        ptr_ = ptr;
    }

    void do_detach() { reset(::new object_body_t(ptr_->obj)); }
};

template<typename Ty, typename... Args>
cow_ptr<Ty> make_cow(Args&&... args) {
    return cow_ptr<Ty>(std::forward<Args>(args)...);
}

}  // namespace uxs
