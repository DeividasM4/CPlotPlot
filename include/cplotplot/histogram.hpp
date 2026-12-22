#pragma once
/// @file
/// Counting values in bins.

#include <cplotplot/error.hpp>
#include <cplotplot/expected.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace cplotplot {

/// The bins of a histogram. By default their number follows from the data
/// (numpy's rule "auto", at most 200), and they reach from the smallest to
/// the largest value. Data that are all whole numbers then get bins of
/// whole width whose edges lie half way between two whole numbers.
struct Bins {
    int count{0};  ///< Number of equal bins, up to 1 000 000; 0: automatic.
    /// All edges in ascending order, at least two; the bins may differ in
    /// width. Leave count and range out then.
    std::vector<double> edges{};
    /// First and last edge of equal bins. Default: those of the data.
    std::optional<std::pair<double, double>> range{};
};

/// Values counted in bins.
struct Histogram {
    std::vector<double> edges{};         ///< One more than counts.
    std::vector<std::int64_t> counts{};  ///< Values in each bin.
    std::int64_t below{0};       ///< Values below the first edge.
    std::int64_t above{0};       ///< Values above the last edge.
    std::int64_t not_finite{0};  ///< Infinite values and NaN.
};

/// Count values in bins. A value on an edge belongs to the bin above it;
/// one on the last edge belongs to the last bin.
/// @param values The values, in any order.
/// @param bins   The bins.
/// @return Edges and counts, or `bins.invalid`.
[[nodiscard]] Expected<Histogram> histogram(std::span<const double> values,
                                            const Bins& bins = {});

}  // namespace cplotplot
