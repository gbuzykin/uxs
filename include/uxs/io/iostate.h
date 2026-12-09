#pragma once

#include "uxs/utility.h"

#include <string>
#include <system_error>

namespace uxs {

enum class iomode : unsigned {
    none = 0,
    in = est::bit(0),
    out = est::bit(1),
    truncate = est::bit(2),
    append = est::bit(3),
    create = est::bit(4),
    exclusive = est::bit(5),
    cr_lf = est::bit(6),
#if defined(WIN32)
    text = cr_lf,
#else   // defined(WIN32)
    text = 0,
#endif  // defined(WIN32)
    invert_endian = est::bit(7),
    z_compression = est::bit(8),
    compression_level = est::bit(12),
    compression_level_mask = est::genmask(15, 12),
    parse_ctrl_esc = est::bit(16),
    skip_ctrl_esc = est::bit(17) | est::bit(16),
};
UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM(iomode);

enum class iostate_bits : std::uint8_t {
    good = 0,
    bad = est::bit(0),
    fail = est::bit(1),
    eof = est::bit(2),
};
UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM(iostate_bits);

enum class seekdir : std::uint8_t { beg = 0, end, curr };
UXS_IMPLEMENT_BITWISE_OPS_FOR_ENUM(seekdir);

enum class iobuf_errc { failure = 1 };

UXS_EXPORT const std::error_category& iobuf_category() noexcept;

namespace detail {
std::error_code make_iobuf_error_code();
}

inline std::error_code make_error_code(iobuf_errc e) { return {static_cast<int>(e), iobuf_category()}; }

class UXS_EXPORT iobuf_error : public std::system_error {
 public:
    explicit iobuf_error(const char* message);
    explicit iobuf_error(const std::string& message);
    const char* what() const noexcept override;
};

class iostate {
 public:
    iostate() noexcept = default;
    explicit iostate(iomode mode) noexcept : mode_(mode) {}
    iostate(iomode mode, iostate_bits state) noexcept : mode_(mode), state_(state) {}

    iomode mode() const noexcept { return mode_; }

    iostate_bits rdstate() const noexcept { return state_; }
    bool good() const noexcept { return state_ == iostate_bits::good; }
    bool bad() const noexcept { return !!(state_ & iostate_bits::bad); }
    bool fail() const noexcept { return !!(state_ & (iostate_bits::fail | iostate_bits::bad)); }
    bool eof() const noexcept { return !!(state_ & iostate_bits::eof); }
    explicit operator bool() const noexcept { return !fail(); }

    void setstate(iostate_bits bits) { clear(state_ | bits); }
    void clear() noexcept { state_ = iostate_bits::good; }
    void clear(iostate_bits bits) {
        if (!!(bits & except_mask_)) { throw iobuf_error("iostate::clear"); }
        state_ = bits;
    }

    iostate_bits exceptions() const noexcept { return except_mask_; }
    void exceptions(iostate_bits except_mask) {
        if (!!(state_ & except_mask)) { throw iobuf_error("iostate::exceptions"); }
        except_mask_ = except_mask;
    }

 protected:
    void reset_mode(iomode mode) noexcept { mode_ = mode; }
    void reset_state(iostate_bits bits) noexcept { state_ = bits; }

 private:
    iomode mode_ = iomode::none;
    iostate_bits state_ = iostate_bits::good;
    iostate_bits except_mask_ = iostate_bits::good;
};

namespace detail {
UXS_EXPORT iomode iomode_from_str(const char* mode, iomode default_mode) noexcept;
}

}  // namespace uxs
