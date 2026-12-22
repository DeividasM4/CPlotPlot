#pragma once
/// @file
/// A small PNG reader for tests, written from the PNG specification; it
/// shares no code with the writer.

#include <cplotplot/pixels.hpp>

#include <doctest/doctest.h>

#define MINIZ_NO_STDIO
#define MINIZ_NO_ARCHIVE_APIS
#include <miniz.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace cplotplot::test {

inline std::uint32_t u32(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v = (v << 8) | static_cast<unsigned char>(s[at + i]);
    }
    return v;
}

/// Decode a PNG with 8 bits per channel, or with a colour table and 8 bits
/// per pixel (checks every CRC).
inline Image decode_png(const std::string& png) {
    REQUIRE(png.substr(0, 8) == "\x89PNG\r\n\x1A\n");
    Image im;
    std::size_t bpp = 0;
    std::string packed, table, alphas;
    for (std::size_t at = 8; at < png.size();) {
        const std::size_t n = u32(png, at);
        const std::string type = png.substr(at + 4, 4);
        const std::string data = png.substr(at + 8, n);
        const std::string crced = png.substr(at + 4, n + 4);
        CHECK(u32(png, at + 8 + n) ==
              mz_crc32(MZ_CRC32_INIT,
                       reinterpret_cast<const unsigned char*>(crced.data()),
                       crced.size()));
        if (type == "IHDR") {
            im.width = static_cast<int>(u32(data, 0));
            im.height = static_cast<int>(u32(data, 4));
            bpp = data[9] == 6 ? 4 : data[9] == 3 ? 1 : 3;
        }
        if (type == "PLTE") table = data;
        if (type == "tRNS") alphas = data;
        if (type == "IDAT") packed += data;
        at += 12 + n;
    }
    const auto w = static_cast<std::size_t>(im.width);
    const auto h = static_cast<std::size_t>(im.height);
    std::vector<unsigned char> raw(h * (w * bpp + 1));
    mz_ulong size = static_cast<mz_ulong>(raw.size());
    REQUIRE(mz_uncompress(raw.data(), &size,
                          reinterpret_cast<const unsigned char*>(
                              packed.data()),
                          static_cast<mz_ulong>(packed.size())) == MZ_OK);
    REQUIRE(size == raw.size());
    const std::size_t row = w * bpp;
    std::vector<int> prev(row, 0), cur(row, 0);
    for (std::size_t y = 0; y < h; ++y) {
        const unsigned char* in = raw.data() + y * (row + 1);
        for (std::size_t i = 0; i < row; ++i) {
            const int a = i >= bpp ? cur[i - bpp] : 0;
            const int b = prev[i];
            const int c = i >= bpp ? prev[i - bpp] : 0;
            int guess = 0;
            switch (in[0]) {
            case 1: guess = a; break;
            case 2: guess = b; break;
            case 3: guess = (a + b) / 2; break;
            case 4: {
                const int p = a + b - c;
                const int pa = std::abs(p - a), pb = std::abs(p - b),
                          pc = std::abs(p - c);
                guess = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                break;
            }
            default: break;
            }
            cur[i] = (in[1 + i] + guess) & 0xFF;
        }
        for (std::size_t x = 0; bpp == 1 && x < w; ++x) {
            const auto n = static_cast<std::size_t>(cur[x]);
            REQUIRE(3 * n + 2 < table.size());
            for (std::size_t k = 0; k < 3; ++k) {
                im.rgba.push_back(static_cast<std::uint8_t>(table[3 * n + k]));
            }
            im.rgba.push_back(n < alphas.size()
                                  ? static_cast<std::uint8_t>(alphas[n])
                                  : std::uint8_t{255});
        }
        for (std::size_t x = 0; bpp != 1 && x < w; ++x) {
            for (std::size_t k = 0; k < 4; ++k) {
                im.rgba.push_back(static_cast<std::uint8_t>(
                    k < bpp ? cur[x * bpp + k] : 255));
            }
        }
        prev = cur;
    }
    return im;
}

}  // namespace cplotplot::test
