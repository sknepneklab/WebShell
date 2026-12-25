"""Compares shells exported by the page with the original ActiveShells, if it is installed.

    node tests/export_shells.mjs <folder>
    python tests/activeshells.py <folder> [folder with the module active_shell]

Every exported script is run up to the point where it would start to move the shell. Then the energies are compared.
Some are known to differ, because WebShell has corrected them: see notes/activeshells-corrections.md. For these,
tests/formulas.py has a third calculation that agrees with WebShell.
"""
import os
import pathlib
import sys

if len(sys.argv) > 2:
    sys.path.insert(0, os.path.abspath(sys.argv[2]))
import active_shell  # noqa: F401  (fails here if it is not installed)

os.chdir(sys.argv[1])
failed = 0
for path in sorted(pathlib.Path(".").glob("*.py")):
    expected = float(path.with_suffix(".expected").read_text())
    scope = {"__name__": "exported"}
    exec(compile(path.read_text().split("constraints = AS.", 1)[0], str(path), "exec"), scope)
    found = scope["mechanics"].energy()
    good = abs(found - expected) <= 1e-6 * max(1.0, abs(expected))
    shape, stretching, bending = path.stem.split("-")
    known = stretching == "cauchy_green" or shape == "disc" and (stretching in ("springs", "soft") or bending != "none")
    failed += not good and not known
    print(f"{'ok     ' if good else 'known  ' if known else 'DIFFERS'} {path.stem}: {found:.9g}, here {expected:.9g}")
print(f"{failed} of the energies differ" if failed else "all energies agree, except the known ones")
sys.exit(1 if failed else 0)
