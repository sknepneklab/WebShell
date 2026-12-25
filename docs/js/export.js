// Files for other programs: a surface for any 3D program, and a mesh with a script for ActiveShells.

const triples = (list) => Array.from({ length: list.length / 3 }, (_, i) => Array.from(list.slice(3 * i, 3 * i + 3)));

/** Wavefront OBJ, which nearly every program for surfaces can read */
export function objFile({ places, triangles }) {
  const lines = ['# Shell Explorer'];
  for (const r of triples(places)) lines.push(`v ${r.map((x) => x.toFixed(9)).join(' ')}`);
  for (const t of triples(triangles)) lines.push(`f ${t.map((v) => v + 1).join(' ')}`);
  return `${lines.join('\n')}\n`;
}

/** The mesh format of ActiveShells. G is the metric of a triangle at rest, and l0 the length of an edge at rest. */
export function meshFile({ places, triangles, rest }) {
  const edges = new Map(), corners = triples(triangles), squares = triples(rest);
  corners.forEach((t, f) => [0, 1, 2].forEach((k) => {
    const from = t[k], to = t[(k + 1) % 3], key = `${Math.min(from, to)},${Math.max(from, to)}`;
    if (!edges.has(key)) edges.set(key, { from, to, properties: { l0: Math.sqrt(squares[f][k]), edge_type_name: 'edge' } });
  }));
  return {
    mesh: {
      vertices: triples(places).map((r, id) => ({ id, r, properties: { mass: 1, vert_type_name: 'regular' } })),
      edges: [...edges.values()].map((edge, id) => ({ id, ...edge })),
      faces: corners.map((verts, id) => {
        const [a, b, c] = squares[id], mixed = (a + c - b) / 2;                 // edges 01, 12 and 20
        return { id, verts, properties: { face_type_name: 'regular', G: [[a, mixed], [mixed, c]] } };
      }),
    },
  };
}

const python = (value) => Number(value.toPrecision(12));

/** A script for the original ActiveShells with the same mesh, material and method */
export function script({ material, method }, { kind, size }, mesh) {
  const Y = material.gamma / size ** 2, { poisson: nu, curvature } = material, H0 = python(curvature / size);
  const stretching = {
    springs: `mechanics.add("harmonic", {"edge": {"k": ${python((Math.sqrt(3) / 2) * Y)}, "use_edge_l0": 1}}, name="stretching")`,
    cauchy_green: `stresses.add("cauchy_green", {"regular": {"Y": ${python(Y)}, "nu": ${nu}}}, name="stretching")\nmechanics.add("tangent_stress", {}, name="stretching")`,
    neo_hookean: `stresses.add("neo_hookean", {"regular": {"mu": ${python(Y / (2 * (1 + nu)))}, "kappa": ${python((Y * nu) / (1 - nu ** 2))}}}, name="stretching")\nmechanics.add("tangent_stress", {}, name="stretching")`,
  }[material.stretching];
  const bending = {
    normals: `mechanics.add("bending_sn", {"edge": {"kappa": ${python(2 / Math.sqrt(3))}}}, name="bending")`,
    area_gradient: `mechanics.add("bending_star_perp", {"regular": {"kappa": 4.0, "H0": ${H0}}}, name="bending")`,
    laplacian: `system.use_gk_curvature(True)\nmechanics.add("bending_GK", {"regular": {"kappa": 4.0, "H0": ${-H0}}}, name="bending")`,
    none: '# no bending',
  }[material.bending];
  return `"""Made by Shell Explorer. Relaxes the shell in ${mesh} with ActiveShells.

Energies are in units of the bending rigidity, lengths in units of the edges of the lattice.
The Foppl-von Karman number Y size^2 / kappa is ${python(material.gamma)}, with the size ${python(size)}.
"""
import json

import active_shell as AS

system = AS.System()
system.load("${mesh}")

# Lengths of the edges at rest. The mesh file sets them for inner edges only.
with open("${mesh}") as file:
    edges = json.load(file)["mesh"]["edges"]
lengths = {frozenset((edge["from"], edge["to"])): edge["properties"]["l0"] for edge in edges}
for edge in system.mesh.halfedges:
    edge.edge_type_name = "edge"
    edge.edge_type_id = 0
    edge.l0 = lengths[frozenset((edge.vfrom.id, edge.vto.id))]

stresses = AS.StressManager(system)
mechanics = AS.MechanicsManager(system, stresses)
${stretching}
${bending}

constraints = AS.ConstraintManager(system)
${material.keep_volume && kind === 'sphere' ? `constraints.add("volume", {"target": system.compute_volume(), "tolerance": 1e-9}, name="volume")\n` : ''}integrators = AS.IntegratorManager(system, mechanics)
dumps = AS.DumpManager()
simulation = AS.Simulation(system, integrators, constraints, dumps)
dumps.add("vtp", system, {"name": "shell", "base_name": "shell", "freq": "500", "multi_step": "true", "vert_params": ["H", "K"], "face_params": ["area"]})

${method.name === 'fire'
    ? `# FIRE. Shell Explorer gives every vertex the mass that suits its stiffness; here all masses are 1, so the step has to be small.
integrators.add("fire", {"dt_max": ${python(0.2 / Math.sqrt(1 + 6 * Y))}}, name="motion")
integrators.set_time_step(${python(0.05 / Math.sqrt(1 + 6 * Y))})`
    : `integrators.add("brownian", {"T": ${method.temperature}, "seed": 1}, name="motion")
integrators.set_time_step(${python(0.02 / (1 + 6 * Y))})`}

print("energy before", mechanics.energy())
simulation.run(5000, progress_bar=True)
simulation.finalise()
print("energy after ", mechanics.energy())
`;
}
