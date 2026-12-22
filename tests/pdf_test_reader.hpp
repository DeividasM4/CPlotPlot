#pragma once
/// @file
/// A minimal PDF reader for tests. Written
/// from ISO 32000-1 sections 7.5 (file structure) and 9.10.3 (ToUnicode),
/// sharing no code with the writer: it locates `startxref`, reads the
/// classic cross-reference table, returns objects and stream data by
/// number and maps glyph codes through a ToUnicode CMap. It understands
/// only what the writer is specified to produce (no object streams, every
/// stream packed with FlateDecode, unpacked here with miniz) and fails a doctest REQUIRE on anything else.

#include <doctest/doctest.h>

#include <miniz.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace cplotplot::test {

/// Parsed file: cross-reference offsets and the trailer text.
struct PdfDoc {
    std::string bytes;
    std::vector<std::size_t> offsets;  ///< offsets[n] of object n (n >= 1)
    std::string trailer;               ///< trailer dictionary text
    std::size_t xref_at{0};            ///< offset of the "xref" keyword
};

inline std::size_t parse_uint(std::string_view s, std::size_t& i) {
    REQUIRE(i < s.size());
    REQUIRE((s[i] >= '0' && s[i] <= '9'));
    std::size_t v = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + static_cast<std::size_t>(s[i] - '0');
        ++i;
    }
    return v;
}

/// Read the structure; REQUIREs the header, a well-formed xref table with
/// 20-byte entries, and that every in-use entry's offset starts "n 0 obj".
inline PdfDoc read_pdf(std::string bytes) {
    PdfDoc d;
    d.bytes = std::move(bytes);
    const std::string& b = d.bytes;
    REQUIRE(b.rfind("%PDF-1.7\n", 0) == 0);
    REQUIRE(b.size() > 6);
    REQUIRE(b.substr(b.size() - 6) == "%%EOF\n");
    const std::size_t sx = b.rfind("startxref\n");
    REQUIRE(sx != std::string::npos);
    std::size_t i = sx + 10;
    d.xref_at = parse_uint(b, i);
    REQUIRE(b.compare(d.xref_at, 5, "xref\n") == 0);
    i = d.xref_at + 5;
    REQUIRE(parse_uint(b, i) == 0);
    REQUIRE(b[i++] == ' ');
    const std::size_t count = parse_uint(b, i);
    REQUIRE(b[i++] == '\n');
    REQUIRE(count >= 1);
    d.offsets.assign(count, 0);
    for (std::size_t n = 0; n < count; ++n) {
        const std::string e = b.substr(i, 20);
        REQUIRE(e.size() == 20);
        if (n == 0) {
            REQUIRE(e == "0000000000 65535 f \n");
        } else {
            REQUIRE(e.substr(10, 10) == " 00000 n \n");
            std::size_t k = 0;
            d.offsets[n] = parse_uint(e.substr(0, 10), k);
            REQUIRE(k == 10);
            const std::string head = std::to_string(n) + " 0 obj\n";
            REQUIRE(b.compare(d.offsets[n], head.size(), head) == 0);
            // The object starts a line.
            REQUIRE(b[d.offsets[n] - 1] == '\n');
        }
        i += 20;
    }
    REQUIRE(b.compare(i, 8, "trailer\n") == 0);
    d.trailer = b.substr(i + 8, sx - i - 8);
    return d;
}

/// Text of object @p n between "n 0 obj\n" and "endobj" (streams
/// included).
inline std::string object(const PdfDoc& d, std::size_t n) {
    REQUIRE(n < d.offsets.size());
    const std::size_t start =
        d.offsets[n] + std::to_string(n).size() + 7;  // "n 0 obj\n"
    const std::size_t end = d.bytes.find("endobj", start);
    REQUIRE(end != std::string::npos);
    return d.bytes.substr(start, end - start);
}

/// Integer value after `key` (e.g. "/Length ") in @p dict.
inline std::size_t dict_uint(std::string_view dict, std::string_view key) {
    const std::size_t at = dict.find(key);
    REQUIRE(at != std::string_view::npos);
    std::size_t i = at + key.size();
    return parse_uint(dict, i);
}

