/// @file
/// Colour maps and scaling. Oracles: the published tables in
/// third_party/colormaps/ for the colours; positions worked out by hand.
/// A position t lies in table entry floor(256 t), and 1 in the last one.

#include <cplotplot/colormap.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace cplotplot;

constexpr double kPi = std::numbers::pi;
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kMax = std::numeric_limits<double>::max();
constexpr Color kClear{0, 0, 0, 0};

/// The published table, rounded to 8 bits.
std::vector<Color> published(const std::string& name) {
    std::ifstream in(std::string(CPLOTPLOT_COLORMAP_DIR "/") + name +
                     ".txt");
    REQUIRE(in.good());
    const auto byte = [](double x) {
        return static_cast<std::uint8_t>(std::lround(255.0 * x));
    };
    std::vector<Color> out;
    double r = 0;
    double g = 0;
    double b = 0;
    while (in >> r >> g >> b) out.push_back({byte(r), byte(g), byte(b)});
    if (name == "twilight") {
        // 510 colours: the one at the middle of each of our 256 steps.
        REQUIRE(out.size() == 510);
        std::vector<Color> some;
        for (std::size_t i = 0; i < 256; ++i) {
            const double t = (static_cast<double>(i) + 0.5) / 256.0;
            some.push_back(out[static_cast<std::size_t>(510.0 * t)]);
        }
        return some;
    }
    REQUIRE(out.size() == 256);
    return out;
}

/// Compare the colours of @p values with table entries worked out by hand;
/// entry -1 stands for transparent.
void check(const std::string& name, Colormap map,
           const std::vector<double>& values, const ColorScale& scale,
           const std::vector<int>& entries) {
    const std::vector<Color> table = published(name);
    const auto got = map_colors(values, map, scale);
    REQUIRE(got.has_value());
    REQUIRE(got->size() == entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        CAPTURE(i);
        const int e = entries[i];
        const Color want =
            e < 0 ? kClear : table[static_cast<std::size_t>(e)];
        CHECK(((*got)[i] == want));
    }
}

void check_invalid(Colormap map, const ColorScale& scale) {
    const auto got = map_colors(std::vector<double>{1.0, 2.0}, map, scale);
    REQUIRE_FALSE(got.has_value());
    CHECK(got.error().code == code::kScaleInvalid);
}

}  // namespace

TEST_CASE("every table equals the published one") {
    const std::array<std::pair<const char*, Colormap>, 6> maps{{
        {"viridis", Colormap::Viridis}, {"turbo", Colormap::Turbo},
        {"balance", Colormap::Balance}, {"romaO", Colormap::RomaO},
        {"twilight", Colormap::Twilight}, {"inferno", Colormap::Inferno}}};
    for (const auto& [name, map] : maps) {
        CAPTURE(name);
        const std::vector<Color> want = published(name);
        for (std::size_t i = 0; i < want.size(); ++i) {
            CAPTURE(i);
            const double t = (static_cast<double>(i) + 0.5) / 256.0;
            CHECK((sample(map, t) == want[i]));
        }
    }
    // Known hexadecimal end colours of viridis: 440154 and FDE725.
    CHECK((sample(Colormap::Viridis, 0.0) == Color{0x44, 0x01, 0x54}));
    CHECK((sample(Colormap::Viridis, 1.0) == Color{0xfd, 0xe7, 0x25}));
    // And of inferno: 000004 and FCFFA4.
    CHECK((sample(Colormap::Inferno, 0.0) == Color{0x00, 0x00, 0x04}));
    CHECK((sample(Colormap::Inferno, 1.0) == Color{0xfc, 0xff, 0xa4}));
}

TEST_CASE("sample outside 0 to 1") {
    const auto v = published("viridis");
    CHECK((sample(Colormap::Viridis, -3.0) == v[0]));
    CHECK((sample(Colormap::Viridis, 7.0) == v[255]));
    CHECK((sample(Colormap::Viridis, kNan) == kClear));
    CHECK((sample(Colormap::Viridis, kInf) == kClear));
    const auto o = published("romaO");
    CHECK((sample(Colormap::RomaO, 1.25) == o[64]));
    CHECK((sample(Colormap::RomaO, -0.25) == o[192]));
    CHECK((sample(Colormap::RomaO, 1.0) == o[0]));
    CHECK((sample(Colormap::RomaO, -1e-300) == o[255]));
}

