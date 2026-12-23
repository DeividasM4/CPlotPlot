#include "wrap.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace cplotplot::detail {

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    const std::size_t end = text.find_last_not_of(" \t\r\n");
    if (end == std::string::npos) return out;
    std::string line;
    for (std::size_t i = 0; i <= end; ++i) {
        if (text[i] == '\n') {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            out.push_back(std::move(line));
            line.clear();
        } else {
            line.push_back(text[i]);
        }
    }
    out.push_back(std::move(line));
    return out;
}

std::vector<std::string> wrap_lines(const std::vector<std::string>& lines,
                                    double size_mm, FontWeight weight,
                                    double width) {
    // The width of a text is the sum of its characters' widths.
    auto measure = [&](const std::string& s) {
        return text_width_mm(s, size_mm, weight).value_or(0.0);
    };
    const double space = measure(" ");
    // Lines that fill the width exactly must not break by rounding.
    const double room = width * (1.0 + 1e-9);
    std::vector<std::string> out;
    for (const std::string& all : lines) {
        std::string line;
        double used = 0.0;
        bool fresh = true;  // no word in the line yet
        auto flush = [&] {
            out.push_back(std::move(line));
            line.clear();
            used = 0.0;
            fresh = true;
        };
        for (std::size_t at = 0; at <= all.size();) {
            const std::size_t stop = std::min(all.find(' ', at), all.size());
            const std::string word = all.substr(at, stop - at);
            at = stop + 1;
            const double w = measure(word);
            if (!fresh && used + space + w > room) flush();
            if (!fresh) {
                line += ' ';
                used += space;
            }
            fresh = false;
            if (used + w <= room) {
                line += word;
                used += w;
                continue;
            }
            // Longer than a line: as many characters as fit into each.
            for (std::size_t i = 0; i < word.size();) {
                std::size_t next = i + 1;
                while (next < word.size() &&
                       (static_cast<unsigned char>(word[next]) & 0xC0u) ==
                           0x80u) {
                    ++next;
                }
                const std::string c = word.substr(i, next - i);
                const double cw = measure(c);
                if (used > 0.0 && used + cw > room) flush();
                fresh = false;
                line += c;
                used += cw;
                i = next;
            }
        }
        flush();
    }
    return out;
}

}  // namespace cplotplot::detail
