# Architecture

## Layers

    your program
        |
    Figure, Axes, Theme        what to draw (public API)
        |
    layout                     sizes, ticks, text positions, transforms
        |
    display list (Sheet)       lines, areas, markers, images, text in mm
        |
    SVG   PDF   PNG / RGBA     each only draws the list

Rules:
- A layer knows only the one below it.
- Renderers know nothing about plots. A new plot type never changes one.
- Every renderer gets the same display list, so the same figure has the
  same layout in every format.
- Layout needs text widths only, which come from the font reader. It never
  asks a renderer.

## What exists

The display list, the font reader, the SVG and PDF writers and the error
types were copied from Akymon on 2026-12-22 and are independent from then on
(DECISIONS, D-3).

| Files | What |
|---|---|
| `figure.hpp`, `style.hpp` | The plotting API and the themes; `cplotplot.hpp` includes everything |
| `histogram.hpp` | Counting values in bins, also without a figure |
| `src/layout.*`, `src/ticks.*`, `src/curve.*` | Layout: margins, tick values and labels, leaving out points that cannot be seen (private) |
| `src/bars.*`, `src/polar.*` | Where bars stand; the layout of round panels (private) |
| `src/space.*`, `src/surface.*` | The layout of 3D panels; the view, cutting and drawing order of surfaces (private) |
| `src/colorbar.*`, `src/limits.hpp` | Colour bars and automatic limits, shared by flat and 3D panels (private) |
| `src/mesh.*` | Images with uneven or slanted cells: edges, and the pixels they are stored as (private) |
| `src/wrap.*` | Breaking titles and notes into lines (private) |
| `src/drawing.hpp` | What all layouts share: text sizes, markers, legends (private) |
| `sheet.hpp` | The display list: paths, images, one-line texts and repeated markers, with colour, opacity, dashes and clipping |
| `font.hpp` | TrueType metrics reader, the built-in DejaVu Sans, UTF-8 checks |
| `svg.hpp`, `pdf.hpp` | The two vector writers |
| `image.hpp`, `src/raster.cpp`, `src/png.cpp` | The CPU renderer, the image in memory and the PNG writer |
| `pixels.hpp`, `src/stored_image.*` | RGBA pixels, and the smallest form in which an image goes into a file (the second is private) |
| `src/glyph_outline.*` | Glyph shapes from the font, for SVG and PNG (private) |
| `src/font_subset.*` | Cuts the font down to the glyphs a PDF uses (private, added later) |
| `color.hpp`, `colormap.hpp` | Colour maps and scaling values to colours; written for CPlotPlot, not copied |
| `src/color_mapper.hpp` | Limits and positions in a colour map, shared by images and colour bars (private) |
| `expected.hpp`, `error.hpp`, `assert.hpp` | Error handling |

## Public API
- matplotlib's names (`plot`, `imshow`, `set_xlabel`), options as structs
  with designated initialisers: `ax.plot(x, y, {.label = "S"})`.
- Data comes in as `std::span<const double>` and is copied into the figure,
  so a figure never points at memory that may be gone.
- `Figure` owns its `Axes`; references to them stay valid as long as the
  figure lives.
- Failures that depend on the input come from `save()` and `render()` as
  `Expected`. Adding data does not fail; a bad value is reported on save.
- A point that is not finite breaks a line and is skipped in a scatter.
- Units in names: `_mm`, `_pt`.
- All bars of a panel have the same names or positions. Each `bar()` call
  goes beside the last one, or on it with `.stacked`.
- A value on the edge of two bins belongs to the upper one, on the last
  edge to the last bin.
- Renderers clip to rectangles only; the layout cuts polar curves at the
  circle itself.
- Surfaces are drawn cell by cell from back to front, so renderers need no
  depth. One surface with a single height per point is ordered by position
  on the floor, on a rectangular grid by row and column, which is exact.
  Several surfaces, or one that folds over, are ordered by distance, which
  can be wrong where they cross or nearly touch.
- A surface with more than 120 cells in a direction is thinned to every
  k-th row or column; limits and colours still cover all values.
- Panels form one grid per figure, with spans and size ratios. A panel that
  shares an axis with an equal-scaled one gets its exact width or height;
  the figure keeps its size, and what is left over becomes margin.
- An image keeps its own pixels in every format; only the part inside the
  limits is stored. Few large pixels are repeated so that viewers which
  smooth images still show sharp edges.
- Uneven and slanted cells become one image, too. Edges on a common raster
  of at most 2048 steps are exact. Else a pixel is 0.04 mm wide, or 1/4096
  of a side longer than 164 mm; one on an edge mixes the colours by area. A
  pixel of a slanted grid takes the cell at its middle, so slanted cells
  smaller than a pixel can be missed.
- Drawing order in a flat panel: images, bands, grid, bars, then lines,
  points and reference lines in the order of the calls, frame, legend.
- Text is one line. A title or label longer than its panel is not wrapped.
  Only the title and the note of the whole figure are.
- The page is as high as asked for, plus the note.

## Use from Akymon
Akymon keeps ImPlot in its windows. After Akymon 1.0 its graph export can
build a CPlotPlot figure instead of starting Python. Optics plots live in
the add-on `cplotplot_optics` or in Akymon, never in the core.
