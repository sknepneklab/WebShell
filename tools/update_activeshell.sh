#!/bin/bash
# Copies the parts of ActiveShells that WebShell uses into engine/activeshell, and applies the corrections of WebShell.
#
#   tools/update_activeshell.sh [folder of ActiveShells] [branch, tag or commit]
#
# It only reads from the repository of ActiveShells (git archive), so what is checked out there does not matter.
# The corrections are in engine/activeshell/webshell.patch and are explained in notes/activeshell-corrections.md.

set -euo pipefail
cd "$(dirname "$0")/.."
from=${1:-../ActiveShells}
ref=${2:-origin/Remeshing}
to=engine/activeshell

files="
  base_property class_factory property field_registry dec_field
  vec mat local_matrix mesh mesh_structs mesh_circulator topology_geometry scalar_conservation
  handles handle_iterators ring_adapter vertex_handle_imp half_edge_handle_imp face_handle_imp
  system rng sparse_contribution
  force force_registry force_harmonic force_tangent_stress force_bending_sn force_bending_star_perp force_bending_GK
  stress stress_registry stress_manager stress_cauchy_green stress_neo_hookean mechanics_manager
  integrator integrator_registry integrator_mechanics_mode integrator_brownian integrator_fire
  constraint constraint_registry constraint_manager constraint_volume
  reference_metric reference_metric_chart_construction reference_metric_transfer dense_linear_algebra
  remeshing remeshing_patch remeshing_patch_builder proposed_remeshing"

commit=$(git -C "$from" rev-parse "$ref")
new=$(mktemp -d "${TMPDIR:-/tmp}/activeshell.XXXXXX")
trap 'rm -r "$new"' EXIT
git -C "$from" archive "$commit" src LICENSE | tar -x -C "$new"
rm -rf "$to/src"
mkdir -p "$to/src"
for name in $files; do
  for file in "$new/src/$name.hpp" "$new/src/$name.cpp"; do
    # system.cpp only loads JSON files, which the page does itself
    if [ -f "$file" ] && [ "$(basename "$file")" != system.cpp ]; then cp "$file" "$to/src/"; fi
  done
done
cp "$new/LICENSE" "$to/LICENSE"
printf 'ActiveShells, github.com/sknepneklab/ActiveShells\nbranch %s, commit %s\n' "${ref#origin/}" "$commit" > "$to/VERSION"
if [ -s "$to/webshell.patch" ]; then patch -s -p1 -d "$to" < "$to/webshell.patch"; fi
echo "$(ls "$to/src" | wc -l | tr -d ' ') files from $ref ($commit)"