TEST_CASE("linear: automatic and given limits") {
    check("viridis", Colormap::Viridis, {10, 11, 12, 13, 14}, {},
          {0, 64, 128, 192, 255});
    check("turbo", Colormap::Turbo, {14, 10, 11}, {}, {255, 0, 64});
    check("inferno", Colormap::Inferno, {14, 10, 11}, {}, {255, 0, 64});
    // Outside the limits: the end colours.
    check("viridis", Colormap::Viridis, {-1, 0, 1, 2, 3},
          {.vmin = 0.0, .vmax = 2.0}, {0, 0, 128, 255, 255});
    // One limit given, the other from the data: 0 to 8.
    check("viridis", Colormap::Viridis, {2, 8}, {.vmin = 0.0}, {64, 255});
    check("viridis", Colormap::Viridis, {0, 2}, {.vmax = 8.0}, {0, 64});
}

TEST_CASE("values that are not finite are transparent and not counted") {
    check("viridis", Colormap::Viridis, {kNan, 0, kInf, 1, 2, -kInf}, {},
          {-1, 0, -1, 128, 255, -1});
    check("romaO", Colormap::RomaO, {kNan, kInf}, {}, {-1, -1});
    for (const Colormap m : {Colormap::Viridis, Colormap::Balance}) {
        check("viridis", m, {kNan, kNan}, {}, {-1, -1});
        check("viridis", m, {}, {}, {});
    }
}

TEST_CASE("equal values") {
    check("viridis", Colormap::Viridis, {5, 5}, {}, {128, 128});
    check("viridis", Colormap::Viridis, {5, 5},
          {.scaling = Scaling::Power, .gamma = 3.0}, {128, 128});
    // At or beyond the only limit given: its colour, not an error.
    check("viridis", Colormap::Viridis, {0, 0}, {.vmin = 0.0}, {0, 0});
    check("viridis", Colormap::Viridis, {3, 4}, {.vmin = 5.0}, {0, 0});
    check("viridis", Colormap::Viridis, {3, 4}, {.vmax = 3.0}, {255, 255});
    check("viridis", Colormap::Viridis, {3, 4}, {.vmax = 1.0}, {255, 255});
}

TEST_CASE("balance: zero has the middle colour") {
    // Limits -8 to 8: -4 is at 1/4, 4 at 3/4.
    check("balance", Colormap::Balance, {-4, 0, 4, 8}, {},
          {64, 128, 192, 255});
    check("balance", Colormap::Balance, {-8, 0, 4}, {}, {0, 128, 192});
    check("balance", Colormap::Balance, {0, 0}, {}, {128, 128});
    check("balance", Colormap::Balance, {-1, 0, 1}, {.vmax = 2.0},
          {64, 128, 192});
    check("balance", Colormap::Balance, {-1, 0, 1}, {.vmin = -2.0},
          {64, 128, 192});
    // Both given: used as they are, here -1 to 3 with 1 in the middle.
    check("balance", Colormap::Balance, {0, 1},
          {.vmin = -1.0, .vmax = 3.0}, {64, 128});
}

TEST_CASE("romaO: one turn, and values outside it wrap") {
    check("romaO", Colormap::RomaO,
          {-kPi, -kPi / 2, 0, kPi / 2, kPi}, {}, {0, 64, 128, 192, 0});
    // 0.2 pi is 1.2 pi above -pi: 0.6 of a turn, entry floor(153.6). The
    // others are one turn away.
    check("romaO", Colormap::RomaO, {0.2 * kPi, 2.2 * kPi, -1.8 * kPi}, {},
          {153, 153, 153});
    // Phase in waves, 0 to 1.
    check("romaO", Colormap::RomaO, {0.25, 1.25, -0.75, 7.5},
          {.vmin = 0.0, .vmax = 1.0}, {64, 64, 64, 128});
    check("romaO", Colormap::RomaO, {0, kPi}, {.vmin = 0.0}, {0, 128});
    check("romaO", Colormap::RomaO, {kPi}, {.vmax = 2 * kPi}, {128});
}

TEST_CASE("twilight: as romaO, one turn that closes") {
    check("twilight", Colormap::Twilight,
          {-kPi, -kPi / 2, 0, kPi / 2, kPi}, {}, {0, 64, 128, 192, 0});
    check("twilight", Colormap::Twilight,
          {0.2 * kPi, 2.2 * kPi, -1.8 * kPi, kNan}, {}, {153, 153, 153, -1});
    check("twilight", Colormap::Twilight, {0.25, 1.25, -0.75, 7.5},
          {.vmin = 0.0, .vmax = 1.0}, {64, 64, 64, 128});
    const auto t = published("twilight");
    CHECK((sample(Colormap::Twilight, 1.25) == t[64]));
    CHECK((sample(Colormap::Twilight, 1.0) == t[0]));
    // First published colour: 0.8858, 0.8500, 0.8880 of 255.
    CHECK((sample(Colormap::Twilight, 0.0) == Color{226, 217, 226}));
    // The step from the last colour to the first is like any other, and the
    // middle is far darker than the ends.
    for (const Colormap m : {Colormap::Twilight, Colormap::RomaO}) {
        const Color a = sample(m, 0.999), b = sample(m, 0.0);
        CHECK(std::abs(a.r - b.r) <= 3);
        CHECK(std::abs(a.g - b.g) <= 3);
        CHECK(std::abs(a.b - b.b) <= 3);
    }
    CHECK(sample(Colormap::Twilight, 0.5).g < 40);
    // Existing maps keep their numbers.
    CHECK(static_cast<int>(Colormap::RomaO) == 3);
    CHECK(static_cast<int>(Colormap::Twilight) == 4);
}

