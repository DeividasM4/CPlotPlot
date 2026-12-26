# Specification

## Purpose
Good-looking figures from C++ programs, with the convenience of matplotlib
and without Python. The first user is Akymon, whose graph export runs
matplotlib in a separate process today; the library must be just as usable
in other C++ projects.

## Plot types

| Group | Types | Milestone |
|---|---|---|
| 2D | `plot` (line), `scatter` | 1 |
| 2D | `imshow` with colour bar | 2 |
| 2D | `bar`, `hist` | 3 |
| 2D | `pcolormesh`: images with uneven or slanted cells | 4 |
| Polar | `plot`, `scatter` and `pcolormesh` on polar axes | 3 |
| 3D | `plot_surface` | 4 |
| Building blocks | equal-aspect axes, own shapes, scale bar, shared scales | 2 to 5 |
| Add-on | spot diagram and other optics plots | 5 |

## Figure features
- Subplots and gridspec: row and column spans, size ratios, shared axes.
- Linear and logarithmic scales.
- Colour maps `viridis`, `turbo`, `inferno`, `balance` for signed data, and
  `romaO` and `twilight` for phase.
- Labels, titles, legends and colour bars that never overlap by default.
- Superscripts, subscripts, Greek letters and common symbols in text.
- A title above all panels and a note below them, broken into lines.
- Reference lines and shaded bands, also open to one side.
- Themes, with every setting open to change per figure and per plot.

## Output
- **SVG and PDF:** vector. PDF text can be searched and copied; for SVG see
  DECISIONS, D-17.
- **PNG:** drawn on the CPU, at a chosen resolution.
- **Image in memory:** RGBA pixels, which any app can show as a texture in
  Vulkan, OpenGL or ImGui.
- **`show()`:** writes a temporary file and opens it in the system's image
  viewer. For scripts and small tools.

## Left out
- Interactive plots: zooming, hovering, dragging. ImPlot does this well.
- A GPU backend.
- Animation.
- Full LaTeX.
- Reading data files.
- Every matplotlib function. Names follow matplotlib; behaviour is copied
  only where it helps.

## Quality targets (proposed, to confirm in milestone 1)
- A line with 100 000 points saves to SVG or PDF in under 1 s and gives a
  file below 2 MB (points closer than the output can show are merged).
- An `imshow` of 2048 x 2048 is stored as one image, not as shapes.
- A default figure needs no manual spacing.
