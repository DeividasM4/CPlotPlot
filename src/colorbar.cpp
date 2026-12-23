#include "colorbar.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

namespace cplotplot::detail {

namespace {

/// Distance from the frame to the right edge of the bar's numbers.
double number_edge(const Bar& b, const Theme& theme) {
    double edge = theme.colorbar_gap_pt + theme.colorbar_width_pt;
    if (!b.ticks.at.empty()) {
        edge += theme.tick_length_pt + theme.tick_pad_pt;
    }
    return edge * kMmPerPt + b.number_width;
}

}  // namespace

void make_bar_ticks(Bar& b, const ColorbarOptions& s, const Theme& theme,
                    double length) {
    const double low = b.mapper.lower(), high = b.mapper.upper();
    const double em = theme.tick_size_pt * kMmPerPt;
    const bool turn =
        b.map == Colormap::RomaO && !b.scale.vmin && !b.scale.vmax &&
        b.scale.scaling != Scaling::Log;
    if (s.ticks) {
        const Ticks all = ticks_at(*s.ticks);
        b.ticks = {};
        if (s.tick_labels.empty()) b.ticks.note = all.note;
        const double slack = 1e-9 * high - 1e-9 * low;
        for (std::size_t i = 0; i < all.at.size(); ++i) {
            if (all.at[i] < low - slack || all.at[i] > high + slack) {
                continue;
            }
            b.ticks.at.push_back(all.at[i]);
            b.ticks.labels.push_back(s.tick_labels.empty()
                                         ? all.labels[i]
                                         : s.tick_labels[i]);
        }
    } else if (turn) {
        // Phase over a full turn.
        constexpr double kPi = std::numbers::pi;
        b.ticks = {{-kPi, -0.5 * kPi, 0.0, 0.5 * kPi, kPi},
                   {"−π", "−π/2", "0", "π/2", "π"}, {}, {}};
    } else {
        // Data that start just above 0 still get the 0: the shift is a
        // thousandth of the bar.
        const double slack = 1e-3 * high - 1e-3 * low;
        const int fit = static_cast<int>(length / (2.0 * em));
        for (int n = std::clamp(fit, 1, kMaxIntervals); n >= 1; --n) {
            b.ticks = b.scale.scaling == Scaling::Log
                          ? log_ticks(low, high, n)
                          : linear_ticks(low - slack, high + slack, n);
            bool tight = false;
            for (std::size_t i = 1; i < b.ticks.at.size(); ++i) {
                tight = tight ||
                        (b.mapper.bar_position(b.ticks.at[i]) -
                         b.mapper.bar_position(b.ticks.at[i - 1])) *
                                length < 1.3 * em;
            }
            if (!tight) break;
        }
    }
    b.number_width = 0.0;
    for (const std::string& t : b.ticks.labels) {
        b.number_width = std::max(b.number_width, width(t, em));
    }
}

Margins bar_margins(const Bar& b, const ColorbarOptions& s,
                    const Theme& theme, double height) {
    const double em = theme.tick_size_pt * kMmPerPt;
    const double label = theme.label_size_pt * kMmPerPt;
    const double half_line = 0.5 * theme.frame_width_pt * kMmPerPt;
    Margins m{0.0, number_edge(b, theme) + half_line, half_line, half_line};
    if (!s.label.empty()) {
        m.right += theme.label_pad_pt * kMmPerPt + capital(label) +
                   kDescent * label;
    }
    if (!b.ticks.note.empty()) {
        m.top = kNoteRise + capital(em);
        m.right = std::max(m.right, theme.colorbar_gap_pt * kMmPerPt +
                                        width(b.ticks.note, em));
    }
    for (const double v : b.ticks.at) {
        const double t = b.mapper.bar_position(v);
        const double over = 0.5 * capital(em);
        m.top = std::max(m.top, over - (1.0 - t) * height);
        m.bottom = std::max(m.bottom, over - t * height);
    }
    return m;
}

void draw_bar(Drawing& drawing, const Rect& panel, const Bar& bar,
              const ColorbarOptions& s) {
    const Theme& theme = drawing.theme_;
    std::vector<Item>& items = drawing.sheet_.items;
    const Rect b{panel.x + panel.width + theme.colorbar_gap_pt * kMmPerPt,
                 panel.y, theme.colorbar_width_pt * kMmPerPt, panel.height};
    ImageItem item;
    item.pixels.width = 1;
    item.pixels.height = 256;
    for (int i = 255; i >= 0; --i) {
        const Color c = with_opacity(sample(bar.map, (i + 0.5) / 256.0),
                                     bar.opacity);
        item.pixels.rgba.insert(item.pixels.rgba.end(),
                                {c.r, c.g, c.b, c.a});
    }
    item.box = b;
    item.tag = "colorbar";
    if (bar.opacity < 1.0) {
        items.emplace_back(filled(rectangle(b), theme.panel, "bar-panel"));
    }
    items.emplace_back(std::move(item));

    const double right = b.x + b.width;
    auto tick = [&](double v, double length_pt, const char* tag) {
        const double y = b.y + bar.mapper.bar_position(v) * b.height;
        drawing.ruler({right, y}, {right + length_pt * kMmPerPt, y},
                      theme.frame_width_pt, theme.frame, tag);
        return y;
    };
    for (const double v : bar.ticks.minor) {
        tick(v, theme.minor_tick_length_pt, "bar-minor");
    }
    for (std::size_t i = 0; i < bar.ticks.at.size(); ++i) {
        const double y = tick(bar.ticks.at[i], theme.tick_length_pt,
                              "bar-tick");
        drawing.text({right + (theme.tick_length_pt + theme.tick_pad_pt) *
                                  kMmPerPt, y},
                     theme.tick_size_pt, bar.ticks.labels[i],
                     theme.tick_text, HAlign::Left, VAlign::Middle,
                     "bar-number");
    }
    drawing.frame_around(b, "bar-frame");
    drawing.text({b.x, b.y + b.height + kNoteRise}, theme.tick_size_pt,
                 bar.ticks.note, theme.tick_text, HAlign::Left,
                 VAlign::Baseline, "bar-note");
    const double label = theme.label_size_pt * kMmPerPt;
    drawing.text({panel.x + panel.width + number_edge(bar, theme) +
                      theme.label_pad_pt * kMmPerPt + capital(label),
                  b.y + 0.5 * b.height},
                 theme.label_size_pt, s.label, theme.text, HAlign::Center,
                 VAlign::Baseline, "bar-label", FontWeight::Regular, 90.0);
}

}  // namespace cplotplot::detail
