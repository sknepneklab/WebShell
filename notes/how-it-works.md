# How it works

## The model

A shell is a surface made of triangles. Each triangle has a shape that it would like to have, its **reference metric**. Lengths are in units of the edges *a* of the lattice, and energies in units of the bending rigidity *κ*. What remains is one number, the **Föppl–von Kármán number** *γ* = *Y* *R*²/*κ*. *R* is the radius of the sphere or the disc, or half the width of a sheet, when it was made.

| Stretching | in ActiveShells | with |
|---|---|---|
| Springs along the edges | `harmonic` | *k* = √3/2 *Y*. Poisson's ratio is 1/3. |
| Continuous sheet | `cauchy_green` | *Y*, *ν* |
| Rubber | `neo_hookean` | *μ* = *Y*/2(1 + *ν*), *κ* = *Yν*/(1 − *ν*²) |

| Bending | in ActiveShells | with |
|---|---|---|
| Angles between triangles | `bending_sn` | 2*κ*/√3 |
| Mean curvature from the gradient of the area | `bending_star_perp` | 4*κ*, *H*₀ |
| Mean curvature from the Laplacian | `bending_GK` | 4*κ*, −*H*₀ |

The angles contain a rigidity for Gaussian curvature of −4*κ*/3. For a closed shell this is a constant, 16*πκ*/3. A sheet with a rim feels it.

## Moving

**FIRE** goes to the next minimum. Every vertex has a mass that suits the stiffness around it, so the length of a step has no unit and does not depend on *γ* or on the mesh. A shell is at rest when no vertex would move by more than the tolerance if it was alone. **Brownian motion** adds noise with a temperature.

A flat sheet above its transition is at rest, but on top of a hill. So the page gives flat sheets a small push in the shape of a dome or a saddle when the material changes, and at every point of a sweep. Random noise is not enough. It contains hardly any of the long wave that has to grow, and a sweep then finds a transition that is too late.

## Growth

Growth makes the edges at rest longer, each by the mean of the growth at its ends. Neighbouring triangles always agree about the edge between them. If the new shapes do not fit together in a plane, the shell has to bend or to stretch. The Föppl–von Kármán number grows with the area at rest.

## Remeshing

Edges that are too long are split, those that are too short are removed, and edges are flipped where this makes the angles more even. ActiveShells transfers the reference metric in each of these steps, so a new triangle inherits the shape that the old ones wanted to have. If all edges are too long, the whole mesh is refined: every triangle gets a vertex in its middle, and the old edges are flipped. This makes three times as many triangles.

ActiveShells removes no edge if a new triangle would have a quality below 0.2. Here it may, if the worst triangle becomes better. Triangles around a vertex that is held with the mouse are not split, because the strain has no limit where a single point is pulled.

## The programs

| | |
|---|---|
| `engine/activeshell` | The files of ActiveShells that are needed, with [corrections](activeshells-corrections.md) |
| `engine/shims` | Small replacements for libraries that the page does not need |
| `engine/src/shapes.*` | Spheres of Caspar and Klug, discs with a defect, sheets |
| `engine/src/shell.*` | One shell with its material, motion, growth and remeshing |
| `docs/js/worker.js` | Runs the engine beside the page, with sweeps and undo |
| `docs/js/app.js` | The state of the page |
| `docs/js/view` | The picture, in WebGL 2 |
| `docs/examples` | The examples with their guides |

`tools/update_activeshell.sh` copies a newer version of ActiveShells and applies the corrections. `tools/save_patch.sh` writes them down after a change.
