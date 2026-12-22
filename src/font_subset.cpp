#include "font_subset.hpp"

#include <cplotplot/assert.hpp>
#include <cplotplot/error.hpp>

#include "sfnt.hpp"
#include "writer_common.hpp"

#include <array>
#include <optional>
#include <utility>

namespace cplotplot::detail {

namespace {

Unexpected<Error> subset_error(const std::string& what) {
    return unexpected(Error{code::kFontInvalid, "font subset: " + what});
}

void put16(std::string& out, std::uint32_t v) {
    out.push_back(static_cast<char>((v >> 8) & 0xFFu));
    out.push_back(static_cast<char>(v & 0xFFu));
}

void put32(std::string& out, std::uint32_t v) {
    put16(out, v >> 16);
    put16(out, v & 0xFFFFu);
}

void set16(std::string& s, std::size_t at, std::uint32_t v) {
    s[at] = static_cast<char>((v >> 8) & 0xFFu);
    s[at + 1] = static_cast<char>(v & 0xFFu);
}

void set32(std::string& s, std::size_t at, std::uint32_t v) {
    set16(s, at, v >> 16);
    set16(s, at + 2, v & 0xFFFFu);
}

void pad4(std::string& s) {
    while (s.size() % 4 != 0) s.push_back('\0');
}

/// Sum of the big-endian 32-bit words, zero-padded at the end.
std::uint32_t checksum(std::string_view s) {
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto b = std::uint32_t{static_cast<unsigned char>(s[i])};
        sum += b << (24 - 8 * (i % 4));
    }
    return sum;
}

// Flags of a component in a composite glyph (`glyf` table).
constexpr std::uint32_t kArgsAreWords = 0x0001;
constexpr std::uint32_t kHasScale = 0x0008;
constexpr std::uint32_t kMoreComponents = 0x0020;
constexpr std::uint32_t kHasXyScale = 0x0040;
constexpr std::uint32_t kHasTwoByTwo = 0x0080;

/// Position of `head.checkSumAdjustment`.
constexpr std::size_t kAdjustmentAt = 8;

class Subsetter {
public:
    Subsetter(std::span<const std::uint8_t> font,
              std::vector<std::uint16_t> glyphs)
        : r_(font), font_(font), glyphs_(std::move(glyphs)) {}

    Expected<std::string> run() {
        if (Expected<void> ok = read_tables(); !ok) {
            return unexpected(ok.error());
        }
        for (std::size_t i = 0; i < glyphs_.size(); ++i) {
            ids_.emplace(glyphs_[i], static_cast<std::uint16_t>(i));
        }
        CPLOTPLOT_ASSERT(ids_.size() == glyphs_.size(),
                         "a glyph is listed twice");
        std::string glyf, loca, hmtx;
        put32(loca, 0);
        // glyphs_ grows while the components of composites are found.
        for (std::size_t i = 0; i < glyphs_.size(); ++i) {
            const std::uint16_t g = glyphs_[i];
            if (g >= glyph_count_) return subset_error("glyph id too large");
            Expected<std::string> outline = read_outline(g);
            if (!outline) return outline;
            glyf += *outline;
            pad4(glyf);
            put32(loca, static_cast<std::uint32_t>(glyf.size()));
            append_metrics(hmtx, g);
        }
        // Zero-length tables are refused by some readers.
        if (glyf.empty()) put32(glyf, 0);

        Expected<std::string> name = notices();
        if (!name) return name;

        const auto count = static_cast<std::uint32_t>(glyphs_.size());
        std::string head = copy(*head_);
        set32(head, kAdjustmentAt, 0);
        set16(head, 50, 1);  // indexToLocFormat: 32-bit offsets
        std::string hhea = copy(*hhea_);
        set16(hhea, 34, count);  // numberOfHMetrics
        std::string maxp = copy(*maxp_);
        set16(maxp, 4, count);  // numGlyphs; the maxima stay valid

        std::vector<std::pair<std::uint32_t, std::string>> tables;
        // In the order of the tags, as the directory requires.
        if (cvt_) tables.emplace_back(tag("cvt "), copy(*cvt_));
        if (fpgm_) tables.emplace_back(tag("fpgm"), copy(*fpgm_));
        tables.emplace_back(tag("glyf"), std::move(glyf));
        tables.emplace_back(tag("head"), std::move(head));
        tables.emplace_back(tag("hhea"), std::move(hhea));
        tables.emplace_back(tag("hmtx"), std::move(hmtx));
        tables.emplace_back(tag("loca"), std::move(loca));
        tables.emplace_back(tag("maxp"), std::move(maxp));
        if (!name->empty()) {
            tables.emplace_back(tag("name"), std::move(*name));
        }
        if (prep_) tables.emplace_back(tag("prep"), copy(*prep_));
        return assemble(tables);
    }

private:
    SfntReader r_;
    std::span<const std::uint8_t> font_;
    std::vector<std::uint16_t> glyphs_;           ///< subset id -> full id
    std::map<std::uint16_t, std::uint16_t> ids_;  ///< full id -> subset id
    std::optional<SfntTable> head_, hhea_, maxp_, hmtx_, loca_, glyf_, cvt_,
        fpgm_, name_, prep_;
    std::size_t glyph_count_{0};
    std::size_t long_metrics_{0};
    bool long_loca_{false};

