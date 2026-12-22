#include <cplotplot/pdf.hpp>

#include <cplotplot/version.hpp>
#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "deflate.hpp"
#include "font_subset.hpp"
#include "stored_image.hpp"
#include "writer_common.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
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

/// A colour channel or an opacity as a number from 0 to 1.
std::string unit(std::uint8_t v) {
    return detail::format_number(v / 255.0, 4);
}

/// `m`, `l`, `c` and `h` operators of a path.
std::string path_operators(const PathItem& p) {
    std::string cs = pt(p.start.x) + " " + pt(p.start.y) + " m\n";
    for (const Segment& s : p.segments) {
        if (s.kind == SegmentKind::Cubic) {
            cs += pt(s.c1.x) + " " + pt(s.c1.y) + " " + pt(s.c2.x) + " " +
                  pt(s.c2.y) + " " + pt(s.to.x) + " " + pt(s.to.y) + " c\n";
        } else {
            cs += pt(s.to.x) + " " + pt(s.to.y) + " l\n";
        }
    }
    if (p.closed || p.fill) cs += "h ";
    return cs;
}

/// A path with the operators that paint it. A line that lets the fill show
/// through is painted in a step of its own: together they would count as
/// one shape, and the fill under the line would be lost.
std::string painted_path(const PathItem& p) {
    const std::string path = path_operators(p);
    if (!p.stroke) return path + "f\n";
    if (!p.fill) return path + "S\n";
    if (p.stroke->color.a == 255) return path + "B\n";
    return path + "f\n" + path + "S\n";
}

/// Smallest rectangle around a path and its line [mm].
Rect bounds(const PathItem& p) {
    Point low = p.start, high = p.start;
    auto add = [&](Point q) {
        low = {std::min(low.x, q.x), std::min(low.y, q.y)};
        high = {std::max(high.x, q.x), std::max(high.y, q.y)};
    };
    for (const Segment& s : p.segments) {
        if (s.kind == SegmentKind::Cubic) {
            add(s.c1);
            add(s.c2);
        }
        add(s.to);
    }
    // A sharp corner reaches at most 4 half widths beyond the path.
    const double by = p.stroke ? 2.0 * p.stroke->width_mm : 0.0;
    return {low.x - by, low.y - by, high.x - low.x + 2.0 * by,
            high.y - low.y + 2.0 * by};
}

/// The glyphs of one built-in font that the file uses.
struct FontUse {
    detail::GlyphSubset subset;
    std::map<std::uint16_t, char32_t> used;  ///< subset id -> smallest char
};

/// Where the fonts are in an array, and their names less one.
constexpr std::array<FontWeight, 2> kWeights{FontWeight::Regular,
                                             FontWeight::Bold};

/// What all pages share.
struct Shared {
    std::array<FontUse, 2> fonts;
    /// Marker shapes, each once: content stream -> number from 1.
    std::map<std::string, std::size_t> shapes;
    std::vector<std::pair<std::string, Rect>> shape_list;  ///< by number
    std::vector<const ImageItem*> images;                  ///< by number
};

/// Writes one content stream and collects what it refers to.
class PageWriter {
public:
    explicit PageWriter(Shared& shared) : shared_(shared) {}

    Expected<void> add(const Item& item) {
        if (const auto* p = std::get_if<PathItem>(&item)) {
            if (!p->fill && !p->stroke) return {};
            set_clip(p->clip);
            set_style(*p);
            cs_ += painted_path(*p);
        } else if (const auto* m = std::get_if<MarkerItem>(&item)) {
            markers(*m);
        } else if (const auto* im = std::get_if<ImageItem>(&item)) {
            set_clip(im->clip);
            set_color({now_.fill.r, now_.fill.g, now_.fill.b}, false);
            shared_.images.push_back(im);
            images.insert(shared_.images.size());
            cs_ += "q " + pt(im->box.width) + " 0 0 " + pt(im->box.height) +
                   " " + pt(im->box.x) + " " + pt(im->box.y) + " cm /I" +
                   std::to_string(shared_.images.size()) + " Do Q\n";
            see_through = see_through || detail::see_through(im->pixels);
        } else {
            return text(std::get<TextItem>(item));
        }
        return {};
    }

