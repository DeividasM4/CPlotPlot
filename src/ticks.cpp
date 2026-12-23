#include "ticks.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace cplotplot::detail {

namespace {

/// The double closest to digits x 10^exponent.
double decimal(std::int64_t digits, int exponent) {
    const std::string s =
        std::to_string(digits) + "e" + std::to_string(exponent);
    double v = 0.0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

int digit_count(std::int64_t v) {
    int n = 1;
    for (v = std::abs(v); v >= 10; v /= 10) ++n;
    return n;
}

std::int64_t int_power(int n) {
    std::int64_t p = 1;
    for (int i = 0; i < n; ++i) p *= 10;
    return p;
}

/// An exact decimal number with a real minus sign: digits x 10^exponent.
std::string plain(std::int64_t digits, int exponent) {
    std::string s = std::to_string(std::abs(digits));
    if (exponent >= 0) {
        if (digits != 0) s.append(static_cast<std::size_t>(exponent), '0');
    } else {
        const auto decimals = static_cast<std::size_t>(-exponent);
        if (s.size() <= decimals) s.insert(0, decimals + 1 - s.size(), '0');
        s.insert(s.size() - decimals, ".");
    }
    return digits < 0 ? "−" + s : s;
}

std::string superscript(int n) {
    static constexpr std::array<std::string_view, 10> kDigit = {
        "⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹"};
    std::string out = n < 0 ? "⁻" : "";
    for (const char c : std::to_string(std::abs(n))) {
        out += kDigit[static_cast<std::size_t>(c - '0')];
    }
    return out;
}

/// Labels for the numbers k x 10^e. All get the same decimals. Leading
/// digits that never change and large powers of ten go to the note.
void write_labels(std::vector<std::int64_t> k, int e, Ticks& out) {
    if (k.empty()) return;
    auto shorten = [&] {
        auto tens = [](std::int64_t v) { return v % 10 == 0; };
        while (std::all_of(k.begin(), k.end(), tens) &&
               std::any_of(k.begin(), k.end(),
                           [](std::int64_t v) { return v != 0; })) {
            for (std::int64_t& v : k) v /= 10;
            ++e;
        }
    };
    auto largest = [&] {
        std::int64_t m = 0;
        for (const std::int64_t v : k) m = std::max(m, std::abs(v));
        return m;
    };
    shorten();

    std::string offset;
    const auto [lo, hi] = std::minmax_element(k.begin(), k.end());
    if (*hi > *lo && (*lo > 0 || *hi < 0)) {
        // The shortest number that leaves little more than the range: try
        // rounding to large powers of ten first.
        const std::int64_t unit = int_power(digit_count(*hi - *lo));
        const std::int64_t near = *lo > 0 ? *lo : *hi;
        std::int64_t base = near / unit * unit;
        for (int n = digit_count(near) - 1; int_power(n) > unit; --n) {
            const std::int64_t p = int_power(n);
            const std::int64_t rounded =
                (near + (near > 0 ? p / 2 : -p / 2)) / p * p;
            if (std::max(std::abs(*lo - rounded), std::abs(*hi - rounded)) <=
                unit) {
                base = rounded;
                break;
            }
        }
        const int saved = digit_count(largest()) -
                          digit_count(std::max(std::abs(*lo - base),
                                               std::abs(*hi - base)));
        if (base != 0 && saved >= 4) {
            for (std::int64_t& v : k) v -= base;
            int be = e;
            while (base % 10 == 0) {
                base /= 10;
                ++be;
            }
            const int order = digit_count(base) - 1 + be;
            offset = base < 0 ? "−" : "+";
            base = std::abs(base);
            if (order >= 6 || order <= -4) {
                offset += plain(base, 1 - digit_count(base)) + "×10" +
                          superscript(order);
            } else {
                offset += plain(base, be);
            }
        }
    }
    const std::int64_t top = largest();
    const int order = top == 0 ? 0 : digit_count(top) - 1 + e;
    if (order >= 6 || order <= -4) {
        out.note = "×10" + superscript(order);
        e -= order;
    }
    if (!offset.empty()) {
        if (!out.note.empty()) out.note += " ";
        out.note += offset;
    }
    for (const std::int64_t v : k) {
        out.labels.push_back(plain(v, v == 0 && e > 0 ? 0 : e));
    }
}

}  // namespace

double power_of_ten(int n) { return decimal(1, n); }

namespace {

/// A step between ticks: m x 10^e; m = 0: out of range.
struct Step {
    std::int64_t m{0};
    int e{0};
};

Step nice_step(double low, double high, int intervals) {
    // Divided first, because the difference can be too large for a double.
    const double parts = std::max(intervals, 1);
    const double least = high / parts - low / parts;
    if (!std::isfinite(least)) return {};
    int e = static_cast<int>(std::floor(std::log10(least)));
    // Steps in tenths of the power, so that 2.5 is a whole number.
    std::int64_t m = 100;
    for (const std::int64_t c : {10, 20, 25, 50}) {
        if (decimal(c, e - 1) >= least * (1.0 - 1e-9)) {
            m = c;
            break;
        }
    }
    e -= 1;
    if (!(decimal(m, e) > 0.0)) return {};
    return {m, e};
}

}  // namespace

Outward outward(double low, double high, int intervals) {
    const auto [m, e] = nice_step(low, high, intervals);
    if (m == 0) return {};
    const double step = decimal(m, e);
    // An end that is a multiple of the step but for rounding stays.
    const double slack = 1e-9 * high - 1e-9 * low;
    const double first = std::floor((low + slack) / step);
    const double last = std::ceil((high - slack) / step);
    if (!(std::abs(first) < 1e15 && std::abs(last) < 1e15)) return {};
    const auto a = static_cast<std::int64_t>(first);
    const auto b = static_cast<std::int64_t>(last);
    return {decimal(a * m, e), decimal(b * m, e), static_cast<int>(b - a)};
}

namespace {

/// The multiples of a step inside a range.
Ticks multiples(double low, double high, Step s) {
    Ticks out;
    const auto [m, e] = s;
    const double step = decimal(m, e);
    // A limit that is a multiple of the step but for rounding counts.
    const double slack = 1e-9 * high - 1e-9 * low;
    const auto first = static_cast<std::int64_t>(
        std::ceil((low - slack) / step));
    const auto last = static_cast<std::int64_t>(
        std::floor((high + slack) / step));
    std::vector<std::int64_t> k;
    for (std::int64_t i = first; i <= last && k.size() < 1000; ++i) {
        k.push_back(i * m);
        out.at.push_back(decimal(i * m, e));
    }
    write_labels(k, e, out);
    return out;
}

}  // namespace

Ticks linear_ticks(double low, double high, int intervals) {
    const Step s = nice_step(low, high, intervals);
    return s.m == 0 ? ticks_at(std::array{0.0}) : multiples(low, high, s);
}

std::optional<Ticks> wide_ticks(
    double low, double high, const std::function<bool(const Ticks&)>& fits) {
    const double range = high - low;
    if (!std::isfinite(range) || !(range > 0.0)) return std::nullopt;
    const int top = static_cast<int>(std::floor(std::log10(range)));
    // Steps in tenths of the power, so that 2.5 is a whole number.
    for (const std::int64_t m : {10, 20, 50, 25, 40, 30, 60, 80, 15}) {
        for (int e = top; e >= top - 1; --e) {
            const double step = decimal(m, e - 1);
            if (!(step > 0.0) || step > range * (1.0 + 1e-9)) continue;
            Ticks t = multiples(low, high, {m, e - 1});
            if (t.at.size() >= 2 && fits(t)) return t;
        }
    }
    return std::nullopt;
}

Ticks log_ticks(double low, double high, int intervals) {
    const double a = low * (1.0 - 1e-9), b = high * (1.0 + 1e-9);
    int first = static_cast<int>(std::floor(std::log10(low))) - 1;
    first = std::max(first, -307);
    while (first < 308 && power_of_ten(first) < a) ++first;
    int last = first - 1;
    while (last < 308 && power_of_ten(last + 1) <= b) ++last;
    const int count = last - first + 1;
    Ticks out;
    if (count >= 2) {
        const int stride = 1 + (count - 2) / std::max(intervals, 1);
        for (int n = first; n <= last; ++n) {
            if ((n - first) % stride == 0) {
                out.at.push_back(power_of_ten(n));
                out.labels.push_back("10" + superscript(n));
            } else {
                out.minor.push_back(power_of_ten(n));
            }
        }
        if (stride > 4) out.minor.clear();  // too close to tell apart
        if (stride == 1) {
            for (int n = std::max(first - 1, -307); n <= last; ++n) {
                for (int d = 2; d <= 9; ++d) {
                    const double v = decimal(d, n);
                    if (v >= a && v <= b) out.minor.push_back(v);
                }
            }
        }
        return out;
    }
    std::vector<std::int64_t> digits;
    std::vector<int> exponents;
    for (int n = std::max(first - 1, -307); n <= std::min(last + 1, 307);
         ++n) {
        for (const std::int64_t d : {1, 2, 5}) {
            const double v = decimal(d, n);
            if (v < a || v > b) continue;
            digits.push_back(d);
            exponents.push_back(n);
            out.at.push_back(v);
        }
    }
    if (digits.size() < 3) return linear_ticks(low, high, intervals);
    const int e = *std::min_element(exponents.begin(), exponents.end());
    for (std::size_t i = 0; i < digits.size(); ++i) {
        digits[i] *= int_power(exponents[i] - e);
    }
    write_labels(digits, e, out);
    return out;
}

Ticks ticks_at(std::span<const double> values) {
    Ticks out;
    out.at.assign(values.begin(), values.end());
    if (values.empty()) return out;
    double top = 0.0;
    for (const double v : values) top = std::max(top, std::abs(v));
    // The fewest decimals that show every value to 9 digits of the largest.
    const int order =
        top > 0.0 ? static_cast<int>(std::floor(std::log10(top))) : 0;
    std::vector<std::int64_t> k(values.size());
    int e = order;
    for (; e > order - 9; --e) {
        bool good = true;
        for (std::size_t i = 0; i < values.size() && good; ++i) {
            const double scaled = values[i] * power_of_ten(-e);
            k[i] = static_cast<std::int64_t>(std::floor(scaled + 0.5));
            good = std::abs(scaled - static_cast<double>(k[i])) <=
                   1e-9 * top * power_of_ten(-e);
        }
        if (good) break;
    }
    if (e == order - 9) {
        for (std::size_t i = 0; i < values.size(); ++i) {
            k[i] = static_cast<std::int64_t>(
                std::floor(values[i] * power_of_ten(-e) + 0.5));
        }
    }
    write_labels(k, e, out);
    return out;
}

}  // namespace cplotplot::detail
