#pragma once
/// @file
/// Open a file in the system's viewer. Not installed.

#include <cplotplot/expected.hpp>

#include <filesystem>

namespace cplotplot::detail {

/// Open a file with the program the system has for it, without waiting.
/// @param path The file.
/// @return Success once the program was asked to start, else `io.failed`.
[[nodiscard]] Expected<void> open_in_viewer(const std::filesystem::path& path);

}  // namespace cplotplot::detail
