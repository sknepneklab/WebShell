"""Checks the forces of the original ActiveShells against numerical derivatives of its own energies.

    node tests/export_shells.mjs <folder>
    python tests/activeshells_forces.py <folder> <folder with the module active_shell>

A force has to be minus the derivative of the energy. The number printed is the largest difference between the two,
relative to the largest force, for a few vertices of every shell. About 1e-7 is as good as a numerical derivative gets.
"""
import os
import pathlib
import sys

import numpy as np

sys.path.insert(0, os.path.abspath(sys.argv[2]))
import active_shell as AS

os.chdir(sys.argv[1])
h = 1e-5
for path in sorted(pathlib.Path(".").glob(sys.argv[3] if len(sys.argv) > 3 else "*.py")):
    scope = {"__name__": "exported"}
    exec(compile(path.read_text().split("constraints = AS.", 1)[0], str(path), "exec"), scope)
    system, mechanics = scope["system"], scope["mechanics"]
    vertices = system.mesh.vertices
    n = len(vertices)

    def energy():
        system.update_mesh_properties()
        mechanics.on_vertex_positions_changed()
        return mechanics.energy()

    energy()
    mechanics.compute_forces()
    force = np.array([[v.force.x, v.force.y, v.force.z] for v in vertices])
    worst, size = 0.0, np.abs(force).max()
    for i in list(range(0, n, max(1, n // 12))) + [n - 1]:
        v = vertices[i]
        r = [v.r.x, v.r.y, v.r.z]
        for k in range(3):
            e = []
            for step in (h, -h):
                p = list(r)
                p[k] += step
                v.r = AS.Vec3(*p)
                e.append(energy())
            v.r = AS.Vec3(*r)
            worst = max(worst, abs(force[i, k] + (e[0] - e[1]) / (2 * h)))
    print(f"{path.stem}: {worst / size if size else 0:.1e}")
