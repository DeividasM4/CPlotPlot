# Third-party files

| Part | Version | Licence | Used for |
|---|---|---|---|
| `dejavu/DejaVuSans.ttf` | 2.37, unmodified | Bitstream Vera and Arev licences, `dejavu/LICENSE` | Compiled into the library; the glyphs used are embedded in PDFs |
| `dejavu/DejaVuSans-Bold.ttf` | 2.37, unmodified | as above | Compiled into the library; drawn in SVG and PNG |
| `miniz/` | see `miniz/VERSION.txt` | MIT, `miniz/LICENSE` | Compiled into the library; compresses PNG files |
| `colormaps/viridis.txt` | [BIDS/colormap](https://github.com/BIDS/colormap), `colormaps.py` | CC0, `colormaps/LICENSE-viridis.txt` | Compiled into the library |
| `colormaps/inferno.txt` | From the same file as `viridis.txt` | CC0, `colormaps/LICENSE-viridis.txt` | Compiled into the library |
| `colormaps/turbo.txt` | As in matplotlib 3.11.2; by Google, 2019 | Apache 2.0, `colormaps/LICENSE-turbo.txt` | Compiled into the library |
| `colormaps/balance.txt` | cmocean 4.0.3, unmodified | MIT, `colormaps/LICENSE-balance.txt` | Compiled into the library |
| `colormaps/romaO.txt` | cmcrameri 2.0.2 (Scientific colour maps 9.0), unmodified | MIT, `colormaps/LICENSE-romaO.txt` | Compiled into the library |
| `colormaps/twilight.txt` | As in matplotlib 3.10.0, unmodified; by Bastian Bechtold, 2015 | matplotlib licence and BSD 3-clause, `colormaps/LICENSE-twilight.txt` | Compiled into the library, 256 of its 510 colours |
| `doctest/` | see `doctest/VERSION.txt` | MIT, `doctest/LICENSE.txt` | Tests only |

The DejaVu licence must accompany every copy of the font. The font may be
sold only as part of a larger package, and a modified font needs another
name: the partial font in a PDF is called `XXXXXX+DejaVuSans`, with six
letters that depend on the glyphs. A program that ships CPlotPlot therefore
ships `dejavu/LICENSE` too. The partial font in a PDF carries the copyright
notice and the licence text itself.

The colour tables hold red, green and blue from 0 to 1. The library stores
them rounded to 8 bits (`src/colormap_tables.hpp`). Turbo is
"Copyright 2019 Google LLC", SPDX-License-Identifier: Apache-2.0. A program
that ships CPlotPlot also ships the licence files of `turbo`, `balance`,
`romaO` and `twilight`; `viridis` and `inferno` have no conditions.
