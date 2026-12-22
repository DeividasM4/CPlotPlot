#pragma once
/// @file
/// The display list of a page: what every renderer draws.
///
/// A Sheet is a page size and an ordered list of primitives in paper
/// millimetres, origin at the bottom-left corner of the page, x to the
/// right, y up (PDF's orientation). The PDF writer (pdf.hpp), the SVG
/// writer (svg.hpp) and an app's preview draw the same list; they
/// never read the semantic tags, which exist for tests and the preview's
/// hover only. Items are drawn in list order (later items on top).
///
/// Geometry is exact as stored: a path is straight segments and cubic
/// Bézier segments, written to PDF and SVG with the same control points.
/// Circular arcs are approximated by cubic Béziers when they are added
/// (append_arc(); the radial error bound is arc_bezier_error()).
///
/// Depends on nothing but the standard library.

#include <cstdint>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace cplotplot {

/// PDF points per millimetre: 1 mm = 72 / 25.4 pt.
inline constexpr double kPointsPerMm = 72.0 / 25.4;
/// ISO 128 thick line width [mm] (outlines, visible edges).
inline constexpr double kThickLineMm = 0.5;
/// ISO 128 thin line width [mm] (dimensions, axis, hatching).
inline constexpr double kThinLineMm = 0.25;
/// Default largest radial distance of an arc's Bézier approximation from
/// the true circle [mm on paper] used by append_arc(): 0.1 µm, far below
/// any line width (the PDF writer rounds to 0.0001 pt, about 35 nm).
inline constexpr double kArcMaxErrorMm = 1e-4;
/// Largest |coordinate| [mm] a sheet may hold (100 m): beyond it a
/// writer refuses the sheet (`sheet.invalid`), which keeps every
/// number in the PDF within the reals every reader accepts.
inline constexpr double kMaxCoordinateMm = 1e5;

/// Paper formats for full-page sheets; any other size is set directly. Sheets are always landscape: the page
/// is wider than tall, never rotated.
enum class PageFormat : std::uint8_t {
    A4,      ///< ISO 216 A4, 297 mm x 210 mm landscape.
    A3,      ///< ISO 216 A3, 420 mm x 297 mm landscape.
    Letter,  ///< US Letter, 11 in x 8.5 in = 279.4 mm x 215.9 mm landscape.
};

/// Width and height of a page [mm].
struct PageSize {
    double width_mm{0.0};   ///< Horizontal extent [mm].
    double height_mm{0.0};  ///< Vertical extent [mm].
};

/// Landscape size of a paper format.
/// @param format The paper format.
/// @return Its size with width > height [mm].
[[nodiscard]] PageSize landscape_size(PageFormat format) noexcept;

/// A point on the sheet [mm], origin bottom-left, y up.
struct Point {
    double x{0.0};  ///< Horizontal coordinate [mm].
    double y{0.0};  ///< Vertical coordinate [mm].

    /// Memberwise equality (exact).
    friend bool operator==(const Point&, const Point&) = default;
};

/// ISO 128-20 line type of a stroke.
enum class LineType : std::uint8_t {
    Continuous,  ///< Solid line (type 01).
    Dashed,      ///< Dashes 12 d, gaps 3 d (type 02), d = line width.
    Chain,       ///< Long dash 24 d, gap 3 d, dot 0.5 d, gap 3 d (type 04,
                 ///< long-dashed dotted: axes and centre lines).
};

/// How a path's line is drawn.
struct Stroke {
    double width_mm{kThinLineMm};             ///< Line width [mm], > 0.
    LineType type{LineType::Continuous};      ///< Line type.

    /// Memberwise equality.
    friend bool operator==(const Stroke&, const Stroke&) = default;
};

/// Dash array of a stroke [mm on paper]: alternating dash and gap
/// lengths starting with a dash, phase 0, from the ISO 128-20 element
/// lengths (multiples of the line width d) of its LineType. Both writers
/// use this array (PDF `d` operator, SVG `stroke-dasharray`). The lines
/// end in butt caps, so a dash is drawn exactly as long as listed.
/// @param stroke The stroke.
/// @return Empty for Continuous; {12d, 3d} for Dashed; {24d, 3d, 0.5d,
///         3d} for Chain.
[[nodiscard]] std::vector<double> dash_pattern(const Stroke& stroke);

/// What is painted of a path. Fill uses the non-zero winding rule and is
/// always black, as is the stroke.
enum class Paint : std::uint8_t {
    Stroke,      ///< Outline only.
    Fill,        ///< Interior only (e.g. arrowheads); the path is closed.
    FillStroke,  ///< Interior, then outline.
};

/// Kind of a path segment.
enum class SegmentKind : std::uint8_t {
    Line,   ///< Straight line to `to`.
    Cubic,  ///< Cubic Bézier with control points c1, c2 to `to`.
};

/// One segment of a path, starting at the previous segment's end.
struct Segment {
    SegmentKind kind{SegmentKind::Line};  ///< Segment kind.
    Point c1{};  ///< First control point (Cubic only).
    Point c2{};  ///< Second control point (Cubic only).
    Point to{};  ///< End point.

    /// Memberwise equality.
    friend bool operator==(const Segment&, const Segment&) = default;
};

