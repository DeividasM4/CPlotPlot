#pragma once
/// @file
/// The library version (from CMake's project version).

#include <string_view>

namespace cplotplot {

/// Version as "major.minor.patch".
/// @return The version text.
[[nodiscard]] std::string_view version() noexcept;

}  // namespace cplotplot
