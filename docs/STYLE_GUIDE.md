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
| `light` (default) | Papers, documents, reports |
| `dark` | Screens and dark user interfaces |
| `publication` | Journal columns: `light` with smaller type and thinner lines |
| `presentation` | Slides: `light` with large type and thick lines |

## The default look
The look of ImPlot, as in Akymon's windows, and a light version of it
(DECISIONS, D-9). [`style/`](style/) holds the target: figures drawn with
matplotlib, the script, and the two style files with every colour and size.

| Light | Dark |
|---|---|
| ![](style/lines_light.png) | ![](style/lines_dark.png) |
| ![](style/beam_profile_turbo_light.png) | ![](style/beam_profile_turbo_dark.png) |
| ![](style/spots_light.png) | ![](style/spots_dark.png) |
| ![](style/bars_light.png) | ![](style/bars_dark.png) |
| ![](style/polar_surface_light.png) | ![](style/polar_surface_dark.png) |

- A thin grey frame on all four sides and a faint grid in both directions;
  bars have no grid along their categories, images have none.
- Title bold, left-aligned; tick labels smaller and greyer than the labels.
- Lines of 1.5 pt with round joins. A second property (dash, marker shape)
  goes with colour where curves or points overlap.
- Legend inside where it covers no data, or least and no peak, on a nearly opaque background
  without a border; below the figure when several panels share it.
- Bars that stand together fill 0.8 of the space and have a thin gap
  between them. A line in the frame's colour marks zero when bars go both
  ways. Names that do not fit are turned by 45°, then by 90°.
- Polar plots: at most four rings, the outer circle at a round value, ring
  numbers where they cover least data.
- Surfaces: a box of thin grid lines on the walls behind the data, axes on
  its outer edges, opaque cells without mesh lines, no light or shadow.
  Numbers stay upright; long labels run along their axis, short ones such
  as "x" stay upright. Numbers give way before labels do in small panels.
- Title of the figure: bold, 12 pt, in line with the leftmost panel. Note:
  8 pt, muted, at the left edge of the page.
- Bands: the muted colour at 20 % unless given, without an outline.
- Hollow markers: an outline of 1 pt, thinner in small ones, and as large
  from edge to edge as the filled marker.
- Read-outs: a small grey name above a large bold value.
- Text never below 7 pt at the figure's final size.

The beam profile is the reference case for gridspec: an image with both
cross-sections sharing its axes, and a read-out in the free corner.

## Colour
- Six colours, always in this order. They keep the character of ImPlot's
  "Deep" cycle, which itself puts an orange and a green side by side that
  look nearly the same to people with red-green colour blindness.

| | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| light | `4C72B0` | `C96A28` | `2F9E8F` | `7C63B8` | `B83A44` | `C263AC` |
| dark | `5B8AD0` | `D98243` | `35A897` | `8F78CC` | `C64A4A` | `CC78C4` |

- Checked: neighbours stay distinct with red-green and blue-yellow colour
  blindness, and every colour has at least 3 : 1 contrast with the
  background.
- Colour maps: `viridis` by default, `balance` (diverging) for signed data,
  `romaO` or `twilight` (cyclic) for phase. `turbo` is available for beam images, where it
  shows faint rings better; its colours are not evenly spaced.
- Text has at least 4.5 : 1 contrast with its background.
