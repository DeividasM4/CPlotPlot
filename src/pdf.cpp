#include <cplotplot/pdf.hpp>

#include <cplotplot/version.hpp>
#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "font_subset.hpp"
#include "writer_common.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace cplotplot {

namespace {

/// Points with 4 decimals (0.0001 pt, about 35 nm).
std::string pt(double mm) {
    return detail::format_number(mm * kPointsPerMm, 4);
}

void hex4(std::string& out, std::uint32_t v) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (int s = 12; s >= 0; s -= 4) out.push_back(kHex[(v >> s) & 0xFu]);
}

void hex2(std::string& out, std::uint8_t v) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    out.push_back(kHex[v >> 4]);
    out.push_back(kHex[v & 0xFu]);
}

/// UTF-16BE code units of a code point, as hex digits.
void utf16_hex(std::string& out, char32_t c) {
    if (c < 0x10000) {
        hex4(out, c);
    } else {
        const char32_t v = c - 0x10000;
        hex4(out, 0xD800u + (v >> 10));
        hex4(out, 0xDC00u + (v & 0x3FFu));
    }
}

/// A PDF text string for the /Info dictionary: a literal string when the
/// text is printable ASCII, else UTF-16BE with a byte-order mark as a hex
/// string (ISO 32000-1 7.9.2.2).
Expected<std::string> text_string(std::string_view utf8) {
    Expected<std::u32string> chars = detail::decode_utf8(utf8);
    if (!chars) return unexpected(std::move(chars).error());
    bool ascii = true;
    for (const char32_t c : *chars) ascii = ascii && c < 0x7F;
    std::string out;
    if (ascii) {
        out.push_back('(');
        for (const char32_t c : *chars) {
            if (c == '(' || c == ')' || c == '\\') out.push_back('\\');
            out.push_back(static_cast<char>(c));
        }
        out.push_back(')');
        return out;
    }
    out = "<FEFF";
    for (const char32_t c : *chars) utf16_hex(out, c);
    out.push_back('>');
    return out;
}

