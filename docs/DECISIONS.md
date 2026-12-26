# Decisions

## Made

| ID | Date | Decision | Why |
|---|---|---|---|
| D-1 | 2026-12-22 | Files and in-memory images only; no GPU backend and no interactive plots | Covers the need; ImPlot already does interaction |
| D-2 | 2026-12-22 | A repository of its own, C++20, no Python | Usable outside Akymon |
| D-3 | 2026-12-22 | Akymon's SVG and PDF writers are copied once, not linked | The library must not depend on Akymon while Akymon depends on it |
| D-4 | 2026-12-22 | matplotlib-like names with option structs | Familiar, and checked by the compiler |
| D-5 | 2026-12-22 | Themes from the first milestone, with a default better than matplotlib's | The bare look was a reason to start the library |
| D-6 | 2026-12-22 | `show()` opens a temporary file in the system viewer; apps use the in-memory image | No window code in the library |
| D-7 | 2026-12-22 | CI runs on Linux only; the owner tests Windows locally | As in Akymon |
| D-8 | 2026-12-22 | The repository is public | Owner's choice |
| D-9 | 2026-12-22 | The default look is ImPlot's, with a light version for papers and documents; `docs/style/` is the target. Final details are approved in milestone 1 | The owner likes the look of Akymon's windows |
| D-10 | 2026-12-22 | PDFs embed only the glyphs they use, with hinting kept | About 98 % smaller; without hinting small text could look softer in some viewers |
| D-11 | 2026-12-22 | The library is under the MIT licence and uses nothing under a copyleft licence (GPL, LGPL and similar); permissive ones such as Apache 2.0 are fine | Owner's choice |
| D-12 | 2026-12-22 | The font in each PDF carries its full licence text, about 5 kB. Confirmed by the owner on 2026-12-22 | The font's licence asks for its notice in every copy |
| D-13 | 2026-12-22 | Colour maps beside `viridis` and `turbo`: `balance` for signed data, `romaO` for phase | `balance` shows both signs equally strongly; `romaO` keeps phases apart best for normal and red-green colour-blind vision |
| D-14 | 2026-12-22 | Panels in a grid, shared axes, equal aspect and the legend below the figure belong to milestone 1 in a simple form | The spot diagram needs them |
| D-15 | 2026-12-22 | Our own PNG renderer | Fits the display list; whole-number arithmetic after rounding to 1/256 pixel gives the same bytes from every compiler |
| D-16 | 2026-12-22 | miniz 3.1.2 (MIT) for compression, under other names inside the library | Small PNG files now, PDF later; no clash with a program's own miniz |
| D-17 | 2026-12-22 | SVG text is drawn as outlines; `SvgText::Text` writes real text | Looks the same with or without the font installed |
| D-18 | 2026-12-22 | Errors are returned as `Expected`, no exceptions | As in the existing code |
| D-19 | 2026-12-22 | DejaVu Sans Bold as the second built-in font | The titles of the default look are bold |
| D-20 | 2026-12-22 | Saving a figure as PDF is refused until the PDF writer has colour (milestone 2) | No file that silently looks different |
| D-21 | 2026-12-22 | The `light` and `dark` themes as drawn in `docs/figures/` are the default look | Approved by the owner beside the reference figures; completes D-9 |
| D-22 | 2026-12-22 | The library keeps the name CPlotPlot | Owner's choice |
| D-23 | 2026-12-22 | PDFs are always compressed, with no setting for it; colours are plain RGB without a profile. Replaces D-20 | Much smaller files; nothing to choose |
| D-24 | 2026-12-22 | `imshow` starts like matplotlib's: first row at the top, square pixels, no grid | Familiar; `Origin::Lower` for data with y up |
| D-25 | 2026-12-22 | The colour bar belongs to its panel: `ax.colorbar()` | Covers one bar per panel in one short call |
| D-26 | 2026-12-22 | One grid per figure, with spans and size ratios; panels that share an axis with an equal-scaled panel take its exact width or height | Cross-sections line up with their image without manual sizes |
| D-27 | 2026-12-22 | A read-out block in the core: small grey names above large bold values | The reference beam profile has it |
| D-28 | 2026-12-22 | The colour bar as drawn is part of the default look: 10 pt wide, 8 pt from its panel, with the panel's frame, ticks and text sizes | Approved by the owner from rendered figures in both themes |
| D-29 | 2026-12-22 | Repeated `bar()` calls stand side by side; `.stacked` puts a series on the one before | Grouped and stacked charts without arithmetic; matplotlib draws them on top of each other |
| D-30 | 2026-12-22 | `barh()` lists names from the top down | Reading order; matplotlib starts at the bottom |
| D-31 | 2026-12-22 | Bins follow from the data (numpy's `auto`, at most 200), histograms of a panel share them, whole numbers get whole widths | Ten bins hide the shape; different bins cannot be compared |
| D-32 | 2026-12-22 | `histogram()` is a function of its own and reports what it left out | The numbers are useful without a figure |
| D-33 | 2026-12-22 | `axvline()` and `axhline()` with a text beside the line; `Loc::OutsideBelow` for legends | The reference figures need them |
| D-34 | 2026-12-22 | Round panels are a class of their own, `PolarAxes`; data in radians, ticks in degrees | What a round panel cannot do does not compile |
| D-35 | 2026-12-22 | The outer circle of a polar plot is a round value, without a margin. Approved by the owner from the rendered figure | Looks cleaner; the reference has two circles close together. A line along the circle reaches over it by half its width; `set_rlim()` gives it room |
| D-36 | 2026-12-22 | Ring numbers are drawn over the data; `set_rlabels_above(false)` puts them behind | The owner likes the default and asked for the switch |
| D-37 | 2026-12-22 | 3D panels are a class of their own, `Axes3D`, made by `fig.axes3d()` | As for round panels, D-34 |
| D-38 | 2026-12-22 | The colour of a surface shows a value and nothing else: no light or shadow, one colour per cell, opaque | Shading would falsify the values that the colour bar shows |
| D-39 | 2026-12-22 | Default view 30° up and -60° round with weak perspective, box 1 : 1 : 0.55; orthographic on request | The view of the reference figure, familiar from matplotlib |
| D-40 | 2026-12-22 | At most 120 x 120 cells per surface, by taking every k-th row and column; `max_cells` changes it. Limits come from all data | Keeps an SVG near 2 MB. A spike between the rows taken can be missed |
| D-41 | 2026-12-22 | Every cell has a 0.15 mm outline in its own colour | Viewers show the background between cells otherwise |
| D-42 | 2026-12-23 | `max_cells = kAllCells` draws every cell of the data; the default stays at 120 | Asked for by the owner; the file size is then up to the caller |
| D-43 | 2026-12-23 | `fig.suptitle()`: one bold title of 12 pt above all panels, in line with the leftmost one; the panels give the room. Broken into lines at the page width | Panels keep their own titles. Approved by the owner from the rendered figures |
| D-44 | 2026-12-23 | `fig.note()`: small muted text below everything; the page gets higher by its room | A long note must not make the plot smaller. Approved by the owner from the rendered figures |
| D-45 | 2026-12-23 | `axvspan()` and `axhspan()`: above images, below grid, bars and lines, muted colour at 20 %. An infinite end reaches the edge of the panel, and such a band does not change the limits; one with two ends counts like data | "Everything above 8" must not need or change the limits. Approved by the owner from the rendered figures |
| D-46 | 2026-12-23 | `.hollow` draws the outline of a marker, 1 pt wide and inside its size; the inside is transparent. `Marker::Star` | A second meaning for the same shape and colour. Approved by the owner from the rendered figures |
| D-47 | 2026-12-23 | `pcolormesh()`: x and y per column and row (centres or edges), or per value for slanted grids. Free scaling, y runs up, limits end at the cells | matplotlib's name and habits. Approved by the owner |
| D-48 | 2026-12-23 | Uneven and slanted cells are stored as one image, never as shapes: exact where the edges have a common raster of at most 2048 steps, else with pixels of 0.04 mm, at most 4096 per side | No gaps between cells in any viewer, also with opacity, and small files: 257 x 257 slanted cells over a full 150 x 120 mm page take 1.2 MB as SVG and 0.8 MB as PDF (2.7 and 1.7 MB for pure noise) instead of an estimated 8 MB as SVG shapes. Approved by the owner |
| D-49 | 2026-12-23 | Own tick texts that would touch below a panel are turned like names of bars, by 45 or 90 degrees, and left out where even that is too tight | They were drawn over each other, against SPEC ("never overlap"). Approved by the owner |
| D-50 | 2026-12-23 | A legend beside or inside a panel that would be too high gets more columns; one that still does not fit is an error, as is one wider than the page or the panel it stands in | It was cut off without a word. Asked for by the owner's first real use |
| D-51 | 2026-12-23 | `Loc::Best` looks for any place free of lines with their width, points and bars, not only at nine places. Without one it stays inside, where it hides least, and hiding a peak counts most | It covered the peak a figure was about |
| D-52 | 2026-12-23 | Where the usual steps leave fewer than two ticks, steps of 4, 3, 6, 8 and 1.5 are tried; a tick that stays alone has no needless decimals | A lone "0.000" says nothing about the scale |
| D-53 | 2026-12-23 | A second cyclic colour map, `twilight`, with the limits and wrapping of `romaO`, which stays the one recommended for phase | Asked for by the owner; its light and dark show where phase is 0 and ±π also in grey. matplotlib's table has 510 colours, of which the middle one of each step is used |
| D-54 | 2026-12-23 | Texts of reference lines never touch each other: both sides of the line, three rows from the top (`axhline()`: further left), clear of data and other lines if possible, but not left of its line where it would seem to belong to the line before; one without a place is left out, the first calls choose first. Their background lies behind curves, lines stop at a text, and the text is on top | Texts of close lines ran into each other and into the lines, or off the panel. The owner accepted the change |
| D-55 | 2026-12-26 | `PolarAxes::pcolormesh()`: angles per row and radii per column (centres or edges), one image of 0.04 mm pixels with the colour of the cell at the middle of each; no rings and lines unless asked for, limits end at the cells. Proposed, not yet seen by the owner | The same names and habits as on straight axes; no gaps between cells in any viewer |

## Open (recommendation first)

| No. | Question | Options | Needed by |
|---|---|---|---|
| | None at the moment | | |