TEST_CASE("log") {
    // 1 to 10^4: a decade is a quarter of the map. Values are moved off the
    // edges between entries, where the last digit of log10 would decide.
    check("viridis", Colormap::Viridis, {1, 10.1, 101, 1010, 1e4},
          {.scaling = Scaling::Log}, {0, 64, 128, 192, 255});
    // Zero and below: lowest colour, not counted for the limits.
    check("viridis", Colormap::Viridis, {-5, 0, 1, 10.1, 100},
          {.scaling = Scaling::Log}, {0, 0, 0, 128, 255});
    check("viridis", Colormap::Viridis, {0, -1}, {.scaling = Scaling::Log},
          {0, 0});
    check("viridis", Colormap::Viridis, {0, 7, 7},
          {.scaling = Scaling::Log}, {0, 128, 128});
    check("viridis", Colormap::Viridis, {0.1, 10.1, 1e3},
          {.vmin = 1.0, .vmax = 100.0, .scaling = Scaling::Log},
          {0, 128, 255});
}

TEST_CASE("power") {
    // Square root: 0.0626 to 0.2502, 0.2502 to 0.5002.
    check("viridis", Colormap::Viridis, {0, 0.0626, 0.2502, 1},
          {.scaling = Scaling::Power}, {0, 64, 128, 255});
    // Square: 0.5001 to 0.2501.
    check("viridis", Colormap::Viridis, {0, 0.5001, 1},
          {.scaling = Scaling::Power, .gamma = 2.0}, {0, 64, 255});
    // Balance: the root of the distance from zero, on both sides:
    // 0.2502 to 0.5002, so 0.5 +- 0.2501.
    check("balance", Colormap::Balance, {-1, -0.2498, 0, 0.2502, 1},
          {.scaling = Scaling::Power}, {0, 64, 128, 192, 255});
    // Ignored unless the scaling is Power.
    check("viridis", Colormap::Viridis, {0, 1, 2}, {.gamma = -1.0},
          {0, 128, 255});
}

TEST_CASE("extreme limits do not overflow") {
    check("viridis", Colormap::Viridis, {-kMax, 0, kMax}, {},
          {0, 128, 255});
    check("balance", Colormap::Balance, {-kMax, 0, kMax}, {},
          {0, 128, 255});
    check("romaO", Colormap::RomaO, {0},
          {.vmin = -kMax, .vmax = kMax}, {128});
    // Two neighbouring doubles.
    check("viridis", Colormap::Viridis,
          {1.0, std::nextafter(1.0, 2.0)}, {}, {0, 255});
}

TEST_CASE("scales that cannot be used") {
    for (const Colormap m : {Colormap::Viridis, Colormap::Balance,
                             Colormap::RomaO, Colormap::Twilight}) {
        check_invalid(m, {.vmin = 2.0, .vmax = 1.0});
        check_invalid(m, {.vmin = 1.0, .vmax = 1.0});
        check_invalid(m, {.vmin = kNan});
        check_invalid(m, {.vmax = kInf});
        check_invalid(m, {.vmin = 0.0, .vmax = 1.0,
                          .scaling = Scaling::Log});
        check_invalid(m, {.vmin = -1.0, .scaling = Scaling::Log});
        for (const double g : {0.0, -1.0, kNan, kInf}) {
            check_invalid(m, {.scaling = Scaling::Power, .gamma = g});
        }
    }
    check_invalid(Colormap::Viridis, {.vmax = 0.0,
                                      .scaling = Scaling::Log});
    // The automatic limits of these two reach below zero.
    check_invalid(Colormap::Balance, {.scaling = Scaling::Log});
    check_invalid(Colormap::RomaO, {.scaling = Scaling::Log});
    // The other limit would be +1, on the wrong side.
    check_invalid(Colormap::Balance, {.vmax = -1.0});
}
