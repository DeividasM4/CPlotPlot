#include "stored_image.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace cplotplot::detail {

std::optional<Palette> make_palette(const Image& image) {
    Palette p;
    p.index.reserve(image.rgba.size() / 4);
    std::unordered_map<std::uint32_t, std::uint8_t> known;
    std::uint32_t last = 0;
    std::uint8_t last_index = 0;
    for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
        const std::uint8_t* c = image.rgba.data() + i;
        const std::uint32_t key = std::uint32_t{c[0]} << 24 |
                                  std::uint32_t{c[1]} << 16 |
                                  std::uint32_t{c[2]} << 8 | c[3];
        if (i == 0 || key != last) {
            const auto it = known.find(key);
            if (it != known.end()) {
                last_index = it->second;
            } else {
                if (p.colors.size() == 256) return std::nullopt;
                last_index = static_cast<std::uint8_t>(p.colors.size());
                known.emplace(key, last_index);
                p.colors.push_back({c[0], c[1], c[2], c[3]});
            }
            last = key;
        }
        p.index.push_back(static_cast<char>(last_index));
    }
    return p;
}

bool see_through(const Image& image) noexcept {
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        if (image.rgba[i] != 255) return true;
    }
    return false;
}

Repeat sharp_repeat(const ImageItem& item) noexcept {
    auto times = [](double length_mm, int pixels) {
        // One pixel along the side has no neighbour to blur with.
        if (pixels <= 1) return 1;
        const double wanted = std::ceil(length_mm / pixels / kMaxBlurMm);
        const int most = std::max(kMaxRepeatedSide / pixels, 1);
        return wanted < most ? std::max(static_cast<int>(wanted), 1) : most;
    };
    return {times(item.box.width, item.pixels.width),
            times(item.box.height, item.pixels.height)};
}

Image repeated(const Image& image, Repeat by) {
    Image out;
    out.width = image.width * by.x;
    out.height = image.height * by.y;
    const std::size_t row = 4 * static_cast<std::size_t>(image.width);
    out.rgba.reserve(image.rgba.size() * static_cast<std::size_t>(by.x) *
                     static_cast<std::size_t>(by.y));
    std::vector<std::uint8_t> wide;
    for (std::size_t at = 0; at < image.rgba.size(); at += row) {
        wide.clear();
        for (std::size_t i = at; i < at + row; i += 4) {
            for (int k = 0; k < by.x; ++k) {
                for (std::size_t c = 0; c < 4; ++c) {
                    wide.push_back(image.rgba[i + c]);
                }
            }
        }
        for (int k = 0; k < by.y; ++k) {
            out.rgba.insert(out.rgba.end(), wide.begin(), wide.end());
        }
    }
    return out;
}

}  // namespace cplotplot::detail
