#include <cplotplot/font.hpp>

#include <cplotplot/error.hpp>

#include "writer_common.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

namespace cplotplot {

namespace {

/// Bounds-checked big-endian reader over a byte span. Every read checks
/// offset + size <= size() with overflow-safe arithmetic.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> b) noexcept : b_(b) {}

    [[nodiscard]] std::size_t size() const noexcept { return b_.size(); }

    [[nodiscard]] bool has(std::size_t off, std::size_t n) const noexcept {
        return off <= b_.size() && n <= b_.size() - off;
    }

    [[nodiscard]] std::optional<std::uint16_t> u16(std::size_t off) const {
        if (!has(off, 2)) return std::nullopt;
        return static_cast<std::uint16_t>((b_[off] << 8) | b_[off + 1]);
    }

    [[nodiscard]] std::optional<std::int16_t> i16(std::size_t off) const {
        const auto v = u16(off);
        if (!v) return std::nullopt;
        return static_cast<std::int16_t>(*v);
    }

    [[nodiscard]] std::optional<std::uint32_t> u32(std::size_t off) const {
        if (!has(off, 4)) return std::nullopt;
        return (std::uint32_t{b_[off]} << 24) |
               (std::uint32_t{b_[off + 1]} << 16) |
               (std::uint32_t{b_[off + 2]} << 8) | std::uint32_t{b_[off + 3]};
    }

    [[nodiscard]] std::uint8_t byte(std::size_t off) const noexcept {
        return b_[off];  // callers check has() first
    }

private:
    std::span<const std::uint8_t> b_;
};

/// A table's position in the file.
struct Table {
    std::size_t offset{0};
    std::size_t length{0};
};

Unexpected<Error> font_error(const std::string& what) {
    return unexpected(Error{code::kFontInvalid, "TrueType font: " + what});
}

constexpr std::uint32_t tag(const char (&t)[5]) noexcept {
    return (std::uint32_t{static_cast<unsigned char>(t[0])} << 24) |
           (std::uint32_t{static_cast<unsigned char>(t[1])} << 16) |
           (std::uint32_t{static_cast<unsigned char>(t[2])} << 8) |
           std::uint32_t{static_cast<unsigned char>(t[3])};
}

}  // namespace

/// Builds FontMetrics (friend). All checks live here.
class FontParser {
public:
    explicit FontParser(std::span<const std::uint8_t> bytes) : r_(bytes) {}

    Expected<FontMetrics> run() {
        if (Expected<void> ok = directory(); !ok) return unexpected(ok.error());
        FontMetrics m;
        for (auto step : {&FontParser::head, &FontParser::maxp,
                          &FontParser::hhea_hmtx, &FontParser::cmap,
                          &FontParser::os2, &FontParser::cap_from_glyf,
                          &FontParser::post,
                          &FontParser::name}) {
            if (Expected<void> ok = (this->*step)(m); !ok) {
                return unexpected(ok.error());
            }
        }
        return m;
    }

private:
    Reader r_;
    std::optional<Table> head_, hhea_, maxp_, hmtx_, cmap_, os2_, post_,
        name_, loca_, glyf_;
    std::int16_t loc_format_{0};  ///< head.indexToLocFormat
    bool cap_found_{false};       ///< OS/2 gave the capital height

    Expected<void> directory() {
        const auto version = r_.u32(0);
        const auto count = r_.u16(4);
        if (!version || !count) return font_error("truncated header");
        if (*version != 0x00010000u && *version != tag("true")) {
            return font_error("not a TrueType sfnt (version tag)");
        }
        for (std::size_t i = 0; i < *count; ++i) {
            const std::size_t rec = 12 + 16 * i;
            const auto t = r_.u32(rec);
            const auto off = r_.u32(rec + 8);
            const auto len = r_.u32(rec + 12);
            if (!t || !off || !len) return font_error("truncated table directory");
            if (!r_.has(*off, *len)) {
                return font_error("table outside the file");
            }
            const Table tb{*off, *len};
            switch (*t) {
            case tag("head"): head_ = tb; break;
            case tag("hhea"): hhea_ = tb; break;
            case tag("maxp"): maxp_ = tb; break;
            case tag("hmtx"): hmtx_ = tb; break;
            case tag("cmap"): cmap_ = tb; break;
            case tag("OS/2"): os2_ = tb; break;
            case tag("post"): post_ = tb; break;
            case tag("name"): name_ = tb; break;
            case tag("loca"): loca_ = tb; break;
            case tag("glyf"): glyf_ = tb; break;
            default: break;
            }
        }
        if (!head_ || !hhea_ || !maxp_ || !hmtx_ || !cmap_) {
            return font_error("missing head, hhea, maxp, hmtx or cmap table");
        }
        return {};
    }

