#include "writer_common.hpp"

#include <cplotplot/error.hpp>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace cplotplot::detail {

namespace {

/// A malformed sheet; the layout never builds one.
Unexpected<Error> sheet_error(std::string message) {
    return unexpected(Error{code::kSheetInvalid, std::move(message)});
}

bool coordinate_ok(double v) noexcept {
    return std::isfinite(v) && std::abs(v) <= kMaxCoordinateMm;
}

bool point_ok(Point p) noexcept {
    return coordinate_ok(p.x) && coordinate_ok(p.y);
}

bool positive_ok(double v) noexcept {
    return std::isfinite(v) && v > 0.0 && v <= kMaxCoordinateMm;
}

Expected<void> check_path(const PathItem& p, std::size_t index) {
    const std::string where = "sheet item " + std::to_string(index);
    if (!point_ok(p.start)) {
        return sheet_error(where + ": path start not finite or too large");
    }
    for (const Segment& s : p.segments) {
        const bool cubic = s.kind == SegmentKind::Cubic;
        if (!point_ok(s.to) || (cubic && (!point_ok(s.c1) || !point_ok(s.c2)))) {
            return sheet_error(where + ": path point not finite or too large");
        }
    }
    if (p.stroke) {
        if (!positive_ok(p.stroke->width_mm)) {
            return sheet_error(where + ": line width not finite or not > 0");
        }
        double sum = 0.0;
        for (const double d : p.stroke->dash_mm) {
            if (!coordinate_ok(d) || d < 0.0) {
                return sheet_error(where + ": dash length not finite or < 0");
            }
            sum += d;
        }
        const double offset = p.stroke->dash_offset_mm;
        if (p.stroke->dash_mm.size() % 2 != 0 ||
            (!p.stroke->dash_mm.empty() && !(sum > 0.0)) ||
            !std::isfinite(offset) || offset < 0.0) {
            return sheet_error(where + ": dash list not in pairs, all zero "
                                       "or with a bad offset");
        }
    }
    return {};
}

Expected<void> check_clip(const std::optional<Rect>& clip,
                          std::size_t index) {
    if (!clip) return {};
    if (!point_ok({clip->x, clip->y}) || !coordinate_ok(clip->width) ||
        !coordinate_ok(clip->height) || clip->width < 0.0 ||
        clip->height < 0.0) {
        return sheet_error("sheet item " + std::to_string(index) +
                           ": clip rectangle not finite or negative");
    }
    return {};
}

}  // namespace

std::string format_number(double value, int decimals) {
    std::array<char, 64> buf{};
    const auto r = std::to_chars(buf.data(), buf.data() + buf.size(), value,
                                 std::chars_format::fixed, decimals);
    if (r.ec != std::errc{}) return "0";  // unreachable for checked input
    std::string s(buf.data(), r.ptr);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    if (s == "-0") s = "0";
    return s;
}

Expected<std::u32string> decode_utf8(std::string_view utf8) {
    auto invalid = [](std::size_t at, const char* what) {
        return unexpected(Error{
            code::kTextInvalid,
            std::string("the text has ") + what + " at byte " +
                std::to_string(at)});
    };
    std::u32string out;
    std::size_t i = 0;
    const std::size_t n = utf8.size();
    while (i < n) {
        const auto b0 = static_cast<unsigned char>(utf8[i]);
        char32_t c = 0;
        std::size_t len = 1;
        char32_t min = 0;
        if (b0 < 0x80) {
            c = b0;
        } else if ((b0 & 0xE0u) == 0xC0u) {
            c = b0 & 0x1Fu;
            len = 2;
            min = 0x80;
        } else if ((b0 & 0xF0u) == 0xE0u) {
            c = b0 & 0x0Fu;
            len = 3;
            min = 0x800;
        } else if ((b0 & 0xF8u) == 0xF0u) {
            c = b0 & 0x07u;
            len = 4;
            min = 0x10000;
        } else {
            return invalid(i, "an invalid UTF-8 lead byte");
        }
        if (len > n - i) return invalid(i, "a truncated UTF-8 sequence");
        for (std::size_t k = 1; k < len; ++k) {
            const auto b = static_cast<unsigned char>(utf8[i + k]);
            if ((b & 0xC0u) != 0x80u) {
                return invalid(i, "an invalid UTF-8 sequence");
            }
            c = (c << 6) | (b & 0x3Fu);
        }
        if (len > 1 && c < min) return invalid(i, "an overlong UTF-8 form");
        if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
            return invalid(i, "a UTF-8 code that is no Unicode character");
        }
        if (c < 0x20 || (c >= 0x7F && c <= 0x9F)) {
            return invalid(i, "a control character");
        }
        out.push_back(c);
        i += len;
    }
    return out;
}

