#include "uxs/io/ziparch.h"

#include "uxs/membuffer.h"
#include "uxs/string_utf.h"

#include <cstdio>

#if UXS_USE_LIBZIP != 0

#    include <zip.h>

using namespace uxs;

template<>
UXS_EXPORT bool ziparch::open(const char* name, iomode mode) {
    int flags = ZIP_RDONLY;
    if (!!(mode & iomode::out)) {
        flags &= ~ZIP_RDONLY;
        if (!!(mode & iomode::truncate)) { flags |= ZIP_TRUNCATE; }
        if (!!(mode & iomode::create)) {
            flags |= ZIP_CREATE;
            if (!!(mode & iomode::exclusive)) { flags = (flags & ~ZIP_TRUNCATE) | ZIP_EXCL; }
        }
    }
    close();
    zip_ = ::zip_open(name, flags, nullptr);
    return zip_ != nullptr;
}

bool ziparch::open_sourced(const void* data, std::size_t sz) {
    close();
    zip_source_t* source = ::zip_source_buffer_create(nullptr, 0, 0, nullptr);
    if (source == nullptr) { return false; }
    int flags = 0;
    if (data == nullptr) {
        flags |= ZIP_TRUNCATE;
    } else if (::zip_source_begin_write(source) != 0 ||
               ::zip_source_write(source, data, static_cast<zip_uint64_t>(sz)) != static_cast<zip_int64_t>(sz) ||
               ::zip_source_commit_write(source) != 0) {
        ::zip_source_free(source);
        return false;
    }
    ::zip_source_keep(source);
    zip_ = ::zip_open_from_source(source, flags, nullptr);
    if (zip_ == nullptr) {
        ::zip_source_free(source);
        return false;
    }
    zip_source_ = source;
    return true;
}

ziparch_source ziparch::release_source() {
    if (zip_ == nullptr || zip_source_ == nullptr) { return {}; }
    ::zip_close(static_cast<zip_t*>(zip_));
    zip_source_t* source = static_cast<zip_source_t*>(zip_source_);
    ziparch_source result;
    if (::zip_source_open(source) == 0) {
        ::zip_source_seek(source, 0, SEEK_END);
        const zip_int64_t sz = ::zip_source_tell(source);
        if (sz != 0) {
            if (std::unique_ptr<void, void (*)(void*)> data{std::malloc(sz), std::free}) {
                ::zip_source_seek(source, 0, SEEK_SET);
                if (::zip_source_read(source, data.get(), sz) == sz) {
                    result.data_ = data.release();
                    result.size_ = static_cast<std::size_t>(sz);
                }
            }
        }
        ::zip_source_close(source);
    }
    ::zip_source_free(source);
    zip_ = nullptr;
    zip_source_ = nullptr;
    return result;
}

void ziparch::close() noexcept {
    if (zip_ != nullptr) { return; }
    ::zip_close(static_cast<zip_t*>(zip_));
    ::zip_source_free(static_cast<zip_source_t*>(zip_source_));
    zip_ = nullptr;
    zip_source_ = nullptr;
}

template<>
UXS_EXPORT std::int64_t ziparch::add_file(const char* fname, const void* data, std::size_t sz,
                                          zipfile_compression compr, unsigned level) {
    if (zip_ != nullptr) { return -1; }
    zip_t* zip = static_cast<zip_t*>(zip_);
    zip_source_t* source = ::zip_source_buffer_create(nullptr, 0, 0, nullptr);
    std::int64_t index = -1;
    if (source != nullptr && ::zip_source_begin_write(source) == 0 &&
        ::zip_source_write(source, data, static_cast<zip_uint64_t>(sz)) == static_cast<zip_int64_t>(sz) &&
        ::zip_source_commit_write(source) == 0) {
        index = ::zip_file_add(zip, fname, source, ZIP_FL_ENC_UTF_8);
    }
    if (index >= 0) {
        if (compr != zipfile_compression::deflate || level != 0) {
            ::zip_set_file_compression(zip, index, compr == zipfile_compression::store ? ZIP_CM_STORE : ZIP_CM_DEFLATE,
                                       static_cast<zip_uint32_t>(level));
        }
        return index;
    }
    ::zip_source_free(source);
    return -1;
}

