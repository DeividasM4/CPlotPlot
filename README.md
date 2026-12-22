# CPlotPlot

A plotting library for C++20. It writes figures to SVG, PDF and PNG files,
with no Python, GPU or window system.

**Status:** early. The repository holds the SVG and PDF writers, the font
reader and the plan. There is no plotting API yet; see
[the roadmap](docs/ROADMAP.md).

The API it is heading for:

```cpp
using namespace cplotplot;

Figure fig({.width_mm = 160, .height_mm = 100, .theme = themes::light()});
Axes& ax = fig.subplot(1, 1, 0);
ax.plot(x, y, {.label = "Tangential", .line_width_pt = 1.5});
ax.set_xlabel("Spatial frequency [cycles/mm]");
ax.legend();
auto saved = fig.save("mtf.pdf");
```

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

As part of another CMake project:

```cmake
add_subdirectory(cplotplot)
target_link_libraries(my_app PRIVATE CPlotPlot::cplotplot)
```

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