Expected<void> check_sheet(const Sheet& sheet) {
    if (!positive_ok(sheet.width_mm) || !positive_ok(sheet.height_mm)) {
        return sheet_error("page size not finite, not > 0 or too large");
    }
    for (std::size_t i = 0; i < sheet.items.size(); ++i) {
        const Item& item = sheet.items[i];
        if (const auto* p = std::get_if<PathItem>(&item)) {
            if (Expected<void> ok = check_path(*p, i); !ok) return ok;
            if (Expected<void> ok = check_clip(p->clip, i); !ok) return ok;
        } else if (const auto* m = std::get_if<MarkerItem>(&item)) {
            if (Expected<void> ok = check_path(m->shape, i); !ok) return ok;
            if (Expected<void> ok = check_clip(m->clip, i); !ok) return ok;
            for (const Point q : m->at) {
                if (point_ok(q)) continue;
                return sheet_error("sheet item " + std::to_string(i) +
                                   ": marker position not finite or too "
                                   "large");
            }
        } else if (const auto* g = std::get_if<ImageItem>(&item)) {
            if (Expected<void> ok = check_clip(g->clip, i); !ok) return ok;
            const Image& im = g->pixels;
            if (im.width < 1 || im.height < 1 || im.width > kMaxImageSide ||
                im.height > kMaxImageSide ||
                std::int64_t{im.width} * im.height > kMaxImagePixels ||
                im.rgba.size() != 4 * static_cast<std::size_t>(im.width) *
                                      static_cast<std::size_t>(im.height)) {
                return sheet_error("sheet item " + std::to_string(i) +
                                   ": image without pixels, too large, or "
                                   "size and data do not match");
            }
            if (!point_ok({g->box.x, g->box.y}) ||
                !positive_ok(g->box.width) || !positive_ok(g->box.height)) {
                return sheet_error("sheet item " + std::to_string(i) +
                                   ": image rectangle not finite, too large "
                                   "or not > 0");
            }
        } else {
            const auto& t = std::get<TextItem>(item);
            if (Expected<void> ok = check_clip(t.clip, i); !ok) return ok;
            if (!point_ok(t.at) || !positive_ok(t.size_mm) ||
                !std::isfinite(t.angle_deg)) {
                return sheet_error("sheet item " + std::to_string(i) +
                                   ": text anchor, size or angle not finite, "
                                   "out of range or not > 0");
            }
        }
    }
    return {};
}

namespace {

/// Unit vector at an angle, exact for multiples of 90 degrees.
Point direction(double angle_deg) {
    const double a = std::fmod(angle_deg, 360.0);
    if (a == 0.0) return {1.0, 0.0};
    if (a == 90.0 || a == -270.0) return {0.0, 1.0};
    if (a == 180.0 || a == -180.0) return {-1.0, 0.0};
    if (a == 270.0 || a == -90.0) return {0.0, -1.0};
    const double r = a * std::numbers::pi / 180.0;
    return {std::cos(r), std::sin(r)};
}

}  // namespace

