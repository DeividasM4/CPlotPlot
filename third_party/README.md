# Third-party files

| Part | Version | Licence | Used for |
|---|---|---|---|
| `dejavu/DejaVuSans.ttf` | 2.37, unmodified | Bitstream Vera and Arev licences, `dejavu/LICENSE` | Compiled into the library; the glyphs used are embedded in PDFs |
| `doctest/` | see `doctest/VERSION.txt` | MIT, `doctest/LICENSE.txt` | Tests only |

The DejaVu licence must accompany every copy of the font. The font may be
sold only as part of a larger package, and a modified font needs another
name: the partial font in a PDF is called `XXXXXX+DejaVuSans`, with six
letters that depend on the glyphs. A program that ships CPlotPlot therefore
ships `dejavu/LICENSE` too. The partial font in a PDF carries the copyright
notice and the licence text itself.
