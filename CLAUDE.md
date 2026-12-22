# CPlotPlot: instructions for Claude

CPlotPlot is a C++20 plotting library that writes figure files (SVG, PDF,
PNG) without Python, a GPU or a window system.

Read first: `docs/SPEC.md`, `docs/ARCHITECTURE.md`, `docs/STYLE_GUIDE.md`,
`docs/ROADMAP.md`, `docs/DECISIONS.md`.

## How we work
1. One milestone of the roadmap at a time. Before starting one, propose a
   short plan and wait for the owner's approval.
2. Work on a branch. Push it and say what to look at. Never merge to
   `main` and never open a pull request without being asked.
3. Changing the public API, a decision, or the default look needs the
   owner's approval. Add one line to `docs/DECISIONS.md` for each decision.
4. Show pictures. Every change to how figures look comes with a rendered
   before and after.
5. CI covers Linux only. At the end of a milestone, give the owner the
   PowerShell commands to test on Windows.
6. Report what failed or was not tested as plainly as what works.

## Code
- C++20, no compiler extensions; Windows (MSVC) and Linux (GCC, Clang).
- Warnings clean with `-DCPLOTPLOT_WERROR=ON`.
- Lines of about 80 columns, Doxygen `///` comments on public names.
- Lengths on the page are millimetres, font sizes points in the public API.
- Errors the caller can cause return `Expected<T>`; broken preconditions
  use `CPLOTPLOT_ASSERT`. The library throws nothing of its own.
- Output is a pure function of the input: no clock, locale, random numbers
  or thread dependence. The same figure gives the same bytes.
- The library is MIT licensed. Use no code, data or fonts under a copyleft
  licence (GPL, LGPL, AGPL, MPL and similar) or other terms that would
  restrict users of the library. Permissive licences such as MIT, BSD and
  Apache 2.0 are fine; keep their licence and notice texts.
- A new dependency needs approval, a permissive licence that allows
  closed-source use, and a copy in `third_party/` with its licence and
  version.
- Nothing specific to optics or to Akymon in the core library.

## Tests
- Every plot type and layout rule has a test with an expected value worked
  out independently, not copied from the output.
- Reference images are updated only after the owner has seen the change.
- Before pushing: build with `CPLOTPLOT_WERROR=ON` and run `ctest`.

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCPLOTPLOT_WERROR=ON
    ninja -C build
    ctest --test-dir build --output-on-failure