/// A PDF name object from printable ASCII; delimiters and '#' are
/// written as #xx (ISO 32000-1 7.3.5).
std::string pdf_name(std::string_view s) {
    std::string out = "/";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        const bool delim = std::string_view("()<>[]{}/%#").find(c) !=
                           std::string_view::npos;
        if (u < 0x21 || u > 0x7E || delim) {
            out.push_back('#');
            hex2(out, u);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

/// `D:YYYYMMDD` from an ISO 8601 calendar date `YYYY-MM-DD`, or empty.
std::string pdf_date(std::string_view d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return {};
    int v[3] = {0, 0, 0};
    const std::size_t pos[3] = {0, 5, 8};
    const std::size_t len[3] = {4, 2, 2};
    for (std::size_t f = 0; f < 3; ++f) {
        for (std::size_t k = 0; k < len[f]; ++k) {
            const char c = d[pos[f] + k];
            if (c < '0' || c > '9') return {};
            v[f] = v[f] * 10 + (c - '0');
        }
    }
    const int y = v[0], m = v[1], day = v[2];
    if (m < 1 || m > 12 || day < 1) return {};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30,
                                      31, 31, 30, 31, 30, 31};
    const int max_day = kDays[m - 1] + ((m == 2 && leap) ? 1 : 0);
    if (day > max_day) return {};
    std::string out = "D:";
    out.append(d.substr(0, 4)).append(d.substr(5, 2)).append(d.substr(8, 2));
    return out;
}

/// Graphics state already set in a content stream.
struct GState {
    double width{-1.0};
    std::vector<double> dash{-1.0};
};

/// Whether this writer can draw an item. Until milestone 2 it draws only
/// black lines, areas and texts, and refuses the rest rather than write a
/// page that looks different.
bool supported(const Item& item) {
    const Color black{};
    if (const auto* p = std::get_if<PathItem>(&item)) {
        const bool stroke_ok =
            !p->stroke || (p->stroke->color == black &&
                           p->stroke->cap == LineCap::Butt &&
                           p->stroke->join == LineJoin::Round &&
                           p->stroke->dash_offset_mm == 0.0);
        return stroke_ok && (!p->fill || *p->fill == black) && !p->clip;
    }
    if (const auto* t = std::get_if<TextItem>(&item)) {
        return t->color == black && t->weight == FontWeight::Regular &&
               !t->clip;
    }
    return false;
}

void emit_path(std::string& cs, const PathItem& p, GState& gs) {
    if (!p.fill && !p.stroke) return;
    if (p.stroke) {
        if (p.stroke->width_mm != gs.width) {
            cs += pt(p.stroke->width_mm) + " w\n";
            gs.width = p.stroke->width_mm;
        }
        std::vector<double> dash = p.stroke->dash_mm;
        if (dash != gs.dash) {
            cs += "[";
            for (std::size_t i = 0; i < dash.size(); ++i) {
                if (i > 0) cs += " ";
                cs += pt(dash[i]);
            }
            cs += "] 0 d\n";
            gs.dash = std::move(dash);
        }
    }
    cs += pt(p.start.x) + " " + pt(p.start.y) + " m\n";
    for (const Segment& s : p.segments) {
        if (s.kind == SegmentKind::Cubic) {
            cs += pt(s.c1.x) + " " + pt(s.c1.y) + " " + pt(s.c2.x) + " " +
                  pt(s.c2.y) + " " + pt(s.to.x) + " " + pt(s.to.y) + " c\n";
        } else {
            cs += pt(s.to.x) + " " + pt(s.to.y) + " l\n";
        }
    }
    if (p.closed || p.fill) cs += "h ";
    cs += p.fill && p.stroke ? "B\n" : p.fill ? "f\n" : "S\n";
}

void emit_text(std::string& cs, const detail::PlacedText& t) {
    if (t.glyphs.empty()) return;
    cs += "BT\n/F1 " + pt(t.size_mm) + " Tf\n";
    const std::string x = pt(t.origin.x);
    const std::string y = pt(t.origin.y);
    const std::string c = detail::format_number(t.along.x, 6);
    const std::string s = detail::format_number(t.along.y, 6);
    const std::string minus_s = detail::format_number(-t.along.y, 6);
    cs += c + " " + s + " " + minus_s + " " + c + " ";
    cs += x + " " + y + " Tm\n<";
    for (const std::uint16_t g : t.glyphs) hex4(cs, g);
    cs += "> Tj\nET\n";
}

/// Accumulates numbered objects and their byte offsets.
class PdfBody {
public:
    PdfBody() {
        // Header; the comment of four bytes >= 128 marks the file binary.
        out_ = "%PDF-1.7\n%\xE2\xE3\xCF\xD3\n";
    }

    /// Start object @p num (objects are written in increasing order).
    void begin(std::size_t num) {
        if (offsets_.size() < num) offsets_.resize(num, 0);
        offsets_[num - 1] = out_.size();
        out_ += std::to_string(num) + " 0 obj\n";
    }

    void end() { out_ += "endobj\n"; }

    /// Write a complete object holding a dictionary.
    void dict(std::size_t num, std::string_view body) {
        begin(num);
        out_.append(body);
        out_ += "\n";
        end();
    }

    /// Write a stream object; @p extra goes into its dictionary.
    void stream(std::size_t num, std::string_view data,
                std::string_view extra = {}) {
        begin(num);
        out_ += "<< /Length " + std::to_string(data.size());
        if (!extra.empty()) {
            out_ += " ";
            out_.append(extra);
        }
        out_ += " >>\nstream\n";
        out_.append(data);
        out_ += "\nendstream\n";
        end();
    }

    /// Append the cross-reference table and trailer and return the file.
    std::string finish(std::size_t root, std::size_t info) {
        const std::array<std::uint8_t, 32> digest = detail::sha256(out_);
        std::string id;
        for (std::size_t i = 0; i < 16; ++i) hex2(id, digest[i]);
        const std::size_t xref = out_.size();
        const std::size_t size = offsets_.size() + 1;
        out_ += "xref\n0 " + std::to_string(size) + "\n";
        out_ += "0000000000 65535 f \n";
        for (const std::size_t off : offsets_) {
            std::string n = std::to_string(off);
            out_ += std::string(10 - n.size(), '0') + n + " 00000 n \n";
        }
        out_ += "trailer\n<< /Size " + std::to_string(size) + " /Root " +
                std::to_string(root) + " 0 R /Info " + std::to_string(info) +
                " 0 R /ID [<" + id + "> <" + id + ">] >>\nstartxref\n" +
                std::to_string(xref) + "\n%%EOF\n";
        return std::move(out_);
    }

private:
    std::string out_;
    std::vector<std::size_t> offsets_;
};

/// The ToUnicode CMap of the glyphs used (ISO 32000-1 9.10.3).
std::string to_unicode_cmap(const std::map<std::uint16_t, char32_t>& used) {
    std::string s =
        "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 "
        ">> def\n/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
        "1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n";
    auto it = used.begin();
    while (it != used.end()) {
        std::size_t n = 0;
        auto stop = it;
        while (stop != used.end() && n < 100) { ++stop; ++n; }
        s += std::to_string(n) + " beginbfchar\n";
        for (; it != stop; ++it) {
            s += "<";
            hex4(s, it->first);
            s += "> <";
            utf16_hex(s, it->second);
            s += ">\n";
        }
        s += "endbfchar\n";
    }
    s += "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n";
    return s;
}

/// Font units to PDF glyph space (1/1000 em).
std::string glyph_space(double units, const FontMetrics& f) {
    return detail::format_number(
        units * 1000.0 / static_cast<double>(f.units_per_em()), 6);
}

/// The `W` array: runs of consecutive glyph ids share one bracket.
/// @p used has subset ids, @p glyphs their ids in the full font.
std::string widths(const std::map<std::uint16_t, char32_t>& used,
                   const std::vector<std::uint16_t>& glyphs,
                   const FontMetrics& f) {
    std::string s = "[";
    bool open = false;      // a run is open
    std::uint32_t next = 0; // glyph id that would continue it
    for (const auto& [g, c] : used) {
        (void)c;
        if (!open || g != next) {
            if (open) s += "]";
            s += " " + std::to_string(g) + " [";
            open = true;
        } else {
            s += " ";
        }
        s += glyph_space(f.advance(glyphs[g]), f);
        next = std::uint32_t{g} + 1u;
    }
    if (open) s += "]";
    s += " ]";
    return s;
}

}  // namespace

