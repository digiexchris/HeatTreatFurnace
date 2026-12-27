#!/usr/bin/env bash
# Checks firmware/lib/HeatTreatFurnace against MISRA C++:2023 and fails on any finding.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
packs="${CODING_STANDARDS_DIR:-/opt/codeql-coding-standards}"
threads="${CODEQL_THREADS:-$(nproc)}"
out="$root/build/misra"

command -v codeql >/dev/null || { echo "codeql is not on PATH; use the dev container" >&2; exit 2; }
[ -d "$packs/misra-cpp" ] || { echo "MISRA queries not found in $packs" >&2; exit 2; }

mkdir -p "$out"
cmake --fresh -S "$root" -B "$out/build" -G Ninja -DFURNACE_BUILD_TESTS=OFF -DFURNACE_BUILD_SIMULATOR=OFF \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null
cmake --build "$out/build" --target clean

codeql database create "$out/db" --language=cpp --overwrite --source-root="$root" \
    --command="cmake --build $out/build" --threads="$threads" >"$out/create.log" 2>&1 \
    || { tail -30 "$out/create.log"; exit 2; }
codeql database analyze "$out/db" "$here/misra-cpp.qls" --additional-packs="$packs" \
    --format=sarif-latest --output="$out/misra.sarif" --threads="$threads" >"$out/analyze.log" 2>&1 \
    || { tail -30 "$out/analyze.log"; exit 2; }

python3 "$here/check_findings.py" "$out/misra.sarif"