    [[nodiscard]] std::string copy(const SfntTable& t) const {
        const auto s = font_.subspan(t.offset, t.length);
        return {s.begin(), s.end()};
    }

    /// Find the tables and check the sizes everything below relies on.
    Expected<void> read_tables() {
        const auto count = r_.u16(4);
        if (!count) return subset_error("truncated header");
        for (std::size_t i = 0; i < *count; ++i) {
            const std::size_t rec = 12 + 16 * i;
            const auto t = r_.u32(rec);
            const auto off = r_.u32(rec + 8);
            const auto len = r_.u32(rec + 12);
            if (!t || !off || !len) {
                return subset_error("truncated table directory");
            }
            if (!r_.has(*off, *len)) {
                return subset_error("table outside the file");
            }
            const SfntTable tb{*off, *len};
            switch (*t) {
            case tag("head"): head_ = tb; break;
            case tag("hhea"): hhea_ = tb; break;
            case tag("maxp"): maxp_ = tb; break;
            case tag("hmtx"): hmtx_ = tb; break;
            case tag("loca"): loca_ = tb; break;
            case tag("glyf"): glyf_ = tb; break;
            case tag("cvt "): cvt_ = tb; break;
            case tag("fpgm"): fpgm_ = tb; break;
            case tag("name"): name_ = tb; break;
            case tag("prep"): prep_ = tb; break;
            default: break;
            }
        }
        if (!head_ || !hhea_ || !maxp_ || !hmtx_ || !loca_ || !glyf_) {
            return subset_error(
                "missing head, hhea, maxp, hmtx, loca or glyf table");
        }
        if (head_->length < 54 || hhea_->length < 36 || maxp_->length < 6) {
            return subset_error("head, hhea or maxp table too short");
        }
        glyph_count_ = *r_.u16(maxp_->offset + 4);
        long_metrics_ = *r_.u16(hhea_->offset + 34);
        if (long_metrics_ == 0 || long_metrics_ > glyph_count_) {
            return subset_error("numberOfHMetrics 0 or above numGlyphs");
        }
        if (hmtx_->length < 4 * long_metrics_ +
                                2 * (glyph_count_ - long_metrics_)) {
            return subset_error("hmtx table too short");
        }
        const std::uint16_t format = *r_.u16(head_->offset + 50);
        if (format > 1) return subset_error("unknown loca format");
        long_loca_ = format == 1;
        if (loca_->length / (long_loca_ ? 4 : 2) < glyph_count_ + 1) {
            return subset_error("loca table too short");
        }
        return {};
    }

    [[nodiscard]] std::size_t outline_offset(std::size_t i) const {
        return long_loca_ ? std::size_t{*r_.u32(loca_->offset + 4 * i)}
                          : std::size_t{*r_.u16(loca_->offset + 2 * i)} * 2;
    }

    /// The outline of glyph @p g; in a composite the component ids are
    /// the new ones, and components not seen before join glyphs_.
    Expected<std::string> read_outline(std::uint16_t g) {
        const std::size_t start = outline_offset(g);
        const std::size_t end = outline_offset(std::size_t{g} + 1);
        if (start > end || end > glyf_->length) {
            return subset_error("outline outside the glyf table");
        }
        std::string s = copy({glyf_->offset + start, end - start});
        if (s.empty()) return s;  // e.g. the space
        if (s.size() < 10) return subset_error("outline too short");
        const SfntReader o(font_.subspan(glyf_->offset + start, end - start));
        if (*o.i16(0) >= 0) return s;
        std::size_t at = 10;
        std::uint32_t flags = kMoreComponents;
        while ((flags & kMoreComponents) != 0) {
            const auto f = o.u16(at);
            const auto part = o.u16(at + 2);
            if (!f || !part) return subset_error("composite glyph truncated");
            flags = *f;
            const auto [it, fresh] = ids_.emplace(
                *part, static_cast<std::uint16_t>(glyphs_.size()));
            if (fresh) glyphs_.push_back(*part);
            set16(s, at + 2, it->second);
            at += 4 + ((flags & kArgsAreWords) != 0 ? 4u : 2u);
            if ((flags & kHasScale) != 0) {
                at += 2;
            } else if ((flags & kHasXyScale) != 0) {
                at += 4;
            } else if ((flags & kHasTwoByTwo) != 0) {
                at += 8;
            }
            if (at > s.size()) {
                return subset_error("composite glyph truncated");
            }
        }
        return s;
    }