Expected<std::string> write_pdf(const std::vector<Sheet>& sheets,
                                const PdfInfo& info) {
    if (sheets.empty()) {
        return unexpected(Error{code::kSheetInvalid, "write_pdf: no sheet"});
    }
    const FontMetrics& font = dejavu_sans();

    // Content streams first: they find the glyphs the font objects list.
    std::vector<std::string> contents;
    std::vector<bool> page_has_text;
    detail::GlyphSubset subset;
    std::map<std::uint16_t, char32_t> used;  // subset id -> smallest char
    for (const Sheet& sheet : sheets) {
        if (Expected<void> ok = detail::check_sheet(sheet); !ok) {
            return unexpected(ok.error());
        }
        std::string cs = "0 G 0 g 0 J 1 j\n";
        GState gs;
        bool text = false;
        for (const Item& item : sheet.items) {
            if (!supported(item)) {
                return unexpected(Error{
                    code::kFormatUnsupported,
                    "PDF output cannot draw colours, clipping, markers or "
                    "bold text yet; save as SVG or PNG"});
            }
            if (const auto* p = std::get_if<PathItem>(&item)) {
                emit_path(cs, *p, gs);
                continue;
            }
            Expected<detail::PlacedText> t =
                detail::place_text(std::get<TextItem>(item));
            if (!t) return unexpected(std::move(t).error());
            for (std::size_t i = 0; i < t->glyphs.size(); ++i) {
                t->glyphs[i] = subset.add(t->glyphs[i]);
                auto [it, fresh] = used.emplace(t->glyphs[i], t->chars[i]);
                if (!fresh && t->chars[i] < it->second) {
                    it->second = t->chars[i];
                }
            }
            text = text || !t->glyphs.empty();
            emit_text(cs, *t);
        }
        contents.push_back(std::move(cs));
        page_has_text.push_back(text);
    }

    // Metadata (validated before anything is written).
    Expected<std::string> producer =
        text_string("CPlotPlot " + std::string(cplotplot::version()));
    if (!producer) return unexpected(std::move(producer).error());
    std::string info_dict = "<< /Producer " + *producer;
    if (!info.title.empty()) {
        Expected<std::string> t = text_string(info.title);
        if (!t) return unexpected(std::move(t).error());
        info_dict += " /Title " + *t;
    }
    if (const std::string d = pdf_date(info.date); !d.empty()) {
        info_dict += " /CreationDate (" + d + ")";
    }
    if (!info.creator.empty()) {
        Expected<std::string> t = text_string(info.creator);
        if (!t) return unexpected(std::move(t).error());
        info_dict += " /Creator " + *t;
    }
    info_dict += " >>";

    // Object numbers: 1 catalog, 2 pages, 3 info, 4..8 font (when used),
    // then a page and its content stream per sheet.
    const bool has_font = !used.empty();
    const std::size_t first_page = has_font ? 9 : 4;
    PdfBody pdf;
    pdf.dict(1, "<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        if (i > 0) kids += " ";
        kids += std::to_string(first_page + 2 * i) + " 0 R";
    }
    pdf.dict(2, "<< /Type /Pages /Kids [" + kids + "] /Count " +
                    std::to_string(sheets.size()) + " >>");
    pdf.dict(3, info_dict);
    if (has_font) {
        const Expected<std::string> ttf =
            detail::subset_truetype(dejavu_sans_ttf(), subset.glyphs());
        if (!ttf) return unexpected(ttf.error());
        const std::string base = pdf_name(
            detail::subset_tag(*ttf) + "+" +
            (font.postscript_name().empty() ? "DejaVuSans"
                                            : font.postscript_name()));
        pdf.dict(4, "<< /Type /Font /Subtype /Type0 /BaseFont " + base +
                        " /Encoding /Identity-H /DescendantFonts [5 0 R] "
                        "/ToUnicode 7 0 R >>");
        pdf.dict(5, "<< /Type /Font /Subtype /CIDFontType2 /BaseFont " +
                        base +
                        " /CIDSystemInfo << /Registry (Adobe) /Ordering "
                        "(Identity) /Supplement 0 >> /FontDescriptor 6 0 R "
                        "/CIDToGIDMap /Identity /W " +
                        widths(used, subset.glyphs(), font) + " >>");
        const auto& b = font.bbox();
        // Flags 4: symbolic (glyphs outside the standard Latin set).
        // StemV is required but not stored in TrueType: 80 is the usual
        // stand-in for a book weight; viewers use the embedded font.
        pdf.dict(6, "<< /Type /FontDescriptor /FontName " + base +
                        " /Flags 4 /FontBBox [" + glyph_space(b[0], font) +
                        " " + glyph_space(b[1], font) + " " +
                        glyph_space(b[2], font) + " " +
                        glyph_space(b[3], font) + "] /ItalicAngle " +
                        detail::format_number(font.italic_angle(), 4) +
                        " /Ascent " + glyph_space(font.ascender(), font) +
                        " /Descent " + glyph_space(font.descender(), font) +
                        " /CapHeight " + glyph_space(font.cap_height(), font) +
                        " /StemV 80 /FontFile2 8 0 R >>");
        pdf.stream(7, to_unicode_cmap(used));
        pdf.stream(8, *ttf, "/Length1 " + std::to_string(ttf->size()));
    }
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        const std::size_t page = first_page + 2 * i;
        const std::string res = page_has_text[i]
                                    ? "<< /Font << /F1 4 0 R >> >>"
                                    : "<< >>";
        pdf.dict(page, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " +
                           pt(sheets[i].width_mm) + " " +
                           pt(sheets[i].height_mm) + "] /Resources " + res +
                           " /Contents " + std::to_string(page + 1) +
                           " 0 R >>");
        pdf.stream(page + 1, contents[i]);
    }
    return pdf.finish(1, 3);
}

}  // namespace cplotplot
