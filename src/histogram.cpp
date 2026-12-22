#include <cplotplot/histogram.hpp>

#include "bars.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

namespace cplotplot {

namespace {

constexpr int kMaxBins = 1'000'000;
constexpr int kMaxAutomatic = 200;

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kBinsInvalid, std::move(message)});
}

/// Quantile of sorted values, straight between neighbours.
double quantile(const std::vector<double>& sorted, double q) {
    const double at = q * static_cast<double>(sorted.size() - 1);
    const auto i = static_cast<std::size_t>(at);
    const std::size_t k = std::min(i + 1, sorted.size() - 1);
    return sorted[i] + (at - static_cast<double>(i)) * (sorted[k] - sorted[i]);
}

/// The larger number of bins of two rules: Sturges, log2(n) + 1, and
/// Freedman-Diaconis, bins as wide as 2 IQR / cbrt(n). Counted without
/// logarithm and cube root, whose last digits differ between compilers.
int automatic_count(const std::vector<double>& sorted) {
    const std::size_t n = sorted.size();
    const double range = sorted.back() - sorted.front();
    if (!(range > 0.0)) return 1;
    int count = 1 + static_cast<int>(std::bit_width(n - 1));
    const double iqr = quantile(sorted, 0.75) - quantile(sorted, 0.25);
    const double ratio = 2.0 * iqr / range;
    if (!(ratio > 0.0)) return count;
    while (count < kMaxAutomatic) {
        const double k = count * ratio;
        if (k * k * k >= static_cast<double>(n) * (1.0 - 1e-12)) break;
        ++count;
    }
    return count;
}

std::vector<double> equal_bins(double low, double high, int count) {
    std::vector<double> edges;
    edges.reserve(static_cast<std::size_t>(count) + 1);
    for (int i = 0; i < count; ++i) {
        edges.push_back(low + (high - low) * i / count);
    }
    edges.push_back(high);
    return edges;
}

bool ascending(const std::vector<double>& edges) {
    return std::ranges::adjacent_find(edges, [](double a, double b) {
               return !(a < b);
           }) == edges.end();
}

}  // namespace

Expected<std::vector<double>> detail::bin_edges(std::span<const double> values,
                                                const Bins& bins) {
    if (!bins.edges.empty()) {
        if (bins.count != 0 || bins.range) {
            return invalid("give either the edges of the bins or their "
                           "number and range");
        }
        if (bins.edges.size() < 2 || !ascending(bins.edges) ||
            !std::isfinite(bins.edges.front()) ||
            !std::isfinite(bins.edges.back())) {
            return invalid("the edges of the bins must be at least two "
                           "finite numbers in ascending order");
        }
        return bins.edges;
    }
    if (bins.count < 0 || bins.count > kMaxBins) {
        return invalid("the number of bins must be between 1 and " +
                       std::to_string(kMaxBins) + ", or 0 for automatic");
    }
    if (bins.range) {
        const auto [a, b] = *bins.range;
        if (!std::isfinite(a) || !std::isfinite(b) || !(a < b) ||
            !std::isfinite(b - a)) {
            return invalid("the range of the bins needs two finite numbers "
                           "in ascending order");
        }
    }
    std::vector<double> v;
    for (const double x : values) {
        if (!std::isfinite(x)) continue;
        if (bins.range && (x < bins.range->first || x > bins.range->second)) {
            continue;
        }
        v.push_back(x);
    }
    double low = 0.0, high = 1.0;
    if (bins.count == 0) std::ranges::sort(v);
    if (!v.empty()) {
        const auto [a, b] = std::ranges::minmax(v);
        low = a;
        high = b;
    }
    const int count = bins.count > 0 ? bins.count
                      : v.empty()    ? 1
                                     : automatic_count(v);
    if (bins.count == 0 && !bins.range && !v.empty() &&
        std::max(std::abs(low), std::abs(high)) < 1e15 &&
        std::ranges::all_of(v, [](double x) { return x == std::floor(x); })) {
        const double width = std::max(1.0, std::ceil((high - low) / count));
        std::vector<double> edges{low - 0.5};
        while (edges.back() < high) edges.push_back(edges.back() + width);
        return edges;
    }
    if (bins.range) {
        low = bins.range->first;
        high = bins.range->second;
    } else if (low == high) {
        const double half = low != 0.0 ? 0.05 * std::abs(low) : 0.5;
        low -= half;
        high += half;
    }
    if (!std::isfinite(high - low)) {
        return invalid("the values are too far apart for bins");
    }
    std::vector<double> edges = equal_bins(low, high, count);
    if (!ascending(edges)) {
        return invalid("the values are too close together for " +
                       std::to_string(count) + " bins");
    }
    return edges;
}

Expected<Histogram> histogram(std::span<const double> values,
                              const Bins& bins) {
    auto edges = detail::bin_edges(values, bins);
    if (!edges) return unexpected(edges.error());
    Histogram h;
    h.edges = std::move(*edges);
    h.counts.assign(h.edges.size() - 1, 0);
    for (const double v : values) {
        if (!std::isfinite(v)) {
            ++h.not_finite;
        } else if (v < h.edges.front()) {
            ++h.below;
        } else if (v > h.edges.back()) {
            ++h.above;
        } else {
            const auto next = std::ranges::upper_bound(h.edges, v);
            const auto i = static_cast<std::size_t>(next - h.edges.begin());
            ++h.counts[std::min(i, h.counts.size()) - 1];
        }
    }
    return h;
}

}  // namespace cplotplot
