#pragma once
/// @file
/// Compression for PNG (and later PDF): a thin wrapper around miniz. Not
/// installed.

#include <cstdint>
#include <string>
#include <string_view>

namespace cplotplot::detail {

/// Compress to a zlib stream (RFC 1950).
/// @param data The bytes.
/// @return The compressed bytes; the same input gives the same output.
[[nodiscard]] std::string zlib_compress(std::string_view data);

/// CRC-32 as used by PNG (ISO 3309).
/// @param data The bytes.
/// @return The checksum.
[[nodiscard]] std::uint32_t crc32(std::string_view data) noexcept;

}  // namespace cplotplot::detail
