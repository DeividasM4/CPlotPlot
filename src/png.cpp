#include <cplotplot/error.hpp>
#include <cplotplot/image.hpp>

#include "deflate.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace cplotplot {

namespace {

void put32(std::string& out, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) {
        out.push_back(static_cast<char>((v >> s) & 0xFFu));
    }
}

void chunk(std::string& out, std::string_view type, std::string_view data) {
    put32(out, static_cast<std::uint32_t>(data.size()));
    std::string body(type);
    body.append(data);
    out += body;
    put32(out, detail::crc32(body));
}

/// The Paeth predictor (PNG specification, 9.4).
int paeth(int left, int up, int corner) {
    const int p = left + up - corner;
    const int a = std::abs(p - left);
    const int b = std::abs(p - up);
    const int c = std::abs(p - corner);
    if (a <= b && a <= c) return left;
    return b <= c ? up : corner;
}

/// The scan lines, each with the filter that gives the smallest sum of
/// absolute differences (the PNG specification's suggestion).
std::string filtered(const std::string& raw, std::size_t row,
                     std::size_t bpp) {
    std::string out;
    out.reserve(raw.size() + raw.size() / row);
    std::array<std::string, 5> tries;
    for (std::string& t : tries) t.resize(row);
    const std::string zero(row, '\0');
    for (std::size_t at = 0; at < raw.size(); at += row) {
        const char* cur = raw.data() + at;
        const char* up = at == 0 ? zero.data() : cur - row;
        std::array<long, 5> cost{};
        for (std::size_t i = 0; i < row; ++i) {
            auto u8 = [](char c) { return int{static_cast<unsigned char>(c)}; };
            const int v = u8(cur[i]);
            const int l = i >= bpp ? u8(cur[i - bpp]) : 0;
            const int u = u8(up[i]);
            const int c = i >= bpp ? u8(up[i - bpp]) : 0;
            const std::array<int, 5> guess{0, l, u, (l + u) / 2,
                                           paeth(l, u, c)};
            for (std::size_t f = 0; f < 5; ++f) {
                const int d = (v - guess[f]) & 0xFF;
                tries[f][i] = static_cast<char>(d);
                cost[f] += d < 128 ? d : 256 - d;
            }
        }
        const auto best = static_cast<std::size_t>(
            std::min_element(cost.begin(), cost.end()) - cost.begin());
        out.push_back(static_cast<char>(best));
        out += tries[best];
    }
    return out;
}

}  // namespace

Color Image::at(int x, int y) const {
    const std::size_t i =
        4 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
             static_cast<std::size_t>(x));
    return {rgba[i], rgba[i + 1], rgba[i + 2], rgba[i + 3]};
}

Expected<std::string> write_png(const Image& image, double dpi) {
    const auto w = static_cast<std::size_t>(std::max(image.width, 0));
    const auto h = static_cast<std::size_t>(std::max(image.height, 0));
    if (w == 0 || h == 0 || image.width > kMaxImageSide ||
        image.height > kMaxImageSide || image.rgba.size() != 4 * w * h) {
        return unexpected(Error{code::kImageInvalid,
                                "image: size and pixel data do not match"});
    }
    bool opaque = true;
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        opaque = opaque && image.rgba[i] == 255;
    }
    const std::size_t bpp = opaque ? 3 : 4;
    std::string raw;
    raw.reserve(w * h * bpp);
    for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
        for (std::size_t c = 0; c < bpp; ++c) {
            raw.push_back(static_cast<char>(image.rgba[i + c]));
        }
    }
    std::string head;
    put32(head, static_cast<std::uint32_t>(w));
    put32(head, static_cast<std::uint32_t>(h));
    head += '\x08';                    // bits per channel
    head += opaque ? '\x02' : '\x06';  // RGB or RGBA
    head.append(3, '\0');              // deflate, filters, not interlaced

    std::string out = "\x89PNG\r\n\x1A\n";
    chunk(out, "IHDR", head);
    chunk(out, "sRGB", std::string_view("\0", 1));
    if (std::isfinite(dpi) && dpi > 0.0 && dpi < 1e6) {
        std::string phys;
        const auto per_metre =
            static_cast<std::uint32_t>(std::floor(dpi / 0.0254 + 0.5));
        put32(phys, per_metre);
        put32(phys, per_metre);
        phys += '\x01';  // the unit is the metre
        chunk(out, "pHYs", phys);
    }
    chunk(out, "IDAT", detail::zlib_compress(filtered(raw, w * bpp, bpp)));
    chunk(out, "IEND", {});
    return out;
}

}  // namespace cplotplot
