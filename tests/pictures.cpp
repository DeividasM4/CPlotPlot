/// @file
/// Draws the pictures people look at while the library is developed.
/// Usage: cplotplot_pictures [FOLDER]   (default: the current folder)

#include <cplotplot/image.hpp>
#include <cplotplot/svg.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace cplotplot;

namespace {

bool write(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream f(path, std::ios::binary);
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

/// Everything the display list can do, on one page.
Sheet test_card() {
    const Color ink{0x22, 0x26, 0x2B}, grey{0x8A, 0x90, 0x99};
    const std::vector<Color> cycle{{0x4C, 0x72, 0xB0}, {0xC9, 0x6A, 0x28},
                                   {0x2F, 0x9E, 0x8F}, {0x7C, 0x63, 0xB8},
                                   {0xB8, 0x3A, 0x44}, {0xC2, 0x63, 0xAC}};
    Sheet s{150, 90, {}};
    auto text = [&](Point at, std::string t, double pt = 8) {
        TextItem i;
        i.at = at;
        i.size_mm = pt / kPointsPerMm;
        i.text = std::move(t);
        i.color = ink;
        return i;
    };
    auto area = [](PathItem p, Color c) {
        p.stroke.reset();
        p.fill = c;
        return p;
    };
    auto rect = [](Rect r) {
        return polyline(std::vector<Point>{{r.x, r.y},
                                           {r.x + r.width, r.y},
                                           {r.x + r.width, r.y + r.height},
                                           {r.x, r.y + r.height}},
                        true, Stroke{}, "");
    };
    s.items.emplace_back(area(rect({0, 0, 150, 90}), {255, 255, 255}));
    TextItem title = text({6, 82}, "Display list test card", 12);
    title.weight = FontWeight::Bold;
    s.items.emplace_back(title);

    // Colours: lines with dashes; opacity: discs on top of each other.
    const std::vector<std::vector<double>> dash{
        {}, {5, 2}, {1, 1.65}, {6, 2, 1, 2}, {}, {}};
    for (std::size_t i = 0; i < cycle.size(); ++i) {
        const double y = 74 - 4.5 * static_cast<double>(i);
        Stroke st{.width_mm = 1.5 / kPointsPerMm, .color = cycle[i]};
        for (const double d : dash[i]) st.dash_mm.push_back(d * st.width_mm);
        if (i == 4) st.width_mm *= 3;
        if (i == 5) {
            st.width_mm *= 3;
            st.cap = LineCap::Round;
        }
        s.items.emplace_back(
            polyline(std::vector<Point>{{8, y}, {40, y}}, false, st, ""));
    }
    for (std::size_t i = 0; i < 3; ++i) {
        Color c = cycle[i];
        c.a = 128;
        s.items.emplace_back(circle({54 + 6 * static_cast<double>(i), 66}, 6,
                                    std::nullopt, c, ""));
    }
    s.items.emplace_back(text({48, 54}, "50 % opacity"));

    // Clipping: curves and markers cut at a frame.
    const Rect frame{84, 50, 58, 26};
    for (std::size_t i = 0; i < 3; ++i) {
        PathItem c;
        const double k = 6 * static_cast<double>(i);
        c.start = {80, 45 + k};
        c.curve_to({100, 100 - k}, {120, 20 + k}, {146, 80 - k});
        c.stroke = Stroke{.width_mm = 1.5 / kPointsPerMm, .color = cycle[i]};
        c.clip = frame;
        s.items.emplace_back(c);
    }
    PathItem border = rect(frame);
    border.stroke = Stroke{.width_mm = 0.8 / kPointsPerMm, .color = grey,
                           .join = LineJoin::Miter};
    border.snap = true;
    s.items.emplace_back(border);
    s.items.emplace_back(text({84, 45.5}, "clipped to the frame"));

    // Markers.
    const std::vector<PathItem> shapes{
        area(circle({0, 0}, 0.8, std::nullopt, Color{}, ""), cycle[0]),
        area(rect({-0.7, -0.7, 1.4, 1.4}), cycle[1]),
        area(polyline(std::vector<Point>{{-0.8, -0.7}, {0.8, -0.7}, {0, 0.8}},
                      true, Stroke{}, ""), cycle[2])};
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        MarkerItem m;
        m.shape = shapes[i];
        for (int k = 0; k < 12; ++k) {
            m.at.push_back({10 + 3.0 * k,
                            38 - 5 * static_cast<double>(i) + 0.08 * k});
        }
        s.items.emplace_back(m);
    }

    // Text at any angle, small and large.
    for (int k = 0; k < 12; ++k) {
        TextItem t = text({72, 22}, "      " + std::to_string(30 * k) + "°");
        t.angle_deg = 30.0 * k;
        t.v_align = VAlign::Middle;
        s.items.emplace_back(t);
    }
    s.items.emplace_back(text({98, 36}, "7 pt: Größe (µm), λ = 588 nm", 7));
    s.items.emplace_back(text({98, 30}, "9 pt: 10⁻³ I₀ αβγ −0.25", 9));
    TextItem big = text({98, 18}, "83.5 µm", 20);
    big.weight = FontWeight::Bold;
    s.items.emplace_back(big);
    TextItem pale = text({98, 10}, "30 % opacity", 14);
    pale.color.a = 77;
    s.items.emplace_back(pale);
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : ".";
    const Sheet card = test_card();
    const auto svg = write_svg(card);
    const auto image = render_image(card, 200);
    if (!svg || !image) {
        std::fprintf(stderr, "%s\n", (!svg ? svg.error() : image.error())
                                         .message.c_str());
        return 1;
    }
    const auto png = write_png(*image, 200);
    if (!png || !write(out / "test_card.svg", *svg) ||
        !write(out / "test_card.png", *png)) {
        std::fprintf(stderr, "cannot write to %s\n", out.string().c_str());
        return 1;
    }
    return 0;
}
