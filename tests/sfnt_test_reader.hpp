#pragma once
/// @file
/// A minimal TrueType file reader for tests, written from the OpenType
/// specification ("Font file", `loca`, `glyf`, `hmtx`) and sharing no code
/// with the library. It fails a doctest REQUIRE on anything out of range.

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace cplotplot::test {

inline std::uint32_t be16(std::string_view s, std::size_t at) {
    REQUIRE(at + 2 <= s.size());
    return static_cast<std::uint32_t>(static_cast<unsigned char>(s[at])) *
               256u +
           static_cast<unsigned char>(s[at + 1]);
}

inline std::uint32_t be32(std::string_view s, std::size_t at) {
    return be16(s, at) * 65536u + be16(s, at + 2);
}

/// Sum of 32-bit words; the length must be a multiple of 4.
inline std::uint32_t word_sum(std::string_view s) {
    REQUIRE(s.size() % 4 == 0);
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < s.size(); i += 4) sum += be32(s, i);
    return sum;
}

using SfntTables = std::map<std::string, std::string>;

/// Tables by tag.
inline SfntTables sfnt_tables(std::string_view file) {
    REQUIRE(be32(file, 0) == 0x00010000u);
    SfntTables out;
    const std::size_t n = be16(file, 4);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t rec = 12 + 16 * i;
        const std::size_t at = be32(file, rec + 8);
        const std::size_t len = be32(file, rec + 12);
        REQUIRE(at + len <= file.size());
        out[std::string(file.substr(rec, 4))] = file.substr(at, len);
    }
    return out;
}

/// Check what a strict reader checks: search fields, sorted tags, aligned
/// tables without overlap, table checksums and the sum of the whole file.
inline void check_sfnt(std::string_view file) {
    const std::size_t n = be16(file, 4);
    std::size_t power = 1, log2 = 0;
    for (; power * 2 <= n; power *= 2) ++log2;
    CHECK(be16(file, 6) == power * 16);
    CHECK(be16(file, 8) == log2);
    CHECK(be16(file, 10) == (n - power) * 16);
    std::string last;
    std::size_t next = 12 + 16 * n;
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t rec = 12 + 16 * i;
        const std::string tag(file.substr(rec, 4));
        CHECK(tag > last);
        last = tag;
        const std::size_t at = be32(file, rec + 8);
        const std::size_t padded = (be32(file, rec + 12) + 3) / 4 * 4;
        CHECK(at == next);
        next = at + padded;
        REQUIRE(next <= file.size());
        std::string table(file.substr(at, padded));
        if (tag == "head") table.replace(8, 4, 4, '\0');
        CHECK(word_sum(table) == be32(file, rec + 4));
    }
    CHECK(next == file.size());
    CHECK(word_sum(file) == 0xB1B0AFBAu);
}

/// Bytes of glyph @p g in `glyf`, padding included.
inline std::string outline(const SfntTables& t, std::size_t g) {
    const bool wide = be16(t.at("head"), 50) == 1;
    const std::string& loca = t.at("loca");
    const std::size_t a = wide ? be32(loca, 4 * g) : be16(loca, 2 * g) * 2;
    const std::size_t b =
        wide ? be32(loca, 4 * g + 4) : be16(loca, 2 * g + 2) * 2;
    REQUIRE(a <= b);
    REQUIRE(b <= t.at("glyf").size());
    return t.at("glyf").substr(a, b - a);
}

/// Where a composite outline holds its component ids; empty for a simple
/// or empty outline.
inline std::vector<std::size_t> component_positions(std::string_view o) {
    std::vector<std::size_t> out;
    if (o.empty() || be16(o, 0) < 0x8000u) return out;
    std::size_t at = 10;
    for (bool more = true; more;) {
        const std::uint32_t flags = be16(o, at);
        out.push_back(at + 2);
        at += (flags & 0x1u) ? 8 : 6;    // two words or two bytes
        if (flags & 0x8u) at += 2;       // one scale
        else if (flags & 0x40u) at += 4; // x and y scale
        else if (flags & 0x80u) at += 8; // 2 by 2 matrix
        more = (flags & 0x20u) != 0;
    }
    return out;
}

/// Advance width and left side bearing as one 32-bit number.
inline std::uint32_t metrics(const SfntTables& t, std::size_t g) {
    const std::size_t n = be16(t.at("hhea"), 34);
    const std::string& h = t.at("hmtx");
    if (g < n) return be32(h, 4 * g);
    return be16(h, 4 * (n - 1)) * 65536u + be16(h, 4 * n + 2 * (g - n));
}

}  // namespace cplotplot::test
