# What was corrected in ActiveShells

WebShell uses the C++ code of ActiveShells (branch `Remeshing`, commit `1558d9b3`). Some formulas were changed for WebShell only. **Nothing was changed in ActiveShells itself.** The changes are in [`engine/activeshell/webshell.patch`](../engine/activeshell/webshell.patch), and each one is marked with `// WebShell` in the code.

## How they were found

A force has to be minus the derivative of the energy. `tests/activeshells_forces.py` compares the two in the original Python module, which was built from the branch `electrostatics`. The five files below are the same in both branches. The table has the largest difference relative to the largest force:

| Model | closed shell | sheet with a rim |
|---|---|---|
| `harmonic` | 2·10⁻¹⁰ | 2·10⁻¹⁰, but see below |
| `cauchy_green` | **0.22** | **0.24** |
| `neo_hookean` | 1·10⁻¹⁰ | 2·10⁻¹⁰ |
| `bending_sn` | 3·10⁻¹⁰ | **0.89** |
| `bending_star_perp` | 2·10⁻¹⁰ | **0.001** |
| `bending_GK` | **0.045** | **0.028** |

The size of an error depends on the shell. These are for shells with some noise at *γ* = 200.

## The corrections

**`stress_cauchy_green.cpp`: the energy has the wrong area.** The energy density belongs to the area at rest, `A0`, but it is multiplied by the present area, `f.area`. The force is right. So simulations are not affected, only the energies that they report, and anything that uses the energy to decide.

**`force_bending_GK.cpp`: the gradient of the normal is wrong, for closed shells too.** The normal at a vertex is a normalised sum **S** of face normals weighted with areas. Its derivative is (1 − **n** **n**ᵀ) d**S** / |**S**|. The code divides by the area of the vertex instead of |**S**|, and it does not project all of d**S**. So the force does not follow from the energy, and a shell comes to rest beside the minimum.

**`force_bending_sn.cpp`: at a rim it reads outside of the array.** An edge at the rim has no opposite half-edge, and `he.pair` is −1. The code uses `mHalfEdges[he.pair]` without looking. The result is undefined. Here such edges are skipped.

**`force_bending_star_perp.cpp` and `force_bending_GK.cpp`: curvature at the rim.** The formulas for the curvature of a vertex need triangles all around it. At a rim they give a number without meaning, and it contributes to the energy. Here vertices at the rim have no bending energy.

**`force_harmonic.cpp`: some springs at the rim are missing.** To count every edge once, the code takes the half-edge that goes from the smaller to the larger number. An edge at the rim has only one half-edge, so it is lost if that one goes the other way. On average this is half of the rim. The force agrees with this energy, so the test above does not show it.

The bending force of Willmore type has mismatches as well, for closed and for open shells. It is not part of WebShell, and it was not looked into.

## Is this right?

`tests/formulas.py` calculates energies once more with NumPy from the textbook formulas, without code from either program. It agrees with WebShell to nine digits where the two differ:

| | NumPy | WebShell | ActiveShells |
|---|---|---|---|
| `cauchy_green`, closed | 24.6630659 | 24.6630659 | 22.0060602 |
| `cauchy_green`, with rim | 14.974809 | 14.974809 | 18.3905335 |
| `harmonic`, with rim | 13.5720436 | 13.5720436 | 12.0948944 |
| `bending_sn`, with rim | 1.40172673 | 1.4017267 | 2.0268689 |

For closed shells, all other energies of WebShell and ActiveShells are the same to nine digits (`tests/activeshells.py`).

## Other changes, which do not change results

- Rings around a vertex, opposite vertices and opposite half-edges are no longer copied, and only the curvatures that are needed are calculated. The forces per vertex and model are not stored.
- FIRE does not calculate the forces again if nothing has changed since the last step.
- Edges are flipped only if this makes the angles better by a small margin. Without it, edges between points on one circle can flip to and fro for ever.
- While meshing, WebShell chooses the edges itself. A split and a collapse can otherwise undo each other for ever. An edge at the rim can be split. The changes themselves, with the metric at rest, are made by ActiveShells.
