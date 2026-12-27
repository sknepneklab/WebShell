# WebShell

How do thin elastic shells buckle, grow and wrinkle? This is a page to explore it in the browser, called **Shell Explorer**. It runs the C++ code of **ActiveShells**, compiled to WebAssembly.

**Open the page: <https://sknepneklab.github.io/WebShell/>**

Only elasticity is here. ActiveShells can do much more: viscoelastic and active stresses, chemistry on the surface, and flow in the fluid around the shell. None of that is in this version, and nothing that needs a solver.

## What it does

- **Shapes:** spheres of Caspar and Klug (*m*, *n*), discs with a four- to nine-fold defect in the middle, and flat sheets.
- **Stretching:** springs, a continuous sheet with the Cauchy–Green strain, or rubber (neo-Hookean).
- **Bending:** angles between triangles, or the mean curvature calculated in two ways, with a spontaneous curvature.
- **Growth** everywhere, along a rim, around a point, or painted with the mouse.
- **Remeshing** while a shell runs, step by step, or by hand: split, remove and flip edges, and refine everything.
- **Pull** at the shell with the mouse, and take back any change.
- **Volume** that is kept or slowly let out.
- **Sweeps** over the Föppl–von Kármán number, to compare models in one graph.
- **Motion:** FIRE to the next minimum, or Brownian motion.
- **Export:** pictures, tables, OBJ, a scene that can be loaded again, and a mesh with a Python script for ActiveShells.

### Examples

| | |
|---|---|
| Buckling of a sphere | Small shells are round, large ones are icosahedra |
| Five-fold and seven-fold defects | A disc turns into a cone or a saddle |
| Deflation of a ball | Dimples |
| Refinement | From 12 to 2432 vertices, with the same shell |
| A shell that grows | It buckles on its way |
| A leaf, and ripples along an edge | A rim that grows too long |
| Remeshing | New triangles remember the old shape |

## Running the page on your own computer

```bash
python3 -m http.server -d docs 8000
```

Then open <http://localhost:8000>. Any web server will do, but opening `docs/index.html` as a file does not work, because browsers do not load modules that way. The compiled engine is in `docs/engine`, so this needs no build.

## Layout

| Folder | Contents |
|---|---|
| `engine/activeshell` | The files of ActiveShells that are used, and a patch with the corrections |
| `engine/src` | Shapes, and one shell with its material, motion, growth and remeshing |
| `engine/bindings` | The JavaScript interface |
| `engine/tests` | Tests of the engine |
| `docs` | The page, ready for GitHub Pages: plain JavaScript modules, no framework and no build step |
| `tests` | Tests of the physics and of the page, and comparisons with ActiveShells |
| `tools` | Scripts to build, to test, and to update the code of ActiveShells |
| `notes` | [How it works](notes/how-it-works.md), [what was corrected in ActiveShells](notes/activeshells-corrections.md), [how it was tested](notes/validation.md) |

## Building and testing

You need CMake, a C++20 compiler, Node and Emscripten. With Emscripten activated (`source emsdk_env.sh`), this compiles the engine and puts it into `docs/engine`:

```bash
tools/build_web.sh
```

This builds everything and runs all tests:

```bash
tools/test_all.sh
```

## Credits

**ActiveShells:** Rastko Sknepnek and Euan Mackay. **This page:** Rastko Sknepnek, University of Dundee. The Credits tab lists the papers behind the models and the examples.

## Licence

[MIT](LICENSE), like [ActiveShells](engine/activeshell/LICENSE).
