# Roadmap

Each milestone ends with its "done" list checked on Linux by
CI and on Windows by the owner.

## 0. Base (this branch)
- [x] SVG and PDF writers, font reader and tests, independent of Akymon
- [x] CMake build and documents
- [x] CI green on Linux
- [x] Tests pass on the owner's Windows machine

## 1. First figures (done 2026-12-22, tested on Linux and Windows)
Figure and Axes, layout, themes, line and scatter, SVG and PNG.
1. The `light` and `dark` themes after `docs/style/`; the owner approves
   the first rendered figures.
2. Display list: colour, opacity, dashes, clipping, markers, free rotation.
3. Ticks (linear and log), labels, automatic margins, simple legend.
4. PNG renderer and the in-memory image; `show()`.
5. Panels in a grid, shared axes, equal aspect and one legend below the
   figure, in a simple form (moved here from milestone 2, D-14).

**Done when**
- a line plot and a scatter need no manual spacing;
- SVG and PNG of the same figure agree in layout within 0.1 mm;
- tick values are tested against hand-made cases: tiny ranges, huge offsets,
  one point, no data.

## 2. Akymon's figures (done 2026-12-22, tested on Linux and Windows)
PDF with colour, images, compression and font subsets (subsets are done);
`imshow` with a colour bar; gridspec with spans and size ratios; full
legends.

**Done when** three Akymon exports are reproduced side by side with today's
matplotlib version and the owner prefers or accepts the new ones: a spot
diagram, an MTF plot, a POP image.

## 3. More 2D (done 2026-12-22, tested on Linux and Windows)
Bar (grouped, stacked, horizontal), histogram, polar axes; lines across a
panel and legends below it.

**Done when** histogram counts match an independent count, including values
on the bin edges, and polar labels do not collide at small sizes.

## 4. 3D surface (done 2026-12-23, tested on Linux and Windows)
`plot_surface` with view angles, colour map, axes box and labels, drawn back
to front on the CPU.

**Done when** a saddle and a peak look right from eight view directions.
Known limit: surfaces that cut through each other can be drawn in the wrong
order in SVG and PDF.

### Additions after milestone 4 (branch `akymon-needs`, 2026-12-23)
What the first user's exports still needed, D-43 to D-49:
- [x] title and note of the whole figure
- [x] bands between two x or y values, also with an open end
- [x] hollow markers and a star
- [x] `pcolormesh` for uneven cells, log axes and slanted grids
- [x] own tick texts are turned where they would touch
- [ ] the owner confirms the look
- [ ] tests pass on the owner's Windows machine

## 5. Add-on and Akymon
Spot diagram, ray fan and layout helpers. Akymon's graph export switches
over after Akymon 1.0; that work is planned in Akymon's repository.