/// Object number after `key` (e.g. "/Contents ") in @p dict (a "n 0 R").
inline std::size_t dict_ref(std::string_view dict, std::string_view key) {
    const std::size_t n = dict_uint(dict, key);
    const std::size_t at = dict.find(key) + key.size() +
                           std::to_string(n).size();
    REQUIRE(dict.substr(at, 4) == " 0 R");
    return n;
}

/// Unpack a zlib stream.
inline std::string inflate(std::string_view packed) {
    std::string out;
    for (std::size_t room = 4 * packed.size() + 1000;; room *= 4) {
        out.resize(room);
        auto size = static_cast<mz_ulong>(room);
        const int status = mz_uncompress(
            reinterpret_cast<unsigned char*>(out.data()), &size,
            reinterpret_cast<const unsigned char*>(packed.data()),
            static_cast<mz_ulong>(packed.size()));
        if (status == MZ_BUF_ERROR && room < (std::size_t{1} << 28)) continue;
        REQUIRE(status == MZ_OK);
        out.resize(size);
        return out;
    }
}

/// The unpacked data of stream object @p n: exactly /Length bytes after
/// "stream\n", followed by "\nendstream".
inline std::string stream(const PdfDoc& d, std::size_t n) {
    const std::string obj = object(d, n);
    const std::size_t s = obj.find(">>\nstream\n");
    REQUIRE(s != std::string::npos);
    const std::size_t len = dict_uint(obj.substr(0, s), "/Length ");
    const std::size_t data = s + 10;
    REQUIRE(obj.size() >= data + len + 11);
    REQUIRE(obj.compare(data + len, 11, "\nendstream\n") == 0);
    REQUIRE(obj.substr(0, s).find("/Filter /FlateDecode") !=
            std::string::npos);
    return inflate(std::string_view(obj).substr(data, len));
}

inline std::uint32_t hex_value(std::string_view h) {
    return static_cast<std::uint32_t>(
        std::strtoul(std::string(h).c_str(), nullptr, 16));
}

/// The bfchar entries of a ToUnicode CMap: 2-byte code -> code points
/// (UTF-16BE decoded, surrogate pairs joined).
inline std::map<std::uint32_t, std::u32string> to_unicode(
    std::string_view cmap) {
    std::map<std::uint32_t, std::u32string> m;
    std::size_t at = 0;
    while ((at = cmap.find("beginbfchar\n", at)) != std::string_view::npos) {
        const std::size_t end = cmap.find("endbfchar", at);
        REQUIRE(end != std::string_view::npos);
        std::size_t i = at + 12;
        while (i < end) {
            REQUIRE(cmap[i] == '<');
            const std::size_t c1 = cmap.find('>', i);
            const std::uint32_t code = hex_value(cmap.substr(i + 1, c1 - i - 1));
            REQUIRE(cmap.substr(c1, 3) == "> <");
            const std::size_t u0 = c1 + 3;
            const std::size_t u1 = cmap.find('>', u0);
            const std::string_view u = cmap.substr(u0, u1 - u0);
            REQUIRE(u.size() % 4 == 0);
            std::u32string text;
            for (std::size_t k = 0; k < u.size(); k += 4) {
                std::uint32_t v = hex_value(u.substr(k, 4));
                if (v >= 0xD800 && v < 0xDC00) {
                    const std::uint32_t lo = hex_value(u.substr(k + 4, 4));
                    v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                    k += 4;
                }
                text.push_back(static_cast<char32_t>(v));
            }
            m[code] = text;
            i = u1 + 2;  // past ">\n"
        }
        at = end;
    }
    return m;
}

/// Whitespace-separated tokens of a content stream (hex strings and
/// arrays kept as single tokens when they contain no spaces).
inline std::vector<std::string> tokens(std::string_view cs) {
    std::vector<std::string> t;
    std::size_t i = 0;
    while (i < cs.size()) {
        while (i < cs.size() && (cs[i] == ' ' || cs[i] == '\n')) ++i;
        std::size_t j = i;
        while (j < cs.size() && cs[j] != ' ' && cs[j] != '\n') ++j;
        if (j > i) t.emplace_back(cs.substr(i, j - i));
        i = j;
    }
    return t;
}

}  // namespace cplotplot::test
