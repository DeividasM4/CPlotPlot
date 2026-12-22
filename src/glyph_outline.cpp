#include "glyph_outline.hpp"

#include <cplotplot/assert.hpp>
#include <cplotplot/error.hpp>

#include "sfnt.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>

namespace cplotplot::detail {

namespace {

/// Composite glyphs may refer to other composites; real fonts nest once
/// or twice.
constexpr int kMaxDepth = 6;

/// One point of a contour as stored.
struct RawPoint {
    double x{0.0};
    double y{0.0};
    bool on{false};
};

using RawContours = std::vector<std::vector<RawPoint>>;

Unexpected<Error> bad(const char* what) {
    return unexpected(Error{code::kFontInvalid,
                            std::string("TrueType outline: ") + what});
}

class OutlineReader {
public:
    explicit OutlineReader(std::span<const std::uint8_t> b) : r_(b) {}

    Expected<void> open() {
        const auto count = r_.u16(4);
        if (!count) return bad("truncated header");
        std::optional<SfntTable> head, maxp;
        for (std::size_t i = 0; i < *count; ++i) {
            const std::size_t rec = 12 + 16 * i;
            const auto t = r_.u32(rec);
            const auto off = r_.u32(rec + 8);
            const auto len = r_.u32(rec + 12);
            if (!t || !off || !len || !r_.has(*off, *len)) {
                return bad("bad table directory");
            }
            const SfntTable tb{*off, *len};
            if (*t == tag("head")) head = tb;
            if (*t == tag("maxp")) maxp = tb;
            if (*t == tag("loca")) loca_ = tb;
            if (*t == tag("glyf")) glyf_ = tb;
        }
        if (!head || head->length < 54 || !maxp || maxp->length < 6 ||
            loca_.length == 0) {
            return bad("missing head, maxp or loca table");
        }
        long_loca_ = *r_.i16(head->offset + 50) != 0;
        glyphs_ = *r_.u16(maxp->offset + 4);
        if (loca_.length / (long_loca_ ? 4 : 2) < glyphs_ + 1) {
            return bad("loca table too short");
        }
        return {};
    }

    Expected<void> read(std::uint16_t glyph, int depth, RawContours& out) {
        if (glyph >= glyphs_) return bad("no such glyph");
        if (depth > kMaxDepth) return bad("composite glyphs nested too deep");
        const std::size_t g = glyph;
        std::size_t start = 0, end = 0;
        if (long_loca_) {
            start = *r_.u32(loca_.offset + 4 * g);
            end = *r_.u32(loca_.offset + 4 * g + 4);
        } else {
            start = std::size_t{*r_.u16(loca_.offset + 2 * g)} * 2;
            end = std::size_t{*r_.u16(loca_.offset + 2 * g + 2)} * 2;
        }
        if (start == end) return {};  // no outline, e.g. a space
        if (end < start + 10 || end > glyf_.length) {
            return bad("glyph outside the glyf table");
        }
        const std::size_t at = glyf_.offset + start;
        const std::size_t stop = glyf_.offset + end;
        const int contours = *r_.i16(at);
        if (contours < 0) return composite(at + 10, stop, depth, out);
        return simple(at + 10, stop, static_cast<std::size_t>(contours), out);
    }

private:
    SfntReader r_;
    SfntTable loca_, glyf_;
    bool long_loca_{false};
    std::size_t glyphs_{0};

    Expected<void> simple(std::size_t at, std::size_t stop,
                          std::size_t contours, RawContours& out) {
        if (contours == 0) return {};
        if (at + 2 * contours + 2 > stop) return bad("truncated glyph");
        std::vector<std::size_t> ends(contours);
        for (std::size_t i = 0; i < contours; ++i) {
            ends[i] = *r_.u16(at + 2 * i);
            if (i > 0 && ends[i] <= ends[i - 1]) return bad("contour order");
        }
        const std::size_t n = ends.back() + 1;
        at += 2 * contours;
        at += 2 + std::size_t{*r_.u16(at)};  // skip the hinting program

        std::vector<std::uint8_t> flags;
        flags.reserve(n);
        while (flags.size() < n) {
            if (at >= stop) return bad("truncated flags");
            const std::uint8_t f = r_.byte(at++);
            std::size_t repeat = 1;
            if (f & 0x08u) {
                if (at >= stop) return bad("truncated flags");
                repeat += r_.byte(at++);
            }
            if (repeat > n - flags.size()) return bad("too many flags");
            flags.insert(flags.end(), repeat, f);
        }
        std::vector<RawPoint> pts(n);
        // Coordinates are stored as differences: one byte with a sign flag,
        // two bytes, or "same as before".
        auto axis = [&](std::uint8_t short_bit, std::uint8_t same_bit,
                        double RawPoint::*member) {
            int v = 0;
            for (std::size_t i = 0; i < n; ++i) {
                if (flags[i] & short_bit) {
                    if (at >= stop) return false;
                    const int d = r_.byte(at++);
                    v += (flags[i] & same_bit) ? d : -d;
                } else if (!(flags[i] & same_bit)) {
                    if (at + 2 > stop) return false;
                    v += *r_.i16(at);
                    at += 2;
                }
                pts[i].*member = v;
            }
            return true;
        };
        if (!axis(0x02, 0x10, &RawPoint::x) ||
            !axis(0x04, 0x20, &RawPoint::y)) {
            return bad("truncated coordinates");
        }
        std::size_t first = 0;
        for (const std::size_t e : ends) {
            std::vector<RawPoint> c;
            for (std::size_t i = first; i <= e; ++i) {
                pts[i].on = (flags[i] & 0x01u) != 0;
                c.push_back(pts[i]);
            }
            out.push_back(std::move(c));
            first = e + 1;
        }
        return {};
    }

