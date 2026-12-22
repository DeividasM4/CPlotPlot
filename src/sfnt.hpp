#pragma once
/// @file
/// Private helpers to read TrueType (sfnt) files, shared by the metrics
/// reader and the subsetter. Not installed.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace cplotplot::detail {

/// Bounds-checked big-endian reader over a byte span. Every read checks
/// offset + size <= size() with overflow-safe arithmetic.
class SfntReader {
public:
    explicit SfntReader(std::span<const std::uint8_t> b) noexcept : b_(b) {}

    [[nodiscard]] std::size_t size() const noexcept { return b_.size(); }

    [[nodiscard]] bool has(std::size_t off, std::size_t n) const noexcept {
        return off <= b_.size() && n <= b_.size() - off;
    }

    [[nodiscard]] std::optional<std::uint16_t> u16(std::size_t off) const {
        if (!has(off, 2)) return std::nullopt;
        return static_cast<std::uint16_t>((b_[off] << 8) | b_[off + 1]);
    }

    [[nodiscard]] std::optional<std::int16_t> i16(std::size_t off) const {
        const auto v = u16(off);
        if (!v) return std::nullopt;
        return static_cast<std::int16_t>(*v);
    }

    [[nodiscard]] std::optional<std::uint32_t> u32(std::size_t off) const {
        if (!has(off, 4)) return std::nullopt;
        return (std::uint32_t{b_[off]} << 24) |
               (std::uint32_t{b_[off + 1]} << 16) |
               (std::uint32_t{b_[off + 2]} << 8) | std::uint32_t{b_[off + 3]};
    }

    [[nodiscard]] std::uint8_t byte(std::size_t off) const noexcept {
        return b_[off];  // callers check has() first
    }

private:
    std::span<const std::uint8_t> b_;
};

/// A table's position in the file.
struct SfntTable {
    std::size_t offset{0};
    std::size_t length{0};
};

/// A table tag as the number stored in the file.
[[nodiscard]] constexpr std::uint32_t tag(const char (&t)[5]) noexcept {
    return (std::uint32_t{static_cast<unsigned char>(t[0])} << 24) |
           (std::uint32_t{static_cast<unsigned char>(t[1])} << 16) |
           (std::uint32_t{static_cast<unsigned char>(t[2])} << 8) |
           std::uint32_t{static_cast<unsigned char>(t[3])};
}

}  // namespace cplotplot::detail
