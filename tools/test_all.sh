#!/bin/bash
# Builds the engine natively and as WebAssembly and runs all tests, several at a time.
#
#   tools/test_all.sh
#
# Needs CMake, a C++20 compiler, Node, and Emscripten (source emsdk_env.sh first). JOBS sets how many tests run at the
# same time (default 6).

set -euo pipefail
cd "$(dirname "$0")/.."
export JOBS="${JOBS:-6}"
export logs=$(mktemp -d "${TMPDIR:-/tmp}/webshell.XXXXXX")
trap 'rm -rf "$logs"' EXIT

native() { cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel "$JOBS"; }
native > "$logs/native" 2>&1 & one=$!
tools/build_web.sh > "$logs/web" 2>&1 & two=$!
wait $one || { cat "$logs/native"; exit 1; }
wait $two || { cat "$logs/web"; exit 1; }

part() {                                       # name, command and its arguments
  log="$logs/$(echo "$1" | tr -c 'a-zA-Z0-9\n' '_')"
  if "${@:2}" > "$log" 2>&1; then echo "ok      $1"; else echo "FAILED  $1"; grep -i 'fail\|error' "$log" | head; exit 1; fi
}
export -f part
{
  for group in shapes gradients energies discs five seven spheres models volume thermal growth remeshing refinement hands; do printf 'native: %s\0./build/engine_tests\0%s\0' "$group" "$group"; done
  for group in buckling charges convergence refining growing deflation remeshing; do printf 'physics: %s\0node\0tests/physics.mjs %s\0' "$group" "$group"; done
  for group in texts examples deflation growing leaf ripples buttons sweeps hands moving refusals saving exports files; do printf 'page: %s\0node\0tests/page.mjs %s\0' "$group" "$group"; done
} | xargs -0 -n 3 -P "$JOBS" bash -c 'case "$1" in
  node) part "$0" node ${2% *} "${2#* }" ;;
  *) part "$0" "$1" "$2" ;;
esac' && echo "all tests passed" || { echo "some tests FAILED"; exit 1; }
