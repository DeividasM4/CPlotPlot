#include <cplotplot/svg.hpp>

#include <cplotplot/font.hpp>

#include "glyph_outline.hpp"
#include "stored_image.hpp"
#include "writer_common.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace cplotplot {

namespace {

/// Millimetres with at most 4 decimals (0.1 µm).
std::string num(double mm) { return detail::format_number(mm, 4); }

/// Append a code point as UTF-8, escaping XML's special characters.
void append_xml(std::string& out, char32_t c) {
    switch (c) {
    case '&': out += "&amp;"; return;
    case '<': out += "&lt;"; return;
    case '>': out += "&gt;"; return;
    case '"': out += "&quot;"; return;
    case '\'': out += "&apos;"; return;
    default: break;
    }
    if (c < 0x80) {
        out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
        out.push_back(static_cast<char>(0xC0u | (c >> 6)));
        out.push_back(static_cast<char>(0x80u | (c & 0x3Fu)));
    } else if (c < 0x10000) {
        out.push_back(static_cast<char>(0xE0u | (c >> 12)));
        out.push_back(static_cast<char>(0x80u | ((c >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (c & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (c >> 18)));
        out.push_back(static_cast<char>(0x80u | ((c >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((c >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (c & 0x3Fu)));
    }
}

/// Base64 (RFC 4648).
std::string base64(std::string_view bytes) {
    static constexpr char kDigits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t n = std::min<std::size_t>(bytes.size() - i, 3);
        std::uint32_t v = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            v = v << 8 |
                (k < n ? static_cast<unsigned char>(bytes[i + k]) : 0u);
        }
        for (std::size_t k = 0; k < 4; ++k) {
            out.push_back(k <= n ? kDigits[v >> (18 - 6 * k) & 63u] : '=');
        }
    }
    return out;
}

/// A name made from the content it stands for: equal content, equal name.
std::string content_id(char kind, std::string_view content) {
    static constexpr char kHex[] = "0123456789abcdef";
    const auto digest = detail::sha256(content);
    std::string id(1, kind);
    for (std::size_t i = 0; i < 6; ++i) {
        id.push_back(kHex[digest[i] >> 4]);
        id.push_back(kHex[digest[i] & 0xFu]);
    }
    return id;
}

/// ` fill="#rrggbb"`, with ` fill-opacity` unless opaque.
std::string paint(const char* what, const std::optional<Color>& c) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out = std::string(" ") + what + "=\"";
    if (!c) return out + "none\"";
    out += '#';
    for (const std::uint8_t v : {c->r, c->g, c->b}) {
        out.push_back(kHex[v >> 4]);
        out.push_back(kHex[v & 0xFu]);
    }
    out += '"';
    if (c->a != 255) {
        out += std::string(" ") + what + "-opacity=\"" +
               detail::format_number(c->a / 255.0, 4) + "\"";
    }
    return out;
}

/// Fill and stroke attributes of a path.
std::string style(const PathItem& p) {
    std::string out = paint("fill", p.fill);
    if (!p.stroke) return out;
    const Stroke& s = *p.stroke;
    out += paint("stroke", s.color);
    out += " stroke-width=\"" + num(s.width_mm) + "\"";
    if (s.cap == LineCap::Round) out += " stroke-linecap=\"round\"";
    if (s.join == LineJoin::Miter) out += " stroke-linejoin=\"miter\"";
    if (!s.dash_mm.empty()) {
        out += " stroke-dasharray=\"";
        for (std::size_t i = 0; i < s.dash_mm.size(); ++i) {
            if (i > 0) out += " ";
            out += num(s.dash_mm[i]);
        }
        out += "\"";
        if (s.dash_offset_mm > 0.0) {
            out += " stroke-dashoffset=\"" + num(s.dash_offset_mm) + "\"";
        }
    }
    return out;
}

/// Path data; y runs down from @p top.
std::string path_data(const PathItem& p, double top) {
    auto xy = [top](Point q) { return num(q.x) + " " + num(top - q.y); };
    std::string out = "M" + xy(p.start);
    char last = 'M';
    for (const Segment& s : p.segments) {
        if (s.kind == SegmentKind::Cubic) {
            out += (last == 'C' ? " " : "C") + xy(s.c1) + " " + xy(s.c2) +
                   " " + xy(s.to);
            last = 'C';
        } else {
            out += (last == 'L' ? " " : "L") + xy(s.to);
            last = 'L';
        }
    }
    if (p.closed || p.fill) out += "Z";
    return out;
}

/// Path data of a glyph in font units, y up.
std::string glyph_data(FontWeight weight, std::uint16_t glyph) {
    auto xy = [](Point q) { return num(q.x) + " " + num(q.y); };
    std::string out;
    for (const auto& c : detail::builtin_outline(weight, glyph)) {
        out += "M" + xy(c.start);
        for (const auto& s : c.segments) {
            out += s.curve ? "Q" + xy(s.c) + " " + xy(s.to) : "L" + xy(s.to);
        }
        out += "Z";
    }
    return out;
}

/// Writes the body and collects the shapes it refers to.
class SvgBody {
public:
    SvgBody(double height, SvgText text) : h_(height), text_(text) {}

    Expected<void> add(const Item& item) {
        if (const auto* p = std::get_if<PathItem>(&item)) {
            if (!p->fill && !p->stroke) return {};
            set_clip(p->clip);
            body_ += "<path d=\"" + path_data(*p, h_) + "\"" + style(*p) +
                     "/>\n";
            return {};
        }
        if (const auto* m = std::get_if<MarkerItem>(&item)) {
            markers(*m);
            return {};
        }
        if (const auto* im = std::get_if<ImageItem>(&item)) {
            image(*im);
            return {};
        }
        const auto& t = std::get<TextItem>(item);
        Expected<detail::PlacedText> placed = detail::place_text(t);
        if (!placed) return unexpected(std::move(placed).error());
        if (placed->chars.empty()) return {};
        set_clip(t.clip);
        if (text_ == SvgText::Text) {
            real_text(t, *placed);
        } else {
            outlines(t, *placed);
        }
        return {};
    }

    std::string finish() {
        set_clip(std::nullopt);
        std::string out;
        if (!defs_.empty()) {
            out = "<defs>\n";
            for (const auto& [id, element] : defs_) out += element;
            out += "</defs>\n";
        }
        return out + body_;
    }

private:
    double h_;
    SvgText text_;
    std::string body_;
    std::map<std::string, std::string> defs_;  ///< id -> element
    std::optional<Rect> clip_;                 ///< of the open group

    void set_clip(const std::optional<Rect>& clip) {
        if (clip == clip_) return;
        if (clip_) body_ += "</g>\n";
        clip_ = clip;
        if (!clip) return;
        const std::string rect =
            "<rect x=\"" + num(clip->x) + "\" y=\"" +
            num(h_ - clip->y - clip->height) + "\" width=\"" +
            num(clip->width) + "\" height=\"" + num(clip->height) + "\"/>";
        const std::string id = content_id('c', rect);
        defs_[id] = "<clipPath id=\"" + id + "\">" + rect + "</clipPath>\n";
        body_ += "<g clip-path=\"url(#" + id + ")\">\n";
    }

    void image(const ImageItem& m) {
        set_clip(m.clip);
        const detail::Repeat by = detail::sharp_repeat(m);
        const bool large = by.x > 1 || by.y > 1;
        body_ += "<image x=\"" + num(m.box.x) + "\" y=\"" +
                 num(h_ - m.box.y - m.box.height) + "\" width=\"" +
                 num(m.box.width) + "\" height=\"" + num(m.box.height) +
                 "\" preserveAspectRatio=\"none\"";
        // Not for fine images: viewers would leave pixels out where they
        // show the image smaller than it is.
        if (large) {
            body_ += " image-rendering=\"optimizeSpeed\" "
                     "style=\"image-rendering:pixelated\"";
        }
        body_ += " xlink:href=\"data:image/png;base64," +
                 base64(detail::small_png(
                     large ? detail::repeated(m.pixels, by) : m.pixels)) +
                 "\"/>\n";
    }

    void markers(const MarkerItem& m) {
        if (m.at.empty() || (!m.shape.fill && !m.shape.stroke)) return;
        set_clip(m.clip);
        const std::string d = path_data(m.shape, 0.0);
        const std::string id = content_id('m', d);
        defs_[id] = "<path id=\"" + id + "\" d=\"" + d + "\"/>\n";
        body_ += "<g" + style(m.shape) + ">\n";
        for (const Point q : m.at) {
            body_ += "<use xlink:href=\"#" + id + "\" x=\"" + num(q.x) +
                     "\" y=\"" + num(h_ - q.y) + "\"/>\n";
        }
        body_ += "</g>\n";
    }

    void outlines(const TextItem& t, const detail::PlacedText& p) {
        const FontMetrics& font = builtin_font(t.weight);
        const double k = t.size_mm / font.units_per_em();
        auto f = [](double v) { return detail::format_number(v, 9); };
        // Font units, y up, to millimetres, y down.
        body_ += "<g transform=\"matrix(" + f(k * p.along.x) + " " +
                 f(-k * p.along.y) + " " + f(-k * p.along.y) + " " +
                 f(-k * p.along.x) + " " + num(p.origin.x) + " " +
                 num(h_ - p.origin.y) + ")\"" + paint("fill", t.color) +
                 " role=\"img\" aria-label=\"";
        for (const char32_t c : p.chars) append_xml(body_, c);
        body_ += "\">";
        std::uint64_t x = 0;
        for (const std::uint16_t g : p.glyphs) {
            const std::string id =
                (t.weight == FontWeight::Bold ? "djb" : "djr") +
                std::to_string(g);
            auto it = defs_.find(id);
            if (it == defs_.end()) {
                const std::string d = glyph_data(t.weight, g);
                it = defs_.emplace(id, d.empty() ? "" : "<path id=\"" + id +
                                                            "\" d=\"" + d +
                                                            "\"/>\n").first;
            }
            if (!it->second.empty()) {
                body_ += "<use xlink:href=\"#" + id + "\"";
                if (x > 0) body_ += " x=\"" + std::to_string(x) + "\"";
                body_ += "/>";
            }
            x += font.advance(g);
        }
        body_ += "</g>\n";
    }

    void real_text(const TextItem& t, const detail::PlacedText& p) {
        const std::string x = num(p.origin.x);
        const std::string y = num(h_ - p.origin.y);
        body_ += "<text x=\"" + x + "\" y=\"" + y + "\" font-size=\"" +
                 num(p.size_mm) + "\"" + paint("fill", t.color);
        if (t.weight == FontWeight::Bold) body_ += " font-weight=\"bold\"";
        if (p.along != Point{1.0, 0.0}) {
            // SVG's y axis points down, so its angles run clockwise.
            body_ += " transform=\"rotate(" +
                     detail::format_number(-t.angle_deg, 6) + " " + x + " " +
                     y + ")\"";
        }
        body_ += ">";
        for (const char32_t c : p.chars) append_xml(body_, c);
        body_ += "</text>\n";
    }
};

}  // namespace

Expected<std::string> write_svg(const Sheet& sheet,
                                const SvgOptions& options) {
    if (Expected<void> ok = detail::check_sheet(sheet); !ok) {
        return unexpected(ok.error());
    }
    SvgBody body(sheet.height_mm, options.text);
    for (const Item& item : sheet.items) {
        if (Expected<void> ok = body.add(item); !ok) {
            return unexpected(ok.error());
        }
    }
    const std::string w = num(sheet.width_mm);
    const std::string h = num(sheet.height_mm);
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<svg xmlns=\"http://www.w3.org/2000/svg\" "
           "xmlns:xlink=\"http://www.w3.org/1999/xlink\" version=\"1.1\" "
           "width=\"" + w + "mm\" height=\"" + h + "mm\" viewBox=\"0 0 " + w +
           " " + h + "\">\n"
           "<g fill=\"none\" stroke=\"none\" stroke-linecap=\"butt\" "
           "stroke-linejoin=\"round\" font-family=\"DejaVu Sans\" "
           "xml:space=\"preserve\">\n" + body.finish() + "</g>\n</svg>\n";
}

}  // namespace cplotplot
