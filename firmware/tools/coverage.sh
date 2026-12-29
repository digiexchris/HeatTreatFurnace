#!/usr/bin/env bash
# Runs the C++ unit tests and reports which of our code they run.
# Usage: coverage.sh   Prints a summary and writes a browsable page to build/coverage/html/index.html
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out="$root/build/coverage"
app="$root/build/test-app/firmware/test-app/test_app"

for tool in llvm-cov llvm-profdata; do
    command -v "$tool" >/dev/null || { echo "$tool is not on PATH; use the dev container" >&2; exit 2; }
done

cd "$root"
mkdir -p "$out"
{ cmake --preset test-app && cmake --build --preset test-app; } >"$out/build.log" 2>&1 \
    || { tail -30 "$out/build.log"; exit 2; }

rm -rf "$out/html"
LLVM_PROFILE_FILE="$out/tests.profraw" "$app" >"$out/tests.log" 2>&1 \
    || { cat "$out/tests.log"; echo "Tests failed, so there is no report" >&2; exit 1; }
tail -3 "$out/tests.log"
llvm-profdata merge -sparse "$out/tests.profraw" -o "$out/tests.profdata"

# Leaves out vendor libraries, generated code, and the tests
options=("$app" "-instr-profile=$out/tests.profdata"
    '-ignore-filename-regex=(/test-app/|/lib/(etl|fmt|flatbuffers)-|/Generated/|^/usr/|doctest|trompeloeil)')
llvm-cov show "${options[@]}" -format=html -output-dir="$out/html" -show-branches=count \
    "-project-title=Furnace firmware" &
page=$!
llvm-cov report "${options[@]}" -show-region-summary=false | tee "$out/summary.txt"
wait "$page"
echo "Page: $out/html/index.html"