Expected<PlacedText> place_text(const TextItem& item) {
    const FontMetrics& font = builtin_font(item.weight);
    Expected<std::u32string> chars = decode_text(item.text, font);
    if (!chars) return unexpected(std::move(chars).error());
    PlacedText out;
    out.chars = std::move(*chars);
    out.size_mm = item.size_mm;
    out.along = direction(item.angle_deg);
    std::uint64_t units = 0;
    out.glyphs.reserve(out.chars.size());
    for (const char32_t c : out.chars) {
        const std::uint16_t g = font.glyph(c);
        out.glyphs.push_back(g);
        units += font.advance(g);
    }
    const double scale = item.size_mm / static_cast<double>(font.units_per_em());
    const double width = static_cast<double>(units) * scale;
    double dx = 0.0;  // along the text direction
    if (item.h_align == HAlign::Center) dx = -0.5 * width;
    if (item.h_align == HAlign::Right) dx = -width;
    double dy = 0.0;  // along the text's up direction
    const double cap = static_cast<double>(font.cap_height()) * scale;
    if (item.v_align == VAlign::Middle) dy = -0.5 * cap;
    if (item.v_align == VAlign::Top) dy = -cap;
    const Point u = out.along;
    out.origin = Point{item.at.x + dx * u.x - dy * u.y,
                       item.at.y + dx * u.y + dy * u.x};
    return out;
}

// ---- SHA-256 (FIPS 180-4) ------------------------------------------------

namespace {

constexpr std::array<std::uint32_t, 64> kK = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
    0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
    0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
    0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
    0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
    0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
    0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
    0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

constexpr std::uint32_t rotr(std::uint32_t x, int n) noexcept {
    return (x >> n) | (x << (32 - n));
}

void compress(std::array<std::uint32_t, 8>& h, const std::uint8_t* block) {
    std::array<std::uint32_t, 64> w{};
    for (std::size_t i = 0; i < 16; ++i) {
        w[i] = (std::uint32_t{block[4 * i]} << 24) |
               (std::uint32_t{block[4 * i + 1]} << 16) |
               (std::uint32_t{block[4 * i + 2]} << 8) |
               std::uint32_t{block[4 * i + 3]};
    }
    for (std::size_t i = 16; i < 64; ++i) {
        const std::uint32_t s0 =
            rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 =
            rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
    for (std::size_t i = 0; i < 64; ++i) {
        const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const std::uint32_t ch = (e & f) ^ (~e & g);
        const std::uint32_t t1 = hh + s1 + ch + kK[i] + w[i];
        const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t t2 = s0 + maj;
        hh = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

}  // namespace

std::array<std::uint8_t, 32> sha256(std::string_view data) {
    std::array<std::uint32_t, 8> h = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u,
                                      0xa54ff53au, 0x510e527fu, 0x9b05688cu,
                                      0x1f83d9abu, 0x5be0cd19u};
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.data());
    const std::size_t n = data.size();
    std::size_t i = 0;
    for (; i + 64 <= n; i += 64) compress(h, bytes + i);
    std::array<std::uint8_t, 128> tail{};
    const std::size_t rest = n - i;
    for (std::size_t j = 0; j < rest; ++j) tail[j] = bytes[i + j];
    tail[rest] = 0x80;
    const std::size_t tail_len = rest + 9 <= 64 ? 64 : 128;
    const std::uint64_t bits = static_cast<std::uint64_t>(n) * 8u;
    for (std::size_t j = 0; j < 8; ++j) {
        tail[tail_len - 1 - j] = static_cast<std::uint8_t>(bits >> (8 * j));
    }
    compress(h, tail.data());
    if (tail_len == 128) compress(h, tail.data() + 64);
    std::array<std::uint8_t, 32> out{};
    for (std::size_t j = 0; j < 8; ++j) {
        out[4 * j] = static_cast<std::uint8_t>(h[j] >> 24);
        out[4 * j + 1] = static_cast<std::uint8_t>(h[j] >> 16);
        out[4 * j + 2] = static_cast<std::uint8_t>(h[j] >> 8);
        out[4 * j + 3] = static_cast<std::uint8_t>(h[j]);
    }
    return out;
}

}  // namespace cplotplot::detail
