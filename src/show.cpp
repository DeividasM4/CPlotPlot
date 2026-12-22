#include "show.hpp"

#include <cplotplot/error.hpp>

#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// after windows.h
#include <shellapi.h>
#elif defined(__linux__)
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace cplotplot::detail {

Expected<void> open_in_viewer(const std::filesystem::path& path) {
    const char* problem = "show() works on Windows and Linux only";
#if defined(_WIN32)
    const HINSTANCE r = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr,
                                      nullptr, SW_SHOWNORMAL);
    // Values above 32 mean success.
    if (reinterpret_cast<INT_PTR>(r) > 32) return {};
    problem = "Windows found no program to open the image";
#elif defined(__linux__)
    // xdg-open hands the file to the viewer and ends; no shell is involved.
    std::string program = "xdg-open";
    std::string file = path.string();
    char* const argv[] = {program.data(), file.data(), nullptr};
    pid_t child = 0;
    if (posix_spawnp(&child, program.c_str(), nullptr, nullptr, argv,
                     environ) == 0) {
        // It fails within moments when there is no desktop; some desktops
        // keep it running with the viewer, so do not wait longer.
        for (int i = 0; i < 40; ++i) {
            int status = 0;
            const pid_t ended = waitpid(child, &status, WNOHANG);
            if (ended == child) {
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return {};
                break;
            }
            if (ended < 0 || i == 39) return {};
            usleep(50000);
        }
    }
    problem = "xdg-open could not open the image";
#endif
    const std::u8string name = path.u8string();
    return unexpected(Error{code::kIoFailed,
                            std::string(problem) + "; it is saved as " +
                                std::string(name.begin(), name.end())});
}

}  // namespace cplotplot::detail