    Expected<void> composite(std::size_t at, std::size_t stop, int depth,
                             RawContours& out) {
        bool more = true;
        while (more) {
            if (at + 4 > stop) return bad("truncated composite glyph");
            const std::uint16_t f = *r_.u16(at);
            const std::uint16_t part = *r_.u16(at + 2);
            at += 4;
            const bool words = (f & 0x0001u) != 0;
            const std::size_t scale_bytes = (f & 0x0008u)   ? 2
                                            : (f & 0x0040u) ? 4
                                            : (f & 0x0080u) ? 8
                                                            : 0;
            if (at + (words ? 4u : 2u) + scale_bytes > stop) {
                return bad("truncated composite glyph");
            }
            // Offsets by matching points are not used by DejaVu.
            if (!(f & 0x0002u)) return bad("composite by point numbers");
            double dx = 0.0, dy = 0.0;
            if (words) {
                dx = *r_.i16(at);
                dy = *r_.i16(at + 2);
                at += 4;
            } else {
                dx = static_cast<std::int8_t>(r_.byte(at));
                dy = static_cast<std::int8_t>(r_.byte(at + 1));
                at += 2;
            }
            auto f2dot14 = [&] {
                const double v = *r_.i16(at) / 16384.0;
                at += 2;
                return v;
            };
            double a = 1.0, b = 0.0, c = 0.0, d = 1.0;
            if (scale_bytes == 2) {
                a = d = f2dot14();
            } else if (scale_bytes == 4) {
                a = f2dot14();
                d = f2dot14();
            } else if (scale_bytes == 8) {
                a = f2dot14();
                b = f2dot14();
                c = f2dot14();
                d = f2dot14();
            }
            const std::size_t before = out.size();
            if (Expected<void> ok = read(part, depth + 1, out); !ok) {
                return ok;
            }
            for (std::size_t i = before; i < out.size(); ++i) {
                for (RawPoint& p : out[i]) {
                    const double x = a * p.x + c * p.y + dx;
                    const double y = b * p.x + d * p.y + dy;
                    p.x = x;
                    p.y = y;
                }
            }
            more = (f & 0x0020u) != 0;
        }
        return {};
    }
};

Point middle(const RawPoint& a, const RawPoint& b) {
    return {0.5 * (a.x + b.x), 0.5 * (a.y + b.y)};
}

/// TrueType contours may leave out the on-curve point halfway between two
/// control points; put it back.
GlyphContour to_contour(const std::vector<RawPoint>& p) {
    GlyphContour out;
    const std::size_t n = p.size();
    std::size_t first = 0;
    while (first < n && !p[first].on) ++first;
    const bool none_on = first == n;
    if (none_on) first = 0;
    out.start = none_on ? middle(p[n - 1], p[0]) : Point{p[first].x, p[first].y};
    std::optional<RawPoint> control;
    auto emit = [&](Point to) {
        if (control) {
            out.segments.push_back({true, {control->x, control->y}, to});
            control.reset();
        } else {
            out.segments.push_back({false, {}, to});
        }
    };
    for (std::size_t k = none_on ? 0 : 1; k < n; ++k) {
        const RawPoint& q = p[(first + k) % n];
        if (q.on) {
            emit({q.x, q.y});
        } else {
            if (control) emit(middle(*control, q));
            control = q;
        }
    }
    if (control || (!out.segments.empty() &&
                    out.segments.back().to != out.start)) {
        emit(out.start);
    }
    return out;
}

}  // namespace

Expected<std::vector<GlyphContour>> glyph_outline(
    std::span<const std::uint8_t> font, std::uint16_t glyph) {
    OutlineReader reader(font);
    if (Expected<void> ok = reader.open(); !ok) return unexpected(ok.error());
    RawContours raw;
    if (Expected<void> ok = reader.read(glyph, 0, raw); !ok) {
        return unexpected(ok.error());
    }
    std::vector<GlyphContour> out;
    for (const auto& c : raw) {
        if (c.size() >= 2) out.push_back(to_contour(c));
    }
    return out;
}

std::vector<GlyphContour> builtin_outline(FontWeight weight,
                                          std::uint16_t glyph) {
    auto r = glyph_outline(weight == FontWeight::Bold ? dejavu_sans_bold_ttf()
                                                      : dejavu_sans_ttf(),
                           glyph);
    CPLOTPLOT_ASSERT(r.has_value(), "outline of the built-in font");
    return std::move(*r);
}

}  // namespace cplotplot::detail
