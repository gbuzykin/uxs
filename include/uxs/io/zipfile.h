#pragma once

#include "iodevice.h"
#include "ziparch.h"

namespace uxs {

class UXS_EXPORT zipfile : public iodevice {
 public:
    zipfile() noexcept = default;

    template<typename NameCharT>
    zipfile(ziparch& arch, const NameCharT* fname, iomode mode) {
        open(arch, fname, mode);
    }

    template<typename NameCharT>
    zipfile(ziparch& arch, const NameCharT* fname, const char* mode) {
        open(arch, fname, mode);
    }

    zipfile(ziparch& arch, std::uint64_t index, iomode mode) { open(arch, index, mode); }
    zipfile(ziparch& arch, std::uint64_t index, const char* mode) { open(arch, index, mode); }

    ~zipfile() override { close(); }

    zipfile(zipfile&& other) noexcept : mode_(other.mode_), zip_fdesc_(other.zip_fdesc_) {
        other.mode_ = iomode::none;
        other.zip_fdesc_ = nullptr;
    }

    zipfile& operator=(zipfile&& other) noexcept {
        if (&other == this) { return *this; }
        mode_ = other.mode_;
        zip_fdesc_ = other.zip_fdesc_;
        other.mode_ = iomode::none;
        other.zip_fdesc_ = nullptr;
        return *this;
    }

    bool valid() const noexcept { return zip_fdesc_ != nullptr; }
    explicit operator bool() const noexcept { return zip_fdesc_ != nullptr; }

    template<typename NameCharT>
    bool open(ziparch& arch, const NameCharT* fname, iomode mode);

    template<typename NameCharT>
    bool open(ziparch& arch, const NameCharT* fname, const char* mode) {
        return open(arch, fname, detail::iomode_from_str(mode, iomode::none));
    }

    bool open(ziparch& arch, std::uint64_t index, iomode mode);
    bool open(ziparch& arch, std::uint64_t index, const char* mode) {
        return open(arch, index, detail::iomode_from_str(mode, iomode::none));
    }

    void set_compression(zipfile_compression compression, unsigned level = 0);
    void close() noexcept;

    int read(void* data, std::size_t sz, std::size_t& n_read) override;
    int write(const void* data, std::size_t sz, std::size_t& n_written) override;
    int flush() override { return -1; }

 private:
    struct writing_desc_t {
        explicit writing_desc_t(std::string fname, void* zip_arch) noexcept
            : fname(std::move(fname)), zip_arch(zip_arch) {}
        std::string fname;
        void* zip_arch = nullptr;
        void* zip_source = nullptr;
        zipfile_compression zip_compression = zipfile_compression::deflate;
        unsigned zip_compression_level = 0;
    };

    iomode mode_ = iomode::none;
    void* zip_fdesc_ = nullptr;
};

}  // namespace uxs
