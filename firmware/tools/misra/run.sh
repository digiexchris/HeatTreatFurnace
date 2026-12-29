#!/usr/bin/env bash
# Checks our firmware against MISRA C++:2023 and fails on any finding.
# Usage: run.sh [library|esp32]...   Checks both by default. esp32 needs ESP-IDF's export.sh first.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
packs="${CODING_STANDARDS_DIR:-/opt/codeql-coding-standards}"
threads="${CODEQL_THREADS:-$(nproc)}"

command -v codeql >/dev/null || { echo "codeql is not on PATH; use the dev container" >&2; exit 2; }
[ -d "$packs/misra-cpp" ] || { echo "MISRA queries not found in $packs" >&2; exit 2; }

# Arguments: name, folder to report on, command that compiles it
check()
{
    local out="$root/build/misra/$1"
    codeql database create "$out/db" --language=cpp --overwrite --source-root="$root" \
        --command="$3" --threads="$threads" >"$out/create.log" 2>&1 \
        || { tail -30 "$out/create.log"; exit 2; }
    codeql database analyze "$out/db" "$here/misra-cpp.qls" --additional-packs="$packs" \
        --format=sarif-latest --output="$out/misra.sarif" --threads="$threads" >"$out/analyze.log" 2>&1 \
        || { tail -30 "$out/analyze.log"; exit 2; }
    python3 "$here/check_findings.py" "$out/misra.sarif" "$2"
}

check_library()
{
    local build="$root/build/misra/library/build"
    mkdir -p "$build"
    cmake --fresh -S "$root" -B "$build" -G Ninja -DFURNACE_BUILD_TESTS=OFF -DFURNACE_BUILD_SIMULATOR=OFF \
        -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null
    cmake --build "$build" --target clean
    check library firmware/lib/HeatTreatFurnace/ "cmake --build $build"
}

check_esp32()
{
    command -v idf.py >/dev/null || { echo "Run ESP-IDF's export.sh first" >&2; exit 2; }
    local out="$root/build/misra/esp32"
    mkdir -p "$out"
    idf.py -C "$root/firmware/esp32" -B "$out/build" -D SDKCONFIG="$out/build/sdkconfig" build >"$out/build.log" 2>&1 \
        || { tail -30 "$out/build.log"; exit 2; }
    # Only our own files are compiled again for CodeQL, not ESP-IDF
    python3 "$here/our_compile_commands.py" "$out/build/compile_commands.json" "$root/firmware/esp32" --format shell >"$out/compile.sh"
    check esp32 firmware/esp32/ "bash -e $out/compile.sh"
}

[ $# -gt 0 ] || set -- library esp32
failed=0
for target in "$@"; do
    case "$target" in
        library|esp32) ("check_$target") || failed=1 ;;
        *) echo "Unknown target: $target" >&2; exit 2 ;;
    esac
done
exit "$failed"