    /// Advance width and left side bearing. Glyphs past the long metrics
    /// share the last advance.
    void append_metrics(std::string& hmtx, std::size_t g) const {
        const std::size_t o = hmtx_->offset;
        if (g < long_metrics_) {
            put32(hmtx, *r_.u32(o + 4 * g));
        } else {
            put16(hmtx, *r_.u16(o + 4 * (long_metrics_ - 1)));
            put16(hmtx, *r_.u16(o + 4 * long_metrics_ +
                                2 * (g - long_metrics_)));
        }
    }

    /// A `name` table with only the copyright notice (id 0) and the
    /// licence text (id 13), each once: the Macintosh record, one byte per
    /// character, else the first one. Empty when the font has neither.
    [[nodiscard]] Expected<std::string> notices() const {
        if (!name_) return std::string();
        const SfntReader n(font_.subspan(name_->offset, name_->length));
        const auto count = n.u16(2);
        const auto strings = n.u16(4);
        if (!count || !strings || !n.has(6, 12 * std::size_t{*count})) {
            return subset_error("name table truncated");
        }
        std::array<std::optional<std::size_t>, 2> chosen;
        for (std::size_t i = 0; i < *count; ++i) {
            const std::size_t rec = 6 + 12 * i;
            const std::uint16_t id = *n.u16(rec + 6);
            if (id != 0 && id != 13) continue;
            auto& c = chosen[id == 0 ? 0 : 1];
            const bool mac = *n.u16(rec) == 1;
            if (!c || (mac && *n.u16(*c) != 1)) c = rec;
        }
        // Records stay in the order of the font, which is the sorted one.
        if (chosen[0] && chosen[1] && *chosen[1] < *chosen[0]) {
            std::swap(chosen[0], chosen[1]);
        }
        std::string records, text;
        std::uint32_t kept = 0;
        for (const auto& rec : chosen) {
            if (!rec) continue;
            const std::size_t length = *n.u16(*rec + 8);
            const std::size_t at = std::size_t{*strings} + *n.u16(*rec + 10);
            if (!n.has(at, length) || text.size() > 0xFFFFu) {
                return subset_error("name string outside the table");
            }
            // Platform, encoding, language and name id stay.
            records += copy({name_->offset + *rec, 8});
            put16(records, static_cast<std::uint32_t>(length));
            put16(records, static_cast<std::uint32_t>(text.size()));
            text += copy({name_->offset + at, length});
            ++kept;
        }
        if (kept == 0) return std::string();
        std::string out;
        put16(out, 0);
        put16(out, kept);
        put16(out, 6 + 12 * kept);
        return out + records + text;
    }

    /// Table directory, tables and checksums.
    static std::string assemble(
        const std::vector<std::pair<std::uint32_t, std::string>>& tables) {
        const auto n = static_cast<std::uint32_t>(tables.size());
        std::uint32_t power = 1, log2 = 0;  // largest power of two <= n
        while (power * 2 <= n) {
            power *= 2;
            ++log2;
        }
        std::string out;
        put32(out, 0x00010000u);
        put16(out, n);
        put16(out, 16 * power);
        put16(out, log2);
        put16(out, 16 * (n - power));
        std::string body;
        const std::size_t body_at = 12 + 16 * tables.size();
        std::size_t adjustment = 0;
        for (const auto& [t, data] : tables) {
            const std::size_t at = body_at + body.size();
            if (t == tag("head")) adjustment = at + kAdjustmentAt;
            put32(out, t);
            put32(out, checksum(data));
            put32(out, static_cast<std::uint32_t>(at));
            put32(out, static_cast<std::uint32_t>(data.size()));
            body += data;
            pad4(body);
        }
        out += body;
        set32(out, adjustment, 0xB1B0AFBAu - checksum(out));
        return out;
    }
};

}  // namespace

std::uint16_t GlyphSubset::add(std::uint16_t glyph) {
    const auto [it, fresh] =
        ids_.emplace(glyph, static_cast<std::uint16_t>(glyphs_.size()));
    if (fresh) glyphs_.push_back(glyph);
    return it->second;
}

Expected<std::string> subset_truetype(std::span<const std::uint8_t> font,
                                      std::vector<std::uint16_t> glyphs) {
    CPLOTPLOT_ASSERT(!glyphs.empty() && glyphs.front() == 0,
                     "the first glyph of a subset is .notdef");
    return Subsetter(font, std::move(glyphs)).run();
}

std::string subset_tag(std::string_view subset) {
    const std::array<std::uint8_t, 32> digest = sha256(subset);
    std::string s;
    for (std::size_t i = 0; i < 6; ++i) {
        s.push_back(static_cast<char>('A' + digest[i] % 26));
    }
    return s;
}

}  // namespace cplotplot::detail