    /// The finished content stream.
    std::string finish() {
        set_clip(std::nullopt);
        return std::move(cs_);
    }

    std::set<std::size_t> fonts;   ///< Fonts used, as in kWeights.
    std::set<std::size_t> shapes;  ///< Marker shapes used.
    std::set<std::size_t> images;  ///< Images used.
    bool see_through{false};       ///< An image has transparent pixels.
    std::set<int> stroke_alphas;   ///< Opacities of lines, 0 to 255.
    std::set<int> fill_alphas;     ///< Opacities of areas and texts.

private:
    /// What the operators so far have set.
    struct State {
        double width{-1.0};
        std::vector<double> dash{-1.0};
        double dash_offset{0.0};
        LineCap cap{LineCap::Butt};
        LineJoin join{LineJoin::Round};
        Color stroke{}, fill{};
    };

    Shared& shared_;
    std::string cs_{"0 G 0 g 0 J 1 j\n"};
    State now_, before_clip_;
    std::optional<Rect> clip_;

    void set_clip(const std::optional<Rect>& clip) {
        if (clip == clip_) return;
        if (clip_) {
            cs_ += "Q\n";
            now_ = before_clip_;
        }
        clip_ = clip;
        if (!clip) return;
        before_clip_ = now_;
        cs_ += "q " + pt(clip->x) + " " + pt(clip->y) + " " +
               pt(clip->width) + " " + pt(clip->height) + " re W n\n";
    }

    void set_color(Color c, bool stroke) {
        Color& now = stroke ? now_.stroke : now_.fill;
        if (c.r != now.r || c.g != now.g || c.b != now.b) {
            cs_ += unit(c.r) + " " + unit(c.g) + " " + unit(c.b) +
                   (stroke ? " RG\n" : " rg\n");
        }
        if (c.a != now.a) {
            cs_ += (stroke ? "/S" : "/A") + std::to_string(c.a) + " gs\n";
            (stroke ? stroke_alphas : fill_alphas).insert(c.a);
        }
        now = c;
    }

    void set_style(const PathItem& p) {
        if (p.fill) set_color(*p.fill, false);
        if (!p.stroke) return;
        const Stroke& s = *p.stroke;
        set_color(s.color, true);
        if (s.width_mm != now_.width) {
            cs_ += pt(s.width_mm) + " w\n";
            now_.width = s.width_mm;
        }
        const double offset = s.dash_mm.empty() ? 0.0 : s.dash_offset_mm;
        if (s.dash_mm != now_.dash || offset != now_.dash_offset) {
            cs_ += "[";
            for (std::size_t i = 0; i < s.dash_mm.size(); ++i) {
                if (i > 0) cs_ += " ";
                cs_ += pt(s.dash_mm[i]);
            }
            cs_ += "] " + pt(offset) + " d\n";
            now_.dash = s.dash_mm;
            now_.dash_offset = offset;
        }
        if (s.cap != now_.cap) {
            cs_ += s.cap == LineCap::Round ? "1 J\n" : "0 J\n";
            now_.cap = s.cap;
        }
        if (s.join != now_.join) {
            cs_ += s.join == LineJoin::Round ? "1 j\n" : "0 j 4 M\n";
            now_.join = s.join;
        }
    }

    void markers(const MarkerItem& m) {
        if (m.at.empty() || (!m.shape.fill && !m.shape.stroke)) return;
        set_clip(m.clip);
        set_style(m.shape);
        // The shape takes colour and line from the page.
        const std::string shape = painted_path(m.shape);
        const auto [it, fresh] =
            shared_.shapes.emplace(shape, shared_.shape_list.size() + 1);
        const Rect box = bounds(m.shape);
        if (fresh) {
            shared_.shape_list.emplace_back(shape, box);
        } else {
            // The same outline may come with a wider line.
            Rect& have = shared_.shape_list[it->second - 1].second;
            if (box.width > have.width) have = box;
        }
        shapes.insert(it->second);
        const std::string draw =
            " cm /M" + std::to_string(it->second) + " Do Q\n";
        for (const Point q : m.at) {
            cs_ += "q 1 0 0 1 " + pt(q.x) + " " + pt(q.y) + draw;
        }
    }

