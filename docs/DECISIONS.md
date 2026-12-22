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
| D-12 | 2026-12-22 | The font in each PDF carries its full licence text, about 5 kB. Picked by Claude, not yet confirmed by the owner | The font's licence asks for its notice in every copy; easy to change later |
| D-13 | 2026-12-22 | Colour maps beside `viridis` and `turbo`: `balance` for signed data, `romaO` for phase | `balance` shows both signs equally strongly; `romaO` keeps phases apart best for normal and red-green colour-blind vision |

## Open (recommendation first)

| No. | Question | Options | Needed by |
|---|---|---|---|
| 1 | PNG renderer | (a) our own small anti-aliased path filler: fits the display list and gives the same bytes everywhere; (b) an existing one | milestone 1 |
| 2 | Compression for PNG and PDF | (a) a small vendored library such as miniz, licence and version to be checked; (b) uncompressed at first | milestone 1 |
| 3 | Text in SVG | (a) draw glyph outlines, with a setting for real text; (b) embed the font in each file | milestone 1 |
| 4 | Errors in the public API | (a) `Expected`, as in the copied code and Akymon; (b) exceptions | milestone 1 |
| 5 | The name | (a) keep CPlotPlot; (b) another, if a similar project gets in the way | before the first release |
