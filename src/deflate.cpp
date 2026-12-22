#include "deflate.hpp"

#include <cplotplot/assert.hpp>

#include <limits>

// miniz is compiled here under other names (miniz_names.hpp), so it cannot
// clash with a copy of miniz in the program that uses the library.
#include "miniz_names.hpp"
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#define MINIZ_NO_ARCHIVE_APIS
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <miniz.c>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace cplotplot::detail {

namespace {

const unsigned char* bytes(std::string_view s) noexcept {
    return reinterpret_cast<const unsigned char*>(s.data());
}

}  // namespace

std::string zlib_compress(std::string_view data) {
    CPLOTPLOT_ASSERT(data.size() < std::numeric_limits<mz_uint32>::max() / 2,
                     "too much data for one stream");
    mz_ulong size = mz_compressBound(static_cast<mz_ulong>(data.size()));
    std::string out(size, '\0');
    const int status = mz_compress2(
        reinterpret_cast<unsigned char*>(out.data()), &size, bytes(data),
        static_cast<mz_ulong>(data.size()), MZ_BEST_COMPRESSION);
    CPLOTPLOT_ASSERT(status == MZ_OK, "compression failed");
    out.resize(size);
    return out;
}

std::uint32_t crc32(std::string_view data) noexcept {
    return static_cast<std::uint32_t>(
        mz_crc32(MZ_CRC32_INIT, bytes(data), data.size()));
}

}  // namespace cplotplot::detail
