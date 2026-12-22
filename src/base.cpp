#include <cplotplot/assert.hpp>
#include <cplotplot/version.hpp>

#include <cstdio>
#include <cstdlib>

namespace cplotplot {

std::string_view version() noexcept { return CPLOTPLOT_VERSION; }

namespace detail {

void assert_fail(const char* expr, const char* message, const char* file,
                 int line) noexcept {
    std::fprintf(stderr, "%s:%d: CPlotPlot assertion failed: %s: %s\n", file,
                 line, expr, message);
    std::fflush(stderr);
    std::abort();
}

}  // namespace detail

}  // namespace cplotplot
