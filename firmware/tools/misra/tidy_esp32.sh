#!/usr/bin/env bash
# Runs clang-tidy on the ESP32 app. Run "run.sh esp32" first, because it does the build.
# Needs ESP-IDF's export.sh, and Espressif's clang: idf_tools.py install esp-clang
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="$root/build/misra/esp32"
tidy="$(ls "${IDF_TOOLS_PATH:-$HOME/.espressif}"/tools/esp-clang/*/esp-clang/bin/clang-tidy 2>/dev/null | tail -1)" || true
[ -n "$tidy" ] || { echo "Espressif's clang-tidy isn't installed: idf_tools.py install esp-clang" >&2; exit 2; }

mkdir -p "$out/tidy"
python3 "$here/our_compile_commands.py" "$out/build/compile_commands.json" "$root/firmware/esp32" --format clang >"$out/tidy/compile_commands.json"
find "$root/firmware/esp32/main" "$root/firmware/esp32/components" -name '*.cpp' -print0 \
    | xargs -0 -P "$(nproc)" -n 1 "$tidy" -p "$out/tidy" --quiet --header-filter='firmware/(esp32|lib/HeatTreatFurnace)/([A-Za-z0-9.]+/)*[A-Za-z0-9]+\.hpp$'