    Expected<void> head(FontMetrics& m) {
        const std::size_t o = head_->offset;
        if (head_->length < 54) return font_error("head table too short");
        const auto magic = r_.u32(o + 12);
        const auto upem = r_.u16(o + 18);
        if (!magic || *magic != 0x5F0F3CF5u) {
            return font_error("head magic number wrong");
        }
        if (!upem || *upem < 16 || *upem > 16384) {
            return font_error("unitsPerEm outside 16..16384");
        }
        m.units_per_em_ = *upem;
        loc_format_ = *r_.i16(o + 50);  // within the 54 bytes
        for (std::size_t i = 0; i < 4; ++i) {
            m.bbox_[i] = *r_.i16(o + 36 + 2 * i);  // within the 54 bytes
        }
        return {};
    }

    Expected<void> maxp(FontMetrics& m) {
        if (maxp_->length < 6) return font_error("maxp table too short");
        m.glyph_count_ = *r_.u16(maxp_->offset + 4);
        if (m.glyph_count_ == 0) return font_error("no glyphs");
        return {};
    }

    Expected<void> hhea_hmtx(FontMetrics& m) {
        if (hhea_->length < 36) return font_error("hhea table too short");
        const std::size_t o = hhea_->offset;
        m.ascender_ = *r_.i16(o + 4);
        m.descender_ = *r_.i16(o + 6);
        const std::uint16_t long_metrics = *r_.u16(o + 34);
        if (long_metrics == 0 || long_metrics > m.glyph_count_) {
            return font_error("numberOfHMetrics 0 or above numGlyphs");
        }
        if (hmtx_->length / 4 < long_metrics) {
            return font_error("hmtx table too short");
        }
        m.advances_.resize(long_metrics);
        for (std::size_t i = 0; i < long_metrics; ++i) {
            m.advances_[i] = *r_.u16(hmtx_->offset + 4 * i);
        }
        m.cap_height_ = m.ascender_;
        return {};
    }

    /// Choose and read the cmap subtable: format 12 from (3,10) or (0,4)
    /// / (0,6) first, else format 4 from (3,1) or (0,3) / (0,1..3).
    Expected<void> cmap(FontMetrics& m) {
        const std::size_t o = cmap_->offset;
        const std::size_t end = o + cmap_->length;
        const auto count = r_.u16(o + 2);
        if (!count || 4 + 8 * std::size_t{*count} > cmap_->length) {
            return font_error("truncated cmap header");
        }
        std::optional<std::size_t> fmt12, fmt4;
        for (std::size_t i = 0; i < *count; ++i) {
            const std::size_t rec = o + 4 + 8 * i;
            const std::uint16_t platform = *r_.u16(rec);
            const std::uint16_t encoding = *r_.u16(rec + 2);
            const std::uint32_t sub_off = *r_.u32(rec + 4);
            if (sub_off >= cmap_->length) continue;
            const std::size_t sub = o + sub_off;
            const auto format = r_.u16(sub);
            if (!format) continue;
            const bool unicode_full = (platform == 3 && encoding == 10) ||
                                      (platform == 0 && (encoding == 4 ||
                                                         encoding == 6));
            const bool unicode_bmp = (platform == 3 && encoding == 1) ||
                                     (platform == 0 && encoding <= 3);
            if (*format == 12 && unicode_full && !fmt12) fmt12 = sub;
            if (*format == 4 && unicode_bmp && !fmt4) fmt4 = sub;
        }
        if (fmt12) return cmap12(m, *fmt12, end);
        if (fmt4) return cmap4(m, *fmt4, end);
        return font_error("no Unicode cmap subtable of format 4 or 12");
    }

    Expected<void> cmap12(FontMetrics& m, std::size_t sub, std::size_t end) {
        const auto len = r_.u32(sub + 4);
        const auto groups = r_.u32(sub + 12);
        if (!len || !groups || *len > end - sub || *len < 16 ||
            (*len - 16) / 12 < *groups) {
            return font_error("cmap format 12 truncated");
        }
        m.ranges_.reserve(*groups);
        for (std::size_t i = 0; i < *groups; ++i) {
            const std::size_t g = sub + 16 + 12 * i;
            const std::uint32_t first = *r_.u32(g);
            const std::uint32_t last = *r_.u32(g + 4);
            const std::uint32_t start = *r_.u32(g + 8);
            if (first > last || last > 0x10FFFFu) {
                return font_error("cmap format 12 group out of order");
            }
            if (!m.ranges_.empty() && first <= m.ranges_.back().last) {
                return font_error("cmap format 12 groups overlap");
            }
            m.ranges_.push_back({first, last, start});
        }
        return {};
    }