template<>
UXS_EXPORT bool ziparch::stat_file(const char* fname, zipfile_info& info) const {
    if (zip_ == nullptr) { return false; }
    zip_t* zip = static_cast<zip_t*>(zip_);
    zip_stat_t stat;
    ::zip_stat_init(&stat);
    if (::zip_stat(zip, fname, ZIP_FL_ENC_UTF_8 | ZIP_FL_UNCHANGED, &stat) != 0) { return false; }
    info.name = stat.name;
    info.index = static_cast<std::uint64_t>(stat.index);
    info.size = static_cast<std::uint64_t>(stat.size);
    info.crc = static_cast<std::uint32_t>(stat.crc);
    return true;
}

bool ziparch::stat_file(std::uint64_t index, zipfile_info& info) const {
    if (zip_ == nullptr) { return false; }
    zip_t* zip = static_cast<zip_t*>(zip_);
    zip_stat_t stat;
    ::zip_stat_init(&stat);
    if (::zip_stat_index(zip, static_cast<zip_uint64_t>(index), ZIP_FL_UNCHANGED, &stat) != 0) { return false; }
    info.name = stat.name;
    info.index = static_cast<std::uint64_t>(stat.index);
    info.size = static_cast<std::uint64_t>(stat.size);
    info.crc = static_cast<std::uint32_t>(stat.crc);
    return true;
}

#else  // UXS_USE_LIBZIP != 0

using namespace uxs;

template<>
UXS_EXPORT bool ziparch::open(const char* /*name*/, iomode /*mode*/) {
    return false;
}

void ziparch::close() noexcept {}

template<>
UXS_EXPORT std::int64_t ziparch::add_file(const char* /*fname*/, const void* /*data*/, std::size_t /*sz*/,
                                          zipfile_compression /*compr*/, unsigned /*level*/) {
    return -1;
}

template<>
UXS_EXPORT bool ziparch::stat_file(const char* /*fname*/, zipfile_info& /*info*/) const {
    return false;
}

bool ziparch::stat_file(std::uint64_t /*index*/, zipfile_info& /*info*/) const { return false; }

#endif  // UXS_USE_LIBZIP != 0

template<typename NameCharT>
bool ziparch::open(const NameCharT* name, iomode mode) {
    dynbuffer name_buf;
    utf_string_adapter<char>{}.append(name_buf, name);
    name_buf += '\0';
    return open(name_buf.data(), mode);
}

template<typename NameCharT>
std::int64_t ziparch::add_file(const NameCharT* fname, const void* data, std::size_t sz, zipfile_compression compr,
                               unsigned level) {
    dynbuffer fname_buf;
    utf_string_adapter<char>{}.append(fname_buf, fname);
    fname_buf += '\0';
    return add_file(fname_buf.data(), data, sz, compr, level);
}

template<typename NameCharT>
bool ziparch::stat_file(const NameCharT* fname, zipfile_info& info) const {
    dynbuffer fname_buf;
    utf_string_adapter<char>{}.append(fname_buf, fname);
    fname_buf += '\0';
    return stat_file(fname_buf.data(), info);
}

#define UXS_ZIPARCH_INSTANTIATE_IMPLEMENTATION(char_type) \
    template UXS_EXPORT bool ziparch::open(const char_type* name, iomode mode); \
    template UXS_EXPORT std::int64_t ziparch::add_file(const char_type* fname, const void* data, std::size_t sz, \
                                                       zipfile_compression compr, unsigned level); \
    template UXS_EXPORT bool ziparch::stat_file(const char_type* fname, zipfile_info& info) const
UXS_ZIPARCH_INSTANTIATE_IMPLEMENTATION(wchar_t);
