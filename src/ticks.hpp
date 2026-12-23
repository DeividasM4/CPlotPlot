#pragma once
/// @file
/// Where the ticks of an axis go and what is written at them. Not
/// installed.

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace cplotplot::detail {

/// Most intervals between ticks on an axis.
inline constexpr int kMaxIntervals = 9;

/// Ticks of one axis, in ascending order.
struct Ticks {
    std::vector<double> at;           ///< Values with a number.
    std::vector<std::string> labels;  ///< Their texts.
    std::vector<double> minor;        ///< Values without a number (log).
    /// What the numbers leave out, e.g. "×10⁶" or "+2.5×10⁹"; often empty.
    std::string note;
};

/// 10^n, correctly rounded.
/// @param n Exponent, -307 .. 308.
/// @return The power.
[[nodiscard]] double power_of_ten(int n);

/// Ticks at multiples of 1, 2, 2.5 or 5 times a power of ten.
/// @param low       Lower limit (finite).
/// @param high      Upper limit, > low.
/// @param intervals Largest number of steps that would fill the range.
/// @return The ticks inside the limits.
[[nodiscard]] Ticks linear_ticks(double low, double high, int intervals);

/// Ticks for an axis where the steps of linear_ticks() leave fewer than two:
/// the roundest step, also 3, 4, 6, 8 or 1.5 times a power of ten, that
/// gives at least two ticks which fit.
/// @param low  Lower limit (finite).
/// @param high Upper limit, > low.
/// @param fits Whether ticks have enough room.
/// @return The ticks, or none when no two fit.
[[nodiscard]] std::optional<Ticks> wide_ticks(
    double low, double high, const std::function<bool(const Ticks&)>& fits);

/// A range widened to multiples of a step between ticks.
struct Outward {
    double low{0.0}, high{0.0};
    int steps{0};  ///< Number of steps between them; 0: out of range.
};

/// The closest multiples of the step of linear_ticks() outside a range.
/// @param low       Lower end (finite).
/// @param high      Upper end, > low.
/// @param intervals Largest number of steps that would fill the range.
/// @return The multiple at or below @p low and that at or above @p high.
[[nodiscard]] Outward outward(double low, double high, int intervals);

/// Ticks for a log axis: powers of ten, with 2 .. 9 between them as minor
/// ticks; 1, 2, 5 steps when the range holds fewer than two powers.
/// @param low       Lower limit, > 0.
/// @param high      Upper limit, > low.
/// @param intervals Largest number of steps.
/// @return The ticks inside the limits.
[[nodiscard]] Ticks log_ticks(double low, double high, int intervals);

/// Labels for ticks set by the user.
/// @param values The values (finite).
/// @return The ticks, in the order given.
[[nodiscard]] Ticks ticks_at(std::span<const double> values);

}  // namespace cplotplot::detail