    Expected<void> cmap4(FontMetrics& m, std::size_t sub, std::size_t end) {
        const auto len = r_.u16(sub + 2);
        const auto seg_x2 = r_.u16(sub + 6);
        if (!len || !seg_x2 || *len > end - sub || *seg_x2 % 2 != 0 ||
            *seg_x2 == 0) {
            return font_error("cmap format 4 header");
        }
        const std::size_t segs = *seg_x2 / 2u;
        const std::size_t ends = sub + 14;
        const std::size_t starts = ends + 2 * segs + 2;
        const std::size_t deltas = starts + 2 * segs;
        const std::size_t range_offs = deltas + 2 * segs;
        const std::size_t table_end = sub + *len;
        if (range_offs + 2 * segs > table_end) {
            return font_error("cmap format 4 truncated");
        }
        std::uint32_t prev_end = 0;
        for (std::size_t i = 0; i < segs; ++i) {
            const std::uint16_t e = *r_.u16(ends + 2 * i);
            const std::uint16_t s = *r_.u16(starts + 2 * i);
            const std::uint16_t d = *r_.u16(deltas + 2 * i);
            const std::size_t ro_pos = range_offs + 2 * i;
            const std::uint16_t ro = *r_.u16(ro_pos);
            if (s > e || (i > 0 && s <= prev_end)) {
                return font_error("cmap format 4 segments out of order");
            }
            prev_end = e;
            for (std::uint32_t c = s; c <= e; ++c) {
                if (c == 0xFFFF) break;  // the required final segment
                std::uint16_t g = 0;
                if (ro == 0) {
                    g = static_cast<std::uint16_t>((c + d) & 0xFFFFu);
                } else {
                    const std::size_t at = ro_pos + ro + 2 * (c - s);
                    if (at + 2 > table_end) {
                        return font_error("cmap format 4 glyph index outside");
                    }
                    const std::uint16_t raw = *r_.u16(at);
                    if (raw != 0) {
                        g = static_cast<std::uint16_t>((raw + d) & 0xFFFFu);
                    }
                }
                if (g != 0) m.bmp_.emplace_back(c, g);
            }
        }
        return {};
    }

    Expected<void> os2(FontMetrics& m) {
        if (!os2_) return {};
        const auto version = r_.u16(os2_->offset);
        if (version && *version >= 2 && os2_->length >= 90) {
            const auto cap = r_.i16(os2_->offset + 88);
            if (cap && *cap > 0) {
                m.cap_height_ = *cap;
                cap_found_ = true;
            }
        }
        return {};
    }

    /// Without OS/2 sCapHeight (table version < 2, as in DejaVu Sans
    /// 2.37): the top (yMax) of the outline of 'H', read from `loca` and
    /// the glyph header in `glyf`; the ascender stays when either table,
    /// the glyph or its outline is missing or out of range.
    Expected<void> cap_from_glyf(FontMetrics& m) {
        if (cap_found_ || !loca_ || !glyf_) return {};
        const std::uint16_t g = m.glyph(U'H');
        if (g == 0) return {};
        std::size_t start = 0, end = 0;
        if (loc_format_ == 0) {
            if (loca_->length / 2 < std::size_t{g} + 2) return {};
            start = std::size_t{*r_.u16(loca_->offset + 2 * std::size_t{g})} * 2;
            end = std::size_t{*r_.u16(loca_->offset + 2 * std::size_t{g} + 2)} * 2;
        } else if (loc_format_ == 1) {
            if (loca_->length / 4 < std::size_t{g} + 2) return {};
            start = *r_.u32(loca_->offset + 4 * std::size_t{g});
            end = *r_.u32(loca_->offset + 4 * std::size_t{g} + 4);
        } else {
            return {};
        }
        if (end < start + 10 || end > glyf_->length) return {};
        const std::int16_t y_max = *r_.i16(glyf_->offset + start + 8);
        if (y_max > 0) m.cap_height_ = y_max;
        return {};
    }

    Expected<void> post(FontMetrics& m) {
        if (!post_ || post_->length < 8) return {};
        const std::uint32_t fixed = *r_.u32(post_->offset + 4);
        m.italic_angle_ =
            static_cast<double>(static_cast<std::int32_t>(fixed)) / 65536.0;
        return {};
    }

