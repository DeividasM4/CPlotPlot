# Style guide

matplotlib's defaults look bare. A CPlotPlot figure should be ready to show
as it comes out.

## Themes
A `Theme` is a plain struct with every visual setting: fonts and sizes,
colour cycle, line and marker sizes, spines, grid, ticks, spacing, legend,
colour map. Order of precedence: plot option, then figure setting, then
theme.

| Theme | For |
|---|---|
| `clean` (default) | Screens, reports |
| `dark` | Dark user interfaces |
| `publication` | Journal columns: small type, thin lines, readable in grey |
| `presentation` | Slides: large type, thick lines |

## Direction for the default (proposed)
- Light horizontal grid, no box: left and bottom axis lines only.
- Title left-aligned and slightly stronger than the labels; tick labels
  smaller and greyer than the data.
- Lines of 1.5 pt with round joins; markers with a thin edge in the
  background colour so that overlaps stay readable.
- Direct, frameless legend placed where it covers least data.
- Text never below 7 pt at the figure's final size.

Exceptions: images keep a full frame and get no grid.

## Colour
- The cycle works for the common kinds of colour blindness, and
  neighbouring colours also differ in lightness.
- Colour maps are perceptually even: `viridis` by default, a diverging map
  for signed data, a cyclic one for phase. No rainbow map as a default.
- Text has at least 4.5 : 1 contrast with its background.

## Choosing the look
Milestone 1 starts with two or three candidates drawn on the same three
figures (lines with a legend, a scatter, a 2 x 2 grid). The owner picks one;
only then are reference images made.
