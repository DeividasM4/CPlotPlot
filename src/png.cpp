#include <cplotplot/error.hpp>
#include <cplotplot/image.hpp>

#include "deflate.hpp"
#include "stored_image.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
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

/// Everything before the pixel data.
std::string start(const Image& image, char color_type) {
    std::string head;
    put32(head, static_cast<std::uint32_t>(image.width));
    put32(head, static_cast<std::uint32_t>(image.height));
    head += '\x08';  // bits per channel
    head += color_type;
    head.append(3, '\0');  // deflate, filters, not interlaced
    std::string out = "\x89PNG\r\n\x1A\n";
    chunk(out, "IHDR", head);
    chunk(out, "sRGB", std::string_view("\0", 1));
    return out;
}

/// The pixel data as RGB or RGBA, and the end of the file.
void add_pixels(std::string& out, const Image& image, bool opaque) {
    const std::size_t bpp = opaque ? 3 : 4;
    std::string raw;
    raw.reserve(image.rgba.size() / 4 * bpp);
    for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
        for (std::size_t c = 0; c < bpp; ++c) {
            raw.push_back(static_cast<char>(image.rgba[i + c]));
        }
    }
    chunk(out, "IDAT",
          detail::zlib_compress(detail::png_filtered(
              raw, static_cast<std::size_t>(image.width) * bpp, bpp)));
    chunk(out, "IEND", {});
}

}  // namespace

namespace detail {

// The filter with the smallest sum of absolute differences, as the PNG
// specification suggests.
std::string png_filtered(std::string_view raw, std::size_t row,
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

std::string small_png(const Image& image) {
    const std::optional<Palette> palette = make_palette(image);
    if (!palette) {
        const bool opaque = !see_through(image);
        std::string out = start(image, opaque ? '\x02' : '\x06');
        add_pixels(out, image, opaque);
        return out;
    }
    std::string out = start(image, '\x03');
    std::string rgb, alpha;
    bool opaque = true;
    for (const Color c : palette->colors) {
        rgb += static_cast<char>(c.r);
        rgb += static_cast<char>(c.g);
        rgb += static_cast<char>(c.b);
        alpha += static_cast<char>(c.a);
        opaque = opaque && c.a == 255;
    }
    chunk(out, "PLTE", rgb);
    if (!opaque) chunk(out, "tRNS", alpha);
    // Numbers in a table are not smooth, so the rows stay unfiltered.
    const auto w = static_cast<std::size_t>(image.width);
    std::string rows;
    rows.reserve(palette->index.size() + palette->index.size() / w);
    for (std::size_t at = 0; at < palette->index.size(); at += w) {
        rows.push_back('\0');
        rows.append(palette->index, at, w);
    }
    chunk(out, "IDAT", zlib_compress(rows));
    chunk(out, "IEND", {});
    return out;
}

}  // namespace detail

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
    const bool opaque = !detail::see_through(image);
    std::string out = start(image, opaque ? '\x02' : '\x06');
    if (std::isfinite(dpi) && dpi > 0.0 && dpi < 1e6) {
        std::string phys;
        const auto per_metre =
            static_cast<std::uint32_t>(std::floor(dpi / 0.0254 + 0.5));
        put32(phys, per_metre);
        put32(phys, per_metre);
        phys += '\x01';  // the unit is the metre
        chunk(out, "pHYs", phys);
    }
    add_pixels(out, image, opaque);
    return out;
}

}  // namespace cplotplot
