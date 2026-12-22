#include <cplotplot/svg.hpp>

#include <cplotplot/font.hpp>

#include "writer_common.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace cplotplot {

namespace {

/// Millimetres with at most 6 decimals (1 nm).
std::string num(double mm) { return detail::format_number(mm, 6); }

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

void emit_path(std::string& out, const PathItem& p, double h) {
    auto xy = [h](Point q) { return num(q.x) + " " + num(h - q.y); };
    out += "<path d=\"M " + xy(p.start);
    for (const Segment& s : p.segments) {
        if (s.kind == SegmentKind::Cubic) {
            out += " C " + xy(s.c1) + " " + xy(s.c2) + " " + xy(s.to);
        } else {
            out += " L " + xy(s.to);
        }
    }
    if (p.closed || p.paint != Paint::Stroke) out += " Z";
    out += "\"";
    out += p.paint == Paint::Stroke ? " fill=\"none\"" : " fill=\"#000\"";
    if (p.paint == Paint::Fill) {
        out += " stroke=\"none\"/>\n";
        return;
    }
    out += " stroke=\"#000\" stroke-width=\"" + num(p.stroke.width_mm) + "\"";
    const std::vector<double> dash = dash_pattern(p.stroke);
    if (!dash.empty()) {
        out += " stroke-dasharray=\"";
        for (std::size_t i = 0; i < dash.size(); ++i) {
            if (i > 0) out += " ";
            out += num(dash[i]);
        }
        out += "\"";
    }
    out += "/>\n";
}

void emit_text(std::string& out, const detail::PlacedText& t, double h) {
    if (t.chars.empty()) return;
    const std::string x = num(t.origin.x);
    const std::string y = num(h - t.origin.y);
    out += "<text x=\"" + x + "\" y=\"" + y + "\" font-size=\"" +
           num(t.size_mm) + "\" fill=\"#000\"";
    // SVG's y axis points down: a counter-clockwise turn on paper is a
    // rotation by -90 degrees in SVG.
    if (t.rotated) out += " transform=\"rotate(-90 " + x + " " + y + ")\"";
    out += ">";
    for (const char32_t c : t.chars) append_xml(out, c);
    out += "</text>\n";
}

}  // namespace

Expected<std::string> write_svg(const Sheet& sheet) {
    if (Expected<void> ok = detail::check_sheet(sheet); !ok) {
        return unexpected(ok.error());
    }
    const FontMetrics& font = dejavu_sans();
    const double h = sheet.height_mm;
    const std::string w_s = num(sheet.width_mm);
    const std::string h_s = num(h);
    std::string out =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" width=\"" +
        w_s + "mm\" height=\"" + h_s + "mm\" viewBox=\"0 0 " + w_s + " " +
        h_s + "\">\n"
        "<g fill=\"none\" stroke=\"none\" stroke-linecap=\"butt\" "
        "stroke-linejoin=\"round\" font-family=\"DejaVu Sans\" "
        "xml:space=\"preserve\">\n";
    for (const Item& item : sheet.items) {
        if (const auto* p = std::get_if<PathItem>(&item)) {
            emit_path(out, *p, h);
            continue;
        }
        Expected<detail::PlacedText> t =
            detail::place_text(std::get<TextItem>(item), font);
        if (!t) return unexpected(std::move(t).error());
        emit_text(out, *t, h);
    }
    out += "</g>\n</svg>\n";
    return out;
}

}  // namespace cplotplot