/// A single connected path (one subpath).
struct PathItem {
    Point start{};                  ///< First point [mm].
    std::vector<Segment> segments;  ///< Segments in drawing order.
    bool closed{false};  ///< Whether the end joins back to start.
    Paint paint{Paint::Stroke};     ///< Stroke, fill or both.
    Stroke stroke{};                ///< Line width and type when stroked.
    std::string tag;  ///< Semantic tag (tests and preview only).

    /// Append a straight segment.
    /// @param to End point [mm].
    void line_to(Point to);
    /// Append a cubic Bézier segment.
    /// @param c1 First control point [mm].
    /// @param c2 Second control point [mm].
    /// @param to End point [mm].
    void curve_to(Point c1, Point c2, Point to);
    /// End point of the last segment, or start when there is none.
    /// @return The current point [mm].
    [[nodiscard]] Point current() const noexcept;
};

/// Build an open or closed polyline.
/// @param points Vertices in order [mm]; at least one.
/// @param closed Whether to close the path.
/// @param stroke Line width and type.
/// @param tag    Semantic tag.
/// @return The path (start = points[0]; empty segments for one point).
[[nodiscard]] PathItem polyline(std::span<const Point> points, bool closed,
                                Stroke stroke, std::string tag);

/// Largest radial distance from the circle of the standard cubic Bézier
/// approximation of a circular arc (control points on the end tangents at
/// distance k r, k = 4/3 tan(sweep / 4)): the curve meets the circle at
/// both ends and the middle and bulges outwards in between by
/// e = r (2/27) sin^6(sweep/4) / cos^2(sweep/4), increasing with the
/// sweep (e = 2.725e-4 r for a quarter circle).
/// @param radius Arc radius [mm], >= 0.
/// @param sweep  Angular extent of one Bézier segment [rad], |sweep| <=
///               pi.
/// @return The error bound [mm].
[[nodiscard]] double arc_bezier_error(double radius, double sweep) noexcept;

/// Append a circular arc as cubic Bézier segments. The arc runs from
/// angle @p a0 to @p a0 + @p sweep (radians, counter-clockwise from +x;
/// a negative sweep runs clockwise) around @p centre. It is split into
/// the fewest equal segments of at most 90 degrees each whose
/// arc_bezier_error() is <= @p max_error_mm. A straight segment joins the
/// path's current point to the arc's start unless they are equal.
/// @param path         Path to extend.
/// @param centre       Centre [mm].
/// @param radius       Radius [mm], finite and > 0.
/// @param a0           Start angle [rad].
/// @param sweep        Angular extent [rad], 0 < |sweep| <= 2 pi.
/// @param max_error_mm Error bound [mm], > 0 (default kArcMaxErrorMm).
/// @return False (path unchanged) when an argument is out of range.
bool append_arc(PathItem& path, Point centre, double radius, double a0,
                double sweep, double max_error_mm = kArcMaxErrorMm);

/// A full circle as a closed path of Bézier segments (append_arc() from
/// angle 0 through 2 pi).
/// @param centre Centre [mm].
/// @param radius Radius [mm], finite and > 0.
/// @param stroke Line width and type.
/// @param paint  Stroke, fill or both.
/// @param tag    Semantic tag.
/// @return The circle; an empty path at @p centre when @p radius is out of
///         range.
[[nodiscard]] PathItem circle(Point centre, double radius, Stroke stroke,
                              Paint paint, std::string tag);

/// Horizontal alignment of a text line at its anchor.
enum class HAlign : std::uint8_t {
    Left,    ///< The line starts at the anchor.
    Center,  ///< The middle of the advance width is at the anchor.
    Right,   ///< The line ends (advance width) at the anchor.
};

/// Vertical alignment of a text line at its anchor.
enum class VAlign : std::uint8_t {
    Baseline,  ///< The baseline passes through the anchor.
    Middle,    ///< Half the capital height is at the anchor.
    Top,       ///< The capital height is at the anchor.
};

/// Direction of a text line.
enum class TextRotation : std::uint8_t {
    None,   ///< Left to right along +x.
    Ccw90,  ///< Bottom to top along +y (rotated 90 degrees CCW).
};

/// One line of text in the sheet's font (DejaVu Sans Book).
///
/// The advance widths of the embedded font place the glyphs: no kerning,
/// no ligatures, left to right only. The text must be valid
/// UTF-8 without control characters and every character must have a
/// glyph in the font, or the writers refuse the sheet.
struct TextItem {
    Point at{};              ///< Anchor [mm].
    double size_mm{3.5};     ///< Font size: the em height [mm], > 0.
    std::string text;        ///< UTF-8, one line.
    HAlign h_align{HAlign::Left};       ///< Horizontal alignment.
    VAlign v_align{VAlign::Baseline};   ///< Vertical alignment.
    TextRotation rotation{TextRotation::None};  ///< Direction.
    std::string tag;  ///< Semantic tag (tests and preview only).
};

/// One primitive of the display list.
using Item = std::variant<PathItem, TextItem>;

/// A sheet: one page.
struct Sheet {
    double width_mm{0.0};     ///< Page width [mm], > 0.
    double height_mm{0.0};    ///< Page height [mm], > 0.
    std::vector<Item> items;  ///< Primitives in drawing order.
};

/// An empty landscape sheet of a paper format.
/// @param format Paper format.
/// @return A sheet with landscape_size(format) and no items.
[[nodiscard]] Sheet make_sheet(PageFormat format);

}  // namespace cplotplot
