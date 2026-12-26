# CPlotPlot

A plotting library for C++20. It writes figures to SVG, PDF and PNG files,
with no Python, GPU or window system.

**Status:** early. Line and scatter plots, bar charts, histograms, polar
plots, 3D surfaces, images with colour bars, also with uneven or slanted
cells, linear and log axes, panels of
different sizes, legends and two themes work and write SVG, PDF and PNG.
See [the roadmap](docs/ROADMAP.md) for what comes next.

| Light | Dark |
|---|---|
| ![](docs/figures/lines_light.png) | ![](docs/figures/lines_dark.png) |
| ![](docs/figures/spots_light.png) | ![](docs/figures/spots_dark.png) |
| ![](docs/figures/bars_light.png) | ![](docs/figures/bars_dark.png) |
| ![](docs/figures/polar_light.png) | ![](docs/figures/polar_dark.png) |
| ![](docs/figures/surface_light.png) | ![](docs/figures/surface_dark.png) |
| ![](docs/figures/annotated_light.png) | ![](docs/figures/annotated_dark.png) |
| ![](docs/figures/beam_profile_turbo_light.png) | ![](docs/figures/beam_profile_turbo_dark.png) |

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

An image with a colour bar, and a cross-section above it that lines up
with it. The values are given row by row:

```cpp
Figure fig({.width_mm = 120, .height_mm = 130});
fig.gridspec(2, 1, {.height_ratios = {1, 4}});

Axes& image = fig.subplot({.row = 1});
image.imshow(values, rows, columns, {.extent = Extent{-5, 5, -5, 5},
                                     .origin = Origin::Lower});
image.colorbar({.label = "Irradiance (W/mm²)"});

Axes& top = fig.subplot({.row = 0}, {.share_x = &image});
top.plot(x, middle_row);
```

Bars, a histogram and a polar plot. Angles are in radians:

```cpp
Figure fig({.width_mm = 200, .height_mm = 70});
Axes& bars = fig.subplot(1, 3, 0);
bars.bar({"A", "B", "C"}, before, {.label = "Before"});
bars.bar({"A", "B", "C"}, after, {.label = "After"});  // side by side

Axes& counts = fig.subplot(1, 3, 1);
counts.hist(values);
counts.axvline(limit, {.dash = Dash::dashed(), .text = "Limit"});

PolarAxes& polar = fig.polar(1, 3, 2);
polar.plot(theta, r);  // or polar.pcolormesh(theta, r, values)
```

A title for the whole figure, a note below it, and shaded bands. An infinite
end is open: the band reaches the edge of the panel and leaves the limits
alone:

```cpp
ax.axvspan(2, 4, {.label = "Window"});
ax.axhspan(0.8, INFINITY, {.label = "Too high", .color = rgb(0xB83A44)});
ax.plot(x, y, {.marker = Marker::Circle, .hollow = true});
fig.suptitle("Two runs");
fig.note("Long notes are broken into lines; the page grows for them.");
```

An image with columns and rows of different sizes, also on log axes, and one
on a slanted or curved grid. x and y are the centres, or the edges if there
is one more of each:

```cpp
ax.pcolormesh(frequencies, times, values);
ax.set_xscale(Scale::Log);

other.pcolormesh(xs, ys, values, rows, columns);  // a point per value
other.set_aspect(Aspect::Equal);
```

Such images are stored as pixels, which show no gaps between the cells and
keep files small. Edges on a common raster are exact; others are placed with
pixels of 0.04 mm (1/4096 of a side longer than 164 mm).

`.stacked = true` puts bars on the ones before, `barh()` draws them from left
to right, and `histogram()` returns the counts without a figure.

A surface, seen from 40° above. The values are given row by row, with x
along the columns; NaN leaves a hole:

```cpp
Axes3D& ax = fig.axes3d(1, 1, 0);
ax.plot_surface(x, y, heights, {.cmap = Colormap::Turbo});
ax.view_init({.elevation_deg = 40, .azimuth_deg = -60});
ax.set_zlabel("Height (µm)");
ax.colorbar({.label = "Height (µm)"});
```

Colour maps are `Viridis`, `Turbo`, `Inferno`, `Balance` for signed data,
and the cyclic `RomaO` and `Twilight` for phase.

`.color_values` colours the surface by other values than its height, such
as phase on irradiance. Surfaces that cut through each other can be drawn
in the wrong order near the cut.

At most 120 cells are drawn in each direction; larger data are thinned.
`.max_cells = kAllCells` draws every cell. For 512 x 512 values the SVG then
grows from about 1.4 to 34 MB and the PDF from 0.2 to 6 MB; a PNG stays
small but takes seconds to draw.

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
