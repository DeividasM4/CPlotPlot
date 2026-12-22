#include "bars.hpp"

#include <cplotplot/error.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace cplotplot::detail {

namespace {

Unexpected<Error> invalid(std::size_t series, const Series& s,
                          const std::string& message) {
    std::string at = "series " + std::to_string(series + 1);
    if (!s.label.empty()) at += " (\"" + s.label + "\")";
    return unexpected(Error{code::kFigureInvalid, at + ": " + message});
}

Expected<void> check(std::size_t i, const Series& s, const Series& first) {
    const std::size_t n = s.names.empty() ? s.x.size() : s.names.size();
    if (n != s.y.size()) {
        return invalid(i, s, "there are " + std::to_string(n) +
                                 " bar positions and " +
                                 std::to_string(s.y.size()) + " values");
    }
    if (!(s.width > 0.0 && s.width <= 1.0)) {
        return invalid(i, s, "the width of bars must be above 0 and at "
                             "most 1");
    }
    if (s.horizontal != first.horizontal) {
        return invalid(i, s, "bar() and barh() do not go together in one "
                             "panel");
    }
    // Two positions that are not finite count as equal.
    auto same = [](double a, double b) {
        return a == b || (!std::isfinite(a) && !std::isfinite(b));
    };
    if (s.names != first.names || !std::ranges::equal(s.x, first.x, same)) {
        return invalid(i, s, "all bars of a panel need the same names or "
                             "positions");
    }
    return {};
}

/// Smallest distance between two different positions.
double spacing(std::vector<double> x) {
    std::erase_if(x, [](double v) { return !std::isfinite(v); });
    std::ranges::sort(x);
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t i = 1; i < x.size(); ++i) {
        if (x[i] > x[i - 1]) least = std::min(least, x[i] - x[i - 1]);
    }
    return std::isfinite(least) ? least : 1.0;
}

Expected<void> place_charts(const std::vector<Series>& series, BarPlan& plan) {
    std::vector<std::size_t> which;
    double width = 0.0;
    std::size_t places = 0;  // side by side
    for (std::size_t i = 0; i < series.size(); ++i) {
        if (series[i].kind != SeriesKind::Bars) continue;
        which.push_back(i);
        const Series& s = series[i];
        if (auto ok = check(i, s, series[which[0]]); !ok) return ok;
        width = std::max(width, s.width);
        if (!s.stacked || places == 0) ++places;
    }
    if (which.empty()) return {};
    const Series& first = series[which[0]];
    std::vector<double> at = first.x;
    for (std::size_t k = 0; k < first.names.size(); ++k) {
        at.push_back(static_cast<double>(k));
    }
    const double step = spacing(at);
    const double slot = step * width / static_cast<double>(places);
    std::size_t place = 0;
    std::vector<double> up, down;  // heights of the stacks so far
    for (const std::size_t i : which) {
        const Series& s = series[i];
        if (i != which[0] && !s.stacked) ++place;
        if (i == which[0] || !s.stacked) {
            up.assign(at.size(), 0.0);
            down.assign(at.size(), 0.0);
        }
        for (std::size_t k = 0; k < at.size(); ++k) {
            const double v = s.y[k];
            if (!std::isfinite(at[k]) || !std::isfinite(v)) continue;
            double& base = v < 0.0 ? down[k] : up[k];
            const double low = at[k] - 0.5 * step * width +
                               slot * static_cast<double>(place);
            plan.blocks[i].push_back({low, low + slot, base, base + v,
                                      place > 0, place + 1 < places});
            base += v;
        }
    }
    const double pad = 0.5 * step * width + (1.0 - width) * step;
    for (const double x : at) {
        if (!std::isfinite(x)) continue;
        plan.low = std::min(plan.low, x - pad);
        plan.high = std::max(plan.high, x + pad);
    }
    plan.horizontal = first.horizontal;
    return {};
}

Expected<void> place_histograms(const std::vector<Series>& series,
                                BarPlan& plan) {
    // Values of all histograms that share their bins.
    std::vector<double> shared;
    auto shares = [](const Series& s) {
        return s.kind == SeriesKind::Histogram && s.bins.edges.empty() &&
               !s.bins.range;
    };
    for (const Series& s : series) {
        if (shares(s)) shared.insert(shared.end(), s.y.begin(), s.y.end());
    }
    for (std::size_t i = 0; i < series.size(); ++i) {
        const Series& s = series[i];
        if (s.kind != SeriesKind::Histogram) continue;
        auto edges = bin_edges(shares(s) ? shared : s.y, s.bins);
        if (!edges) return invalid(i, s, edges.error().message);
        const auto h = histogram(s.y, {.edges = std::move(*edges)});
        if (!h) return invalid(i, s, h.error().message);
        double total = 0.0;
        for (const std::int64_t c : h->counts) total += static_cast<double>(c);
        for (std::size_t k = 0; k < h->counts.size(); ++k) {
            const double low = h->edges[k], high = h->edges[k + 1];
            double v = static_cast<double>(h->counts[k]);
            if (s.density && total > 0.0) v /= total * (high - low);
            plan.blocks[i].push_back({low, high, 0.0, v, true, true});
        }
    }
    return {};
}

}  // namespace

Expected<BarPlan> place_bars(const std::vector<Series>& series) {
    BarPlan plan;
    plan.blocks.resize(series.size());
    if (auto ok = place_charts(series, plan); !ok) {
        return unexpected(ok.error());
    }
    if (auto ok = place_histograms(series, plan); !ok) {
        return unexpected(ok.error());
    }
    return plan;
}

}  // namespace cplotplot::detail