    Expected<void> text(const TextItem& item) {
        const Expected<detail::PlacedText> t = detail::place_text(item);
        if (!t) return unexpected(t.error());
        if (t->glyphs.empty()) return {};
        const std::size_t font = item.weight == FontWeight::Bold ? 1 : 0;
        fonts.insert(font);
        set_clip(item.clip);
        set_color(item.color, false);
        cs_ += "BT\n/F" + std::to_string(font + 1) + " " + pt(t->size_mm) +
               " Tf\n";
        const std::string c = detail::format_number(t->along.x, 6);
        const std::string s = detail::format_number(t->along.y, 6);
        const std::string minus_s = detail::format_number(-t->along.y, 6);
        cs_ += c + " " + s + " " + minus_s + " " + c + " " +
               pt(t->origin.x) + " " + pt(t->origin.y) + " Tm\n<";
        FontUse& use = shared_.fonts[font];
        for (std::size_t i = 0; i < t->glyphs.size(); ++i) {
            const std::uint16_t g = use.subset.add(t->glyphs[i]);
            const auto [it, fresh] = use.used.emplace(g, t->chars[i]);
            if (!fresh) it->second = std::min(it->second, t->chars[i]);
            hex4(cs_, g);
        }
        cs_ += "> Tj\nET\n";
        return {};
    }
};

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

    /// Write a stream object, compressed; @p extra goes into its
    /// dictionary.
    void stream(std::size_t num, std::string_view content,
                std::string_view extra = {}) {
        const std::string data = detail::zlib_compress(content);
        begin(num);
        out_ += "<< /Length " + std::to_string(data.size()) +
                " /Filter /FlateDecode";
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

/// Number of objects a font takes.
constexpr std::size_t kFontObjects = 5;

/// Write the objects @p first .. first + 4 of a font: Type0 font, CID
/// font, descriptor, ToUnicode map and font file.
Expected<void> write_font(PdfBody& pdf, std::size_t first,
                          FontWeight weight, const FontUse& use) {
    const FontMetrics& font = builtin_font(weight);
    const bool bold = weight == FontWeight::Bold;
    const Expected<std::string> ttf = detail::subset_truetype(
        bold ? dejavu_sans_bold_ttf() : dejavu_sans_ttf(),
        use.subset.glyphs());
    if (!ttf) return unexpected(ttf.error());
    auto ref = [first](std::size_t k) {
        return std::to_string(first + k) + " 0 R";
    };
    std::string name = font.postscript_name();
    if (name.empty()) name = bold ? "DejaVuSans-Bold" : "DejaVuSans";
    const std::string base =
        pdf_name(detail::subset_tag(*ttf) + "+" + name);
    pdf.dict(first, "<< /Type /Font /Subtype /Type0 /BaseFont " + base +
                        " /Encoding /Identity-H /DescendantFonts [" +
                        ref(1) + "] /ToUnicode " + ref(3) + " >>");
    pdf.dict(first + 1,
             "<< /Type /Font /Subtype /CIDFontType2 /BaseFont " + base +
                 " /CIDSystemInfo << /Registry (Adobe) /Ordering "
                 "(Identity) /Supplement 0 >> /FontDescriptor " + ref(2) +
                 " /CIDToGIDMap /Identity /W " +
                 widths(use.used, use.subset.glyphs(), font) + " >>");
    const auto& b = font.bbox();
    // Flags 4: symbolic (glyphs outside the standard Latin set). StemV is
    // required but not stored in TrueType: 80 and 160 are the usual
    // stand-ins for a book and a bold weight; viewers use the embedded font.
    pdf.dict(first + 2,
             "<< /Type /FontDescriptor /FontName " + base +
                 " /Flags 4 /FontBBox [" + glyph_space(b[0], font) + " " +
                 glyph_space(b[1], font) + " " + glyph_space(b[2], font) +
                 " " + glyph_space(b[3], font) + "] /ItalicAngle " +
                 detail::format_number(font.italic_angle(), 4) +
                 " /Ascent " + glyph_space(font.ascender(), font) +
                 " /Descent " + glyph_space(font.descender(), font) +
                 " /CapHeight " + glyph_space(font.cap_height(), font) +
                 " /StemV " + (bold ? "160" : "80") + " /FontFile2 " +
                 ref(4) + " >>");
    pdf.stream(first + 3, to_unicode_cmap(use.used));
    pdf.stream(first + 4, *ttf, "/Length1 " + std::to_string(ttf->size()));
    return {};
}

/// Write an image and, when some of it is transparent, its opacities as
/// the object after it.
void write_image(PdfBody& pdf, std::size_t num, const ImageItem& item,
                 bool see_through) {
    const detail::Repeat by = detail::sharp_repeat(item);
    const Image image = detail::repeated(item.pixels, by);
    const auto w = static_cast<std::size_t>(image.width);
    const std::string size = "/Type /XObject /Subtype /Image /Width " +
                             std::to_string(image.width) + " /Height " +
                             std::to_string(image.height) +
                             " /BitsPerComponent 8";
    const std::string mask =
        see_through ? " /SMask " + std::to_string(num + 1) + " 0 R" : "";
    if (const auto palette = detail::make_palette(image)) {
        std::string table;
        for (const Color c : palette->colors) {
            hex2(table, c.r);
            hex2(table, c.g);
            hex2(table, c.b);
        }
        pdf.stream(num, palette->index,
                   size + " /ColorSpace [/Indexed /DeviceRGB " +
                       std::to_string(palette->colors.size() - 1) + " <" +
                       table + ">]" + mask);
    } else {
        std::string rgb;
        rgb.reserve(image.rgba.size() / 4 * 3);
        for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
            for (std::size_t c = 0; c < 3; ++c) {
                rgb.push_back(static_cast<char>(image.rgba[i + c]));
            }
        }
        pdf.stream(num, detail::png_filtered(rgb, 3 * w, 3),
                   size + " /ColorSpace /DeviceRGB /DecodeParms << "
                          "/Predictor 15 /Colors 3 /Columns " +
                       std::to_string(w) + " >>" + mask);
    }
    if (!see_through) return;
    std::string alpha;
    alpha.reserve(image.rgba.size() / 4);
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        alpha.push_back(static_cast<char>(image.rgba[i]));
    }
    pdf.stream(num + 1, alpha, size + " /ColorSpace /DeviceGray");
}

