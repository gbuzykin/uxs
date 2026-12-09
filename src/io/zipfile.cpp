#include "uxs/io/zipfile.h"

#include "uxs/membuffer.h"
#include "uxs/memory.h"
#include "uxs/string_utf.h"

#if UXS_USE_LIBZIP != 0

#    include <zip.h>

using namespace uxs;

struct writing_desc_t {
    explicit writing_desc_t(std::string fname, zip_t* zip_arch) noexcept
        : fname(std::move(fname)), zip_arch(zip_arch) {}
    std::string fname;
    zip_t* zip_arch = nullptr;
    zip_source_t* zip_source = nullptr;
    zipfile_compression zip_compr = zipfile_compression::deflate;
    unsigned zip_compr_level = 0;
};

template<>
UXS_EXPORT bool zipfile::open(ziparch& arch, const char* fname, iomode mode) {
    if (arch.zip_ == nullptr) { return false; }
    close();
    zip_t* zip = static_cast<zip_t*>(arch.zip_);
    if (!!(mode & iomode::out)) {
        mode &= ~iomode::in;
        auto wr_desc = est::make_unique<writing_desc_t>(std::string(fname), zip);
        zip_source_t* source = ::zip_source_buffer_create(nullptr, 0, 0, nullptr);
        if (source == nullptr || ::zip_source_begin_write(source) != 0) {
            ::zip_source_free(source);
            return false;
        }
        wr_desc->zip_source = source;
        zip_fdesc_ = wr_desc.release();
    } else if (!!(mode & iomode::in)) {
        zip_fdesc_ = ::zip_fopen(zip, fname, ZIP_FL_ENC_UTF_8 | ZIP_FL_UNCHANGED);
        if (zip_fdesc_ == nullptr) { return false; }
    } else {
        return false;
    }
    mode_ = mode;
    return true;
}

bool zipfile::open(ziparch& arch, std::uint64_t index, iomode mode) {
    if (arch.zip_ == nullptr) { return false; }
    close();
    if (!(mode & iomode::out) && !!(mode & iomode::in)) {
        zip_t* zip = static_cast<zip_t*>(arch.zip_);
        zip_fdesc_ = ::zip_fopen_index(zip, static_cast<zip_uint64_t>(index), ZIP_FL_UNCHANGED);
        if (zip_fdesc_ == nullptr) { return false; }
    } else {
        return false;
    }
    mode_ = mode;
    return true;
}

void zipfile::close() noexcept {
    if (zip_fdesc_ == nullptr) { return; }
    if (!!(mode_ & iomode::out)) {
        writing_desc_t* wr_desc = static_cast<writing_desc_t*>(zip_fdesc_);
        std::int64_t index = -1;
        if (::zip_source_commit_write(wr_desc->zip_source) == 0) {
            index = ::zip_file_add(wr_desc->zip_arch, wr_desc->fname.c_str(), wr_desc->zip_source, ZIP_FL_ENC_UTF_8);
        }
        if (index >= 0) {
            if (wr_desc->zip_compr != zipfile_compression::deflate || wr_desc->zip_compr_level != 0) {
                ::zip_set_file_compression(
                    wr_desc->zip_arch, index,
                    wr_desc->zip_compr == zipfile_compression::store ? ZIP_CM_STORE : ZIP_CM_DEFLATE,
                    static_cast<zip_uint32_t>(wr_desc->zip_compr_level));
            }
        } else {
            ::zip_source_free(wr_desc->zip_source);
        }
        delete wr_desc;
    } else {
        ::zip_fclose(static_cast<zip_file_t*>(zip_fdesc_));
    }
    zip_fdesc_ = nullptr;
}

int zipfile::read(void* data, std::size_t sz, std::size_t& n_read) {
    if (zip_fdesc_ == nullptr || !(mode_ & iomode::in)) { return -1; }
    const zip_int64_t result = ::zip_fread(static_cast<zip_file_t*>(zip_fdesc_), data, static_cast<zip_uint64_t>(sz));
    if (result < 0) { return -1; }
    n_read = static_cast<std::size_t>(result);
    return 0;
}

int zipfile::write(const void* data, std::size_t sz, std::size_t& n_written) {
    if (zip_fdesc_ == nullptr || !(mode_ & iomode::out)) { return -1; }
    const writing_desc_t* wr_desc = static_cast<const writing_desc_t*>(zip_fdesc_);
    zip_source_t* source = static_cast<zip_source_t*>(wr_desc->zip_source);
    const zip_int64_t result = ::zip_source_write(source, data, static_cast<zip_uint64_t>(sz));
    if (result < 0) { return -1; }
    n_written = static_cast<std::size_t>(result);
    return 0;
}

#else  // UXS_USE_LIBZIP != 0

using namespace uxs;

template<>
UXS_EXPORT bool zipfile::open(ziparch& /*arch*/, const char* /*fname*/, iomode /*mode*/) {
    return false;
}

bool zipfile::open(ziparch& /*arch*/, std::uint64_t /*index*/, iomode /*mode*/) { return false; }

void zipfile::close() noexcept {}
int zipfile::read(void* /*data*/, std::size_t /*sz*/, std::size_t& /*n_read*/) { return -1; }
int zipfile::write(const void* /*data*/, std::size_t /*sz*/, std::size_t& /*n_written*/) { return -1; }

#endif  // UXS_USE_LIBZIP != 0

template<typename NameCharT>
bool zipfile::open(ziparch& arch, const NameCharT* fname, iomode mode) {
    dynbuffer fname_buf;
    utf_string_adapter<char>{}.append(fname_buf, fname);
    fname_buf += '\0';
    return open(arch, fname_buf.data(), mode);
}

void zipfile::set_compression(zipfile_compression compr, unsigned level) {
    if (zip_fdesc_ == nullptr) { return; }
    if (!!(mode_ & iomode::out)) {
        writing_desc_t* wr_desc = static_cast<writing_desc_t*>(zip_fdesc_);
        wr_desc->zip_compr = compr;
        wr_desc->zip_compr_level = level;
    }
}

#define UXS_ZIPFILE_INSTANTIATE_IMPLEMENTATION(char_type) \
    template UXS_EXPORT bool zipfile::open(ziparch& arch, const char_type* fname, iomode mode)
UXS_ZIPFILE_INSTANTIATE_IMPLEMENTATION(wchar_t);
