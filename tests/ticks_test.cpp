/// @file
/// Tick values and labels. Every expected list is worked out by hand.

#include "ticks.hpp"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace cplotplot::detail;
using Values = std::vector<double>;
using Labels = std::vector<std::string>;

TEST_CASE("ticks: steps of 1, 2, 2.5 and 5 with exact decimals") {
    Ticks t = linear_ticks(0, 200, 9);  // 22.2 per step at least: 25
    CHECK(t.at == Values{0, 25, 50, 75, 100, 125, 150, 175, 200});
    CHECK(t.labels == Labels{"0", "25", "50", "75", "100", "125", "150",
                             "175", "200"});
    t = linear_ticks(0, 1.02, 9);  // 0.113: 0.2
    CHECK(t.at == Values{0, 0.2, 0.4, 0.6, 0.8, 1.0});
    CHECK(t.labels == Labels{"0.0", "0.2", "0.4", "0.6", "0.8", "1.0"});
    t = linear_ticks(-0.3, 0.3, 6);  // 0.1 exactly
    CHECK(t.at == Values{-0.3, -0.2, -0.1, 0, 0.1, 0.2, 0.3});
    CHECK(t.labels == Labels{"−0.3", "−0.2", "−0.1", "0.0", "0.1", "0.2",
                             "0.3"});
    t = linear_ticks(1, 9, 4);  // 2: 2, 4, 6, 8
    CHECK(t.at == Values{2, 4, 6, 8});
    t = linear_ticks(0, 0.02, 9);  // 0.00222: 0.0025
    CHECK(t.labels.at(1) == "0.0025");
    CHECK(t.labels.at(8) == "0.0200");
    CHECK(t.note.empty());
    t = linear_ticks(95000, 105000, 5);  // 2000
    CHECK(t.labels == Labels{"96000", "98000", "100000", "102000",
                             "104000"});
    CHECK(t.note.empty());
}

TEST_CASE("ticks: large and small numbers move their power to the note") {
    Ticks t = linear_ticks(0, 4e6, 4);
    CHECK(t.at == Values{0, 1e6, 2e6, 3e6, 4e6});
    CHECK(t.labels == Labels{"0", "1", "2", "3", "4"});
    CHECK(t.note == "×10⁶");
    t = linear_ticks(0, 5e-7, 5);
    CHECK(t.labels == Labels{"0", "1", "2", "3", "4", "5"});
    CHECK(t.note == "×10⁻⁷");
    t = linear_ticks(-1.5e12, 1.5e12, 6);
    CHECK(t.labels == Labels{"−1.5", "−1.0", "−0.5", "0.0", "0.5", "1.0",
                             "1.5"});
    CHECK(t.note == "×10¹²");
}

TEST_CASE("ticks: a tiny range on a huge offset") {
    Ticks t = linear_ticks(1e9, 1e9 + 4, 4);
    CHECK(t.at == Values{1e9, 1e9 + 1, 1e9 + 2, 1e9 + 3, 1e9 + 4});
    CHECK(t.labels == Labels{"0", "1", "2", "3", "4"});
    CHECK(t.note == "+1×10⁹");
    t = linear_ticks(-20000.4, -20000, 4);
    CHECK(t.labels == Labels{"−0.4", "−0.3", "−0.2", "−0.1", "0.0"});
    CHECK(t.note == "−20000");
    t = linear_ticks(1.0, 1.0 + 4e-9, 5);
    CHECK(t.labels == Labels{"0", "1", "2", "3", "4"});
    CHECK(t.note == "×10⁻⁹ +1");
    t = linear_ticks(-25000000, -24999995, 5);
    CHECK(t.labels == Labels{"0", "1", "2", "3", "4", "5"});
    CHECK(t.note == "−2.5×10⁷");
    // Years keep all their digits.
    t = linear_ticks(2020, 2026, 6);
    CHECK(t.labels.front() == "2020");
    CHECK(t.note.empty());
}

TEST_CASE("ticks: log axes") {
    Ticks t = log_ticks(1, 1000, 9);
    CHECK(t.at == Values{1, 10, 100, 1000});
    CHECK(t.labels == Labels{"10⁰", "10¹", "10²", "10³"});
    CHECK(t.minor.size() == 3 * 8);
    t = log_ticks(0.05, 20, 9);
    CHECK(t.at == Values{0.1, 1, 10});
    CHECK(t.labels == Labels{"10⁻¹", "10⁰", "10¹"});
    // 0.05 to 0.09, 0.2 to 0.9, 2 to 9, 20.
    CHECK(t.minor.size() == 5 + 8 + 8 + 1);
    // 30 decades with at most 5 steps: every seventh power is 1e0, 1e7 ...
    t = log_ticks(1, 1e30, 5);
    CHECK(t.at.size() <= 6);
    CHECK(t.at.front() == 1);
    CHECK(t.at.at(1) == doctest::Approx(1e6));
    // Fewer than two powers: 1, 2, 5 steps, or linear ones.
    t = log_ticks(1.5, 60, 9);
    CHECK(t.at == Values{2, 5, 10, 20, 50});
    CHECK(t.labels == Labels{"2", "5", "10", "20", "50"});
    t = log_ticks(3, 4, 5);
    CHECK(t.at == Values{3, 3.2, 3.4, 3.6, 3.8, 4});
}

TEST_CASE("ticks: wide steps where the usual ones leave fewer than two") {
    auto at_most = [](std::size_t n) {
        return [n](const Ticks& t) { return t.at.size() <= n; };
    };
    // 1 and 2 give 9 and 5 ticks, 5 only the zero, 2.5 and 4 three.
    auto t = wide_ticks(-0.047, 0.047, at_most(4));
    REQUIRE(t.has_value());
    CHECK(t->at == Values{-0.025, 0, 0.025});
    t = wide_ticks(-0.047, 0.047, [](const Ticks& all) {
        return all.at.size() < 5 && all.at.back() > 0.03;
    });
    REQUIRE(t.has_value());
    CHECK(t->at == Values{-0.04, 0, 0.04});
    CHECK(t->labels == Labels{"−0.04", "0.00", "0.04"});
    // 1.2 and 1.6 are the only multiples of 0.4; of 0.5 there is one.
    t = wide_ticks(1.12, 1.88, at_most(2));
    REQUIRE(t.has_value());
    CHECK(t->at == Values{1.2, 1.6});
    CHECK_FALSE(wide_ticks(-1, 1, at_most(1)).has_value());
}

TEST_CASE("ticks: set by hand") {
    Ticks t = ticks_at(Values{-5, 0, 5});
    CHECK(t.labels == Labels{"−5", "0", "5"});
    t = ticks_at(Values{0, 0.5, 1});
    CHECK(t.labels == Labels{"0.0", "0.5", "1.0"});
    t = ticks_at(Values{0.125});
    CHECK(t.labels == Labels{"0.125"});
    t = ticks_at(Values{0});
    CHECK(t.labels == Labels{"0"});
    CHECK(ticks_at(Values{}).at.empty());
    t = ticks_at(Values{100, 300});
    CHECK(t.labels == Labels{"100", "300"});
}
