#pragma once
/// @file
/// The error type of the library and its stable codes.
///
/// A function that can fail for a reason the caller controls (bad text, a
/// file that cannot be written) returns Expected<T>. A code never changes
/// its meaning; the message is for people and may change.

#include <string>

namespace cplotplot {

/// One failure: a stable code and a message for a person.
struct Error {
    std::string code;     ///< Stable identifier, one of code::k....
    std::string message;  ///< What is wrong, in plain words.

    /// Memberwise equality.
    friend bool operator==(const Error&, const Error&) = default;
};

namespace code {

/// Text that is not valid UTF-8 or holds a control character.
inline constexpr const char* kTextInvalid = "text.invalid";
/// A character the font has no glyph for; the message names it (U+XXXX).
inline constexpr const char* kFontMissingGlyph = "font.missing_glyph";
/// Font bytes that are not a TrueType file the reader accepts.
inline constexpr const char* kFontInvalid = "font.invalid";
/// A sheet that cannot be written: no sheet, a page size or coordinate
/// that is not finite or out of range, a line width or font size not > 0.
inline constexpr const char* kSheetInvalid = "sheet.invalid";
/// A figure that cannot be drawn as it was set up: x and y of different
/// length, bad limits, panels that do not fit together. The message names
/// the panel and the series.
inline constexpr const char* kFigureInvalid = "figure.invalid";
/// An output format that is unknown or cannot draw this figure yet.
inline constexpr const char* kFormatUnsupported = "format.unsupported";
/// An image size or resolution out of range.
inline constexpr const char* kImageInvalid = "image.invalid";
/// A file that could not be written, or a viewer that did not start.
inline constexpr const char* kIoFailed = "io.failed";
/// A colour scale that cannot be used: limits not finite or not in order,
/// a log scale with a limit at or below zero, or gamma not > 0.
inline constexpr const char* kScaleInvalid = "scale.invalid";
/// Bins of a histogram that cannot be used: edges not finite or not in
/// ascending order, a range without length, or too many bins.
inline constexpr const char* kBinsInvalid = "bins.invalid";

}  // namespace code

}  // namespace cplotplot
