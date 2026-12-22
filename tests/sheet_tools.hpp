#pragma once
/// @file
/// Finding drawn things in a sheet and measuring them, for the tests of
/// figures.

#include <cplotplot/cplotplot.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <variant>
#include <vector>

namespace sheet_tools {

using namespace cplotplot;

constexpr double kPt = 25.4 / 72.0;
using Values = std::vector<double>;

inline Sheet sheet(const Figure& f) {
    auto r = f.to_sheet();
    if (!r) FAIL(r.error().message);
    return *r;
}

inline std::vector<PathItem> paths(const Sheet& s, const std::string& tag) {
    std::vector<PathItem> out;
    for (const Item& i : s.items) {
        const auto* p = std::get_if<PathItem>(&i);
        if (p && p->tag == tag) out.push_back(*p);
    }
    return out;
}

inline std::vector<TextItem> texts(const Sheet& s,
                                   const std::string& tag = "") {
    std::vector<TextItem> out;
    for (const Item& i : s.items) {
        const auto* t = std::get_if<TextItem>(&i);
        if (t && (tag.empty() || t->tag == tag)) out.push_back(*t);
    }
    return out;
}

inline std::vector<ImageItem> images(const Sheet& s,
                                     const std::string& tag) {
    std::vector<ImageItem> out;
    for (const Item& i : s.items) {
        const auto* m = std::get_if<ImageItem>(&i);
        if (m && m->tag == tag) out.push_back(*m);
    }
    return out;
}

inline std::vector<MarkerItem> markers(const Sheet& s,
                                       const std::string& tag) {
    std::vector<MarkerItem> out;
    for (const Item& i : s.items) {
        const auto* m = std::get_if<MarkerItem>(&i);
        if (m && m->tag == tag) out.push_back(*m);
    }
    return out;
}

/// The frame of a panel as a rectangle.
inline Rect frame(const Sheet& s, std::size_t panel = 0) {
    const auto f = paths(s, "frame");
    REQUIRE(f.size() > panel);
    const Point a = f[panel].start, b = f[panel].segments.at(1).to;
    return {a.x, a.y, b.x - a.x, b.y - a.y};
}

/// Corners of a text: advance width, capital height and 0.236 em below.
inline std::array<Point, 4> corners(const TextItem& t) {
    const double w = *text_width_mm(t.text, t.size_mm, t.weight);
    const double cap = t.size_mm * 1493.0 / 2048.0;
    double x = 0.0, y = 0.0;
    if (t.h_align == HAlign::Center) x = -0.5 * w;
    if (t.h_align == HAlign::Right) x = -w;
    if (t.v_align == VAlign::Middle) y = -0.5 * cap;
    if (t.v_align == VAlign::Top) y = -cap;
    const double d = 0.236 * t.size_mm;
    const double a = t.angle_deg * std::numbers::pi / 180.0;
    std::array<Point, 4> p{{{x, y - d}, {x + w, y - d}, {x + w, y + cap},
                            {x, y + cap}}};
    for (Point& q : p) {
        q = {t.at.x + q.x * std::cos(a) - q.y * std::sin(a),
             t.at.y + q.x * std::sin(a) + q.y * std::cos(a)};
    }
    return p;
}

/// Upright box around a text.
inline Rect bounds(const TextItem& t) {
    const auto p = corners(t);
    double x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
    for (const Point q : p) {
        x0 = std::min(x0, q.x);
        x1 = std::max(x1, q.x);
        y0 = std::min(y0, q.y);
        y1 = std::max(y1, q.y);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

/// Whether two rectangles at any angle overlap: no side of either of them
/// separates them.
inline bool overlap(const std::array<Point, 4>& a,
                    const std::array<Point, 4>& b) {
    for (const auto* r : {&a, &b}) {
        for (const std::size_t k : {std::size_t{1}, std::size_t{3}}) {
            const Point u{(*r)[k].x - (*r)[0].x, (*r)[k].y - (*r)[0].y};
            const double length = std::hypot(u.x, u.y);
            double low[2] = {1e9, 1e9}, high[2] = {-1e9, -1e9};
            for (std::size_t i = 0; i < 8; ++i) {
                const Point q = i < 4 ? a[i] : b[i - 4];
                const double t = (q.x * u.x + q.y * u.y) / length;
                low[i / 4] = std::min(low[i / 4], t);
                high[i / 4] = std::max(high[i / 4], t);
            }
            if (low[0] + 1e-6 >= high[1] || low[1] + 1e-6 >= high[0]) {
                return false;
            }
        }
    }
    return true;
}

inline std::array<Point, 4> corners(const Rect& r) {
    return {{{r.x, r.y}, {r.x + r.width, r.y},
             {r.x + r.width, r.y + r.height}, {r.x, r.y + r.height}}};
}

/// No text leaves the page, touches another text or enters a frame.
inline void check_tidy(const Sheet& s) {
    const auto all = texts(s);
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Rect r = bounds(all[i]);
        INFO(all[i].tag, " '", all[i].text, "'");
        CHECK(r.x >= 0.0);
        CHECK(r.y >= 0.0);
        CHECK(r.x + r.width <= s.width_mm);
        CHECK(r.y + r.height <= s.height_mm);
        for (std::size_t k = 0; k < i; ++k) {
            INFO("and ", all[k].tag, " '", all[k].text, "'");
            CHECK_FALSE(overlap(corners(all[i]), corners(all[k])));
        }
        if (all[i].tag == "legend-label" || all[i].tag == "rule-text") {
            continue;
        }
        for (std::size_t k = 0; k < paths(s, "frame").size(); ++k) {
            CHECK_FALSE(overlap(corners(all[i]), corners(frame(s, k))));
        }
    }
}

inline std::string problem(const Figure& f) {
    const auto r = f.to_sheet();
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().code == code::kFigureInvalid);
    return r.error().message;
}

inline const double kNan = std::numeric_limits<double>::quiet_NaN();

}  // namespace sheet_tools
