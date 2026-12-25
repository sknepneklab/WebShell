"""Energies of exported shells, calculated once more from their formulas with NumPy, without any code of the engine.

    node tests/export_shells.mjs <folder>
    python tests/formulas.py <folder>
"""
import json
import math
import pathlib
import sys

import numpy as np

folder, failed, nu = pathlib.Path(sys.argv[1]), 0, 0.333


def check(name, value):
    global failed
    here = float((folder / f"{name}.expected").read_text())
    good = abs(value - here) <= 1e-6 * max(1.0, abs(here))
    failed += not good
    print(f"{'ok    ' if good else 'FAILED'} {name}: {value:.9g}, engine {here:.9g}")


for shape in ("sphere", "disc"):
    mesh = json.loads((folder / f"{shape}-springs-none.json").read_text())["mesh"]
    size = float((folder / f"{shape}-springs-none.py").read_text().split("with the size ")[1].split(".\n")[0])
    Y = 200.0 / size**2                                                             # gamma = Y size^2 / kappa
    r = np.array([v["r"] for v in mesh["vertices"]])
    faces = np.array([f["verts"] for f in mesh["faces"]])
    G = np.array([f["properties"]["G"] for f in mesh["faces"]])

    # A sheet of material: strain (g - G) / 2 for every triangle, and the energy per area at rest
    a, b = r[faces[:, 1]] - r[faces[:, 0]], r[faces[:, 2]] - r[faces[:, 0]]
    g = np.array([[(a * a).sum(1), (a * b).sum(1)], [(a * b).sum(1), (b * b).sum(1)]]).transpose(2, 0, 1)
    strain = 0.5 * (np.linalg.inv(G) @ g - np.eye(2))
    trace, square = np.trace(strain, axis1=1, axis2=2), np.trace(strain @ strain, axis1=1, axis2=2)
    check(f"{shape}-cauchy_green-none", (Y / (2 * (1 - nu**2)) * (nu * trace**2 + (1 - nu) * square)) @ (0.5 * np.sqrt(np.linalg.det(G))))

    # Springs on all edges, and angles between the two triangles at every inner edge
    normals = np.cross(a, b)
    normals /= np.linalg.norm(normals, axis=1)[:, None]
    sides = {}
    for i, t in enumerate(faces):
        for j in range(3):
            sides.setdefault(frozenset((int(t[j]), int(t[(j + 1) % 3]))), []).append(i)
    rest = {frozenset((e["from"], e["to"])): e["properties"]["l0"] for e in mesh["edges"]}
    check(f"{shape}-springs-none", sum(0.5 * math.sqrt(3) / 2 * Y * (np.linalg.norm(np.subtract(*r[list(e)])) - rest[e]) ** 2 for e in sides))
    check(f"{shape}-soft-normals", sum(2 / math.sqrt(3) * (1 - normals[f[0]] @ normals[f[1]]) for f in sides.values() if len(f) == 2))

print(f"{failed} FAILED" if failed else "all energies agree")
sys.exit(1 if failed else 0)
