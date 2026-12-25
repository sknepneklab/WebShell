# How it was tested

`tools/test_all.sh` builds everything and runs all tests. Once everything is built, the tests take about twenty seconds.

## The engine

`engine/tests/test_engine.cpp` runs natively and checks, among other things:

- **Forces** of all models against numerical derivatives of the energy, for closed shells and for sheets with a rim.
- **Energies** of a sphere: 8*πκ* for the mean curvature, and 8*πκ*/3 for the angles between triangles.
- **Remeshing and refinement:** the area at rest stays, the triangles stay in order, and a stretched sphere with a new mesh becomes round again.
- **Growth:** neighbouring triangles agree about their edge, and *γ* grows with the area.
- **What is refused:** a setting that makes no sense changes nothing.

## Against published values

| | Here | Published |
|---|---|---|
| Five-fold disc buckles at *γ* = | 120 for *R* = 8, 131 for *R* = 16, 144 when continued to large discs | 154, Seung and Nelson (1988) |
| Seven-fold disc | 165, 180, 197 | 192, the same |
| Icosahedral shells | round below *γ* ≈ 10², facets above, as in the curve of Lidmar, Mirny and Nelson (2003) | |

The value for the five-fold disc is 7% low. Small discs buckle early, and how to continue to large ones is a guess: a rim of constant width. The published values are for discs with corners. Round ones buckle earlier.

## Against ActiveShells and against formulas

`tests/export_shells.mjs` writes 32 shells with the scripts that the page exports. `tests/activeshells.py` loads them into the original Python module. For closed shells, all energies agree to nine digits, except for `cauchy_green`. This one and most sheets with a rim differ because of [corrections](activeshells-corrections.md). For three of these cases `tests/formulas.py` has a third calculation, which agrees with WebShell.

```bash
node tests/export_shells.mjs /tmp/shells
python tests/formulas.py /tmp/shells
python tests/activeshells.py /tmp/shells ../ActiveShells/build
python tests/activeshells_forces.py /tmp/shells ../ActiveShells/build
```

## Physics with the WebAssembly engine

`tests/physics.mjs`:

- With finer meshes, two different ways to calculate the curvature lead to the same energy: 41.9 *κ* for *γ* = 1000.
- A shell that has grown threefold is the same as one that was made three times as large, in energy and in shape.
- A ball that loses 30% of its volume gets dimples, and most of its energy is then in bending.

## The page

`tests/page.mjs` runs the worker without a browser: all examples to their end, the settings of all buttons in the guide, sweeps up and down, all tools, undo, changes during a run, saving and loading, exports, and what has to be refused. What the guide says about the final shapes is checked too.

In a browser (Chromium only) these were tried: the examples, sweeps, the tools for pulling, growing, splitting, flipping and removing, undo, the tabs, light and dark colours, and a narrow screen.

## What was not tested

- Other browsers, touch screens, and the speed on slow computers.
- The scripts for ActiveShells were run up to the first energy. Whole runs were not compared.
- Brownian motion was compared with the theory for the energy only, not for its dynamics.
