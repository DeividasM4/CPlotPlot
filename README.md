# CPlotPlot

A plotting library for C++20. It writes figures to SVG, PDF and PNG files,
with no Python, GPU or window system.

**Status:** early. Line and scatter plots, linear and log axes, panels,
legends and two themes work and write SVG and PNG. PDF for figures, images
and more plot types follow; see [the roadmap](docs/ROADMAP.md).

| Light | Dark |
|---|---|
| ![](docs/figures/lines_light.png) | ![](docs/figures/lines_dark.png) |
| ![](docs/figures/spots_light.png) | ![](docs/figures/spots_dark.png) |

[examples/reference_figures.cpp](examples/reference_figures.cpp) draws
these. A figure in short:

```cpp
#include <cplotplot/cplotplot.hpp>
using namespace cplotplot;

Figure fig({.width_mm = 150, .height_mm = 90, .theme = themes::light()});
Axes& ax = fig.subplot(1, 1, 0);
ax.plot(x, y, {.label = "Tangential", .line_width_pt = 1.5});
ax.set_xlabel("Spatial frequency (cycles/mm)");
ax.legend();

if (auto saved = fig.save("mtf.svg"); !saved) {
    std::puts(saved.error().message.c_str());
}
auto pixels = fig.render({.dpi = 200});  // RGBA, e.g. for a texture
```

Options are given in the order in which the struct declares them.

## Build

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure

To test on Windows, in PowerShell with Visual Studio 2022:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCPLOTPLOT_WERROR=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

To draw the example figures into the folder `out`:

```powershell
mkdir out
.\build\examples\Release\cplotplot_reference_figures.exe out
```

As part of another CMake project:

```cmake
add_subdirectory(cplotplot)
target_link_libraries(my_app PRIVATE CPlotPlot::cplotplot)
```

Texts are UTF-8. With MSVC, compile your own files with `/utf-8`, or labels
such as "µm" are reported as invalid text.

## Documents

| File | Content |
|---|---|
| [SPEC](docs/SPEC.md) | What the library does and what it leaves out |
| [ARCHITECTURE](docs/ARCHITECTURE.md) | How it is built |
| [STYLE_GUIDE](docs/STYLE_GUIDE.md) | Themes and the default look |
| [ROADMAP](docs/ROADMAP.md) | Milestones and when each is done |
| [DECISIONS](docs/DECISIONS.md) | What was decided and what is open |

## Licence

CPlotPlot is under the [MIT licence](LICENSE). The bundled font, the colour
maps and the test framework keep their own licences, listed in
[third_party/README.md](third_party/README.md).
