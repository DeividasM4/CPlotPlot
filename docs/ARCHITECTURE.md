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
| `src/layout.*`, `src/ticks.*`, `src/curve.*` | Layout: margins, legends, tick values and labels, leaving out points that cannot be seen (private) |
| `sheet.hpp` | The display list: paths, one-line texts and repeated markers, with colour, opacity, dashes and clipping |
| `font.hpp` | TrueType metrics reader, the built-in DejaVu Sans, UTF-8 checks |
| `svg.hpp`, `pdf.hpp` | The two vector writers |
| `image.hpp`, `src/raster.cpp`, `src/png.cpp` | The CPU renderer, the image in memory and the PNG writer |
| `src/glyph_outline.*` | Glyph shapes from the font, for SVG and PNG (private) |
| `src/font_subset.*` | Cuts the font down to the glyphs a PDF uses (private, added later) |
| `color.hpp`, `colormap.hpp` | Colour maps and scaling values to colours; written for CPlotPlot, not copied |
| `expected.hpp`, `error.hpp`, `assert.hpp` | Error handling |

Still missing:

| Missing | Needed in |
|---|---|
| Colour, clipping, markers and bold text in PDF; until then `write_pdf` refuses such a sheet | milestone 2 |
| Images in the display list | milestone 2 |
| PDF compression | milestone 2 |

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
- Panels form one grid of equal cells per figure. Spans and size ratios come
  in milestone 2.
- Text is one line. A title or label longer than its panel is not wrapped.

## Use from Akymon
Akymon keeps ImPlot in its windows. After Akymon 1.0 its graph export can
build a CPlotPlot figure instead of starting Python. Optics plots live in
the add-on `cplotplot_optics` or in Akymon, never in the core.