    /// PostScript name (id 6): Windows Unicode (UTF-16BE, ASCII only) or
    /// Macintosh Roman (ASCII only); anything else leaves it empty.
    Expected<void> name(FontMetrics& m) {
        if (!name_ || name_->length < 6) return {};
        const std::size_t o = name_->offset;
        const std::size_t n_end = o + name_->length;
        const std::uint16_t count = *r_.u16(o + 2);
        const std::uint16_t strings = *r_.u16(o + 4);
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t rec = o + 6 + 12 * i;
            if (rec + 12 > n_end) break;
            const std::uint16_t platform = *r_.u16(rec);
            const std::uint16_t id = *r_.u16(rec + 6);
            const std::uint16_t len = *r_.u16(rec + 8);
            const std::uint16_t off = *r_.u16(rec + 10);
            if (id != 6 || (platform != 1 && platform != 3)) continue;
            const std::size_t at = o + strings + off;
            if (at > n_end || len > n_end - at) continue;
            std::string s;
            bool ok = true;
            const std::size_t step = platform == 3 ? 2 : 1;
            for (std::size_t k = 0; k + step <= len; k += step) {
                const std::uint16_t c =
                    step == 2 ? *r_.u16(at + k)
                              : static_cast<std::uint16_t>(r_.byte(at + k));
                if (c < 0x21 || c > 0x7E) { ok = false; break; }
                s.push_back(static_cast<char>(c));
            }
            if (ok && !s.empty()) {
                m.postscript_name_ = std::move(s);
                if (platform == 3) break;  // preferred
            }
        }
        return {};
    }
};

Expected<FontMetrics> FontMetrics::parse(std::span<const std::uint8_t> bytes) {
    return FontParser(bytes).run();
}

std::uint16_t FontMetrics::glyph(char32_t code_point) const noexcept {
    std::uint32_t g = 0;
    if (!ranges_.empty()) {
        auto it = std::upper_bound(
            ranges_.begin(), ranges_.end(), code_point,
            [](char32_t c, const CmapRange& r) { return c < r.first; });
        if (it != ranges_.begin()) {
            --it;
            if (code_point <= it->last) {
                g = it->start_glyph + (code_point - it->first);
            }
        }
    } else {
        auto it = std::lower_bound(
            bmp_.begin(), bmp_.end(), code_point,
            [](const auto& e, char32_t c) { return e.first < c; });
        if (it != bmp_.end() && it->first == code_point) g = it->second;
    }
    // A cmap entry past the glyph count (or an overflowing group) is
    // treated as missing.
    return g < glyph_count_ ? static_cast<std::uint16_t>(g) : 0;
}

std::uint16_t FontMetrics::advance(std::uint16_t glyph_id) const noexcept {
    if (glyph_id >= glyph_count_ || advances_.empty()) return 0;
    if (glyph_id < advances_.size()) return advances_[glyph_id];
    return advances_.back();
}

std::span<const std::uint8_t> dejavu_sans_ttf() noexcept {
    return {detail::kDejaVuSansTtf, detail::kDejaVuSansTtfSize};
}

const FontMetrics& dejavu_sans() {
    static const FontMetrics font = [] {
        Expected<FontMetrics> m = FontMetrics::parse(dejavu_sans_ttf());
        CPLOTPLOT_ASSERT(m.has_value(), "embedded DejaVu Sans does not parse");
        return std::move(*m);
    }();
    return font;
}

std::span<const std::uint8_t> dejavu_sans_bold_ttf() noexcept {
    return {detail::kDejaVuSansBoldTtf, detail::kDejaVuSansBoldTtfSize};
}

const FontMetrics& builtin_font(FontWeight weight) {
    if (weight == FontWeight::Regular) return dejavu_sans();
    static const FontMetrics font = [] {
        Expected<FontMetrics> m = FontMetrics::parse(dejavu_sans_bold_ttf());
        CPLOTPLOT_ASSERT(m.has_value(), "embedded bold font does not parse");
        return std::move(*m);
    }();
    return font;
}

Expected<std::u32string> decode_text(std::string_view utf8,
                                     const FontMetrics& font) {
    Expected<std::u32string> chars = detail::decode_utf8(utf8);
    if (!chars) return chars;
    for (const char32_t c : *chars) {
        if (font.glyph(c) != 0) continue;
        std::array<char, 16> hex{};
        std::snprintf(hex.data(), hex.size(), "U+%04X",
                      static_cast<unsigned>(c));
        return unexpected(Error{
            code::kFontMissingGlyph,
            std::string("the font has no glyph for ") + hex.data()});
    }
    return chars;
}

Expected<double> text_width_mm(std::string_view utf8, double size_mm,
                               FontWeight weight) {
    const FontMetrics& f = builtin_font(weight);
    Expected<std::u32string> chars = decode_text(utf8, f);
    if (!chars) return unexpected(std::move(chars).error());
    std::uint64_t units = 0;
    for (const char32_t c : *chars) units += f.advance(f.glyph(c));
    return static_cast<double>(units) * size_mm /
           static_cast<double>(f.units_per_em());
}

}  // namespace cplotplot
