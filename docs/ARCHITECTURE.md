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

Copied from Akymon on 2026-12-22 with their tests; the two copies are
independent from then on (DECISIONS, D-3).

| Files | What |
|---|---|
| `sheet.hpp` | The display list: paths of lines and cubic curves, one-line texts, arcs and circles |
| `font.hpp` | TrueType metrics reader, the built-in DejaVu Sans, UTF-8 checks |
| `svg.hpp`, `pdf.hpp` | The two writers |
| `src/font_subset.*` | Cuts the font down to the glyphs a PDF uses (private, added later) |
| `color.hpp`, `colormap.hpp` | Colour maps and scaling values to colours; written for CPlotPlot, not copied |
| `expected.hpp`, `error.hpp`, `assert.hpp` | Error handling |

They were written for technical drawings. Plots need more:

| Missing | Needed in |
|---|---|
| Colour and opacity (everything is black) | milestone 1 |
| Free dash patterns (only the ISO types exist) | milestone 1 |
| Clipping to the axes | milestone 1 |
| Repeated markers without repeating the shape | milestone 1 |
| Text at any angle (only 0 and 90 degrees) | milestone 1 |
| Glyph outlines from the font (widths only), for PNG | milestone 1 |
| SVG that looks right without DejaVu installed (the font is only named) | milestone 1 |
| Bold or another typeface (one font only) | milestone 1, if the style needs it |
| Images | milestone 2 |
| PDF compression | milestone 2 |

`Sheet` keeps its name until milestone 1, which reworks it and may rename
it.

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

## Use from Akymon
Akymon keeps ImPlot in its windows. After Akymon 1.0 its graph export can
build a CPlotPlot figure instead of starting Python. Optics plots live in
the add-on `cplotplot_optics` or in Akymon, never in the core.