/// Metadata as the /Info dictionary.
Expected<std::string> info_dictionary(const PdfInfo& info) {
    std::string out = "<<";
    const std::string producer =
        "CPlotPlot " + std::string(cplotplot::version());
    auto entry = [&out](const char* key,
                        const std::string& text) -> Expected<void> {
        if (text.empty()) return {};
        const Expected<std::string> t = text_string(text);
        if (!t) return unexpected(t.error());
        out += std::string(" /") + key + " " + *t;
        return {};
    };
    if (auto ok = entry("Producer", producer); !ok) {
        return unexpected(ok.error());
    }
    if (auto ok = entry("Title", info.title); !ok) {
        return unexpected(ok.error());
    }
    if (const std::string d = pdf_date(info.date); !d.empty()) {
        out += " /CreationDate (" + d + ")";
    }
    if (auto ok = entry("Creator", info.creator); !ok) {
        return unexpected(ok.error());
    }
    return out + " >>";
}

/// A finished page.
struct Page {
    std::string content{};
    std::string resources{};
    bool transparent{false};
};

}  // namespace

Expected<std::string> write_pdf(const std::vector<Sheet>& sheets,
                                const PdfInfo& info) {
    if (sheets.empty()) {
        return unexpected(Error{code::kSheetInvalid, "write_pdf: no sheet"});
    }
    // Content streams first: they find what the other objects list.
    Shared shared;
    std::vector<PageWriter> writers;
    for (const Sheet& sheet : sheets) {
        if (Expected<void> ok = detail::check_sheet(sheet); !ok) {
            return unexpected(ok.error());
        }
        writers.emplace_back(shared);
        for (const Item& item : sheet.items) {
            if (Expected<void> ok = writers.back().add(item); !ok) {
                return unexpected(ok.error());
            }
        }
    }
    const Expected<std::string> info_dict = info_dictionary(info);
    if (!info_dict) return unexpected(info_dict.error());

    // Object numbers: 1 catalog, 2 pages, 3 info, then the fonts used, the
    // marker shapes, the images, and a page and its content stream per sheet.
    std::size_t next = 4;
    std::array<std::size_t, kWeights.size()> font_at{};
    for (std::size_t f = 0; f < kWeights.size(); ++f) {
        if (shared.fonts[f].used.empty()) continue;
        font_at[f] = next;
        next += kFontObjects;
    }
    const std::size_t first_shape = next;
    next += shared.shape_list.size();
    std::vector<std::size_t> image_at;
    std::vector<bool> image_see_through;
    for (const ImageItem* im : shared.images) {
        image_at.push_back(next);
        image_see_through.push_back(detail::see_through(im->pixels));
        next += image_see_through.back() ? 2u : 1u;
    }
    const std::size_t first_page = next;

    std::vector<Page> pages;
    for (PageWriter& w : writers) {
        Page page{.content = w.finish()};
        auto group = [&page](const char* key, const std::string& entries) {
            if (entries.empty()) return;
            page.resources += std::string(" /") + key + " <<" + entries +
                              " >>";
        };
        std::string entries;
        for (const std::size_t f : w.fonts) {
            entries += " /F" + std::to_string(f + 1) + " " +
                       std::to_string(font_at[f]) + " 0 R";
        }
        group("Font", entries);
        entries.clear();
        for (const int a : w.stroke_alphas) {
            entries += " /S" + std::to_string(a) + " << /CA " +
                       unit(static_cast<std::uint8_t>(a)) + " >>";
        }
        for (const int a : w.fill_alphas) {
            entries += " /A" + std::to_string(a) + " << /ca " +
                       unit(static_cast<std::uint8_t>(a)) + " >>";
        }
        page.transparent = !entries.empty() || w.see_through;
        group("ExtGState", entries);
        entries.clear();
        for (const std::size_t m : w.shapes) {
            entries += " /M" + std::to_string(m) + " " +
                       std::to_string(first_shape + m - 1) + " 0 R";
        }
        for (const std::size_t m : w.images) {
            entries += " /I" + std::to_string(m) + " " +
                       std::to_string(image_at[m - 1]) + " 0 R";
        }
        group("XObject", entries);
        pages.push_back(std::move(page));
    }

    PdfBody pdf;
    pdf.dict(1, "<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (i > 0) kids += " ";
        kids += std::to_string(first_page + 2 * i) + " 0 R";
    }
    pdf.dict(2, "<< /Type /Pages /Kids [" + kids + "] /Count " +
                    std::to_string(pages.size()) + " >>");
    pdf.dict(3, *info_dict);
    for (std::size_t f = 0; f < kWeights.size(); ++f) {
        if (font_at[f] == 0) continue;
        if (Expected<void> ok = write_font(pdf, font_at[f], kWeights[f],
                                           shared.fonts[f]); !ok) {
            return unexpected(ok.error());
        }
    }
    for (std::size_t i = 0; i < shared.shape_list.size(); ++i) {
        const auto& [content, box] = shared.shape_list[i];
        pdf.stream(first_shape + i, content,
                   "/Type /XObject /Subtype /Form /BBox [" + pt(box.x) +
                       " " + pt(box.y) + " " + pt(box.x + box.width) + " " +
                       pt(box.y + box.height) + "] /Resources << >>");
    }
    for (std::size_t i = 0; i < shared.images.size(); ++i) {
        write_image(pdf, image_at[i], *shared.images[i],
                    image_see_through[i]);
    }
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const std::size_t page = first_page + 2 * i;
        // Opacity is mixed in RGB, whatever the device's colours are.
        pdf.dict(page,
                 "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " +
                     pt(sheets[i].width_mm) + " " + pt(sheets[i].height_mm) +
                     "] /Resources <<" + pages[i].resources + " >>" +
                     (pages[i].transparent
                          ? " /Group << /S /Transparency /CS /DeviceRGB >>"
                          : "") +
                     " /Contents " + std::to_string(page + 1) + " 0 R >>");
        pdf.stream(page + 1, pages[i].content);
    }
    return pdf.finish(1, 3);
}

}  // namespace cplotplot
