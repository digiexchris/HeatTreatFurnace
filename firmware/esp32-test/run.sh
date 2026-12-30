#!/bin/bash
# Test the ESP32-only code on emulated ESP32-S3s. Needs ESP-IDF's export.sh, and its QEMU: idf_tools.py install qemu-xtensa
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
build=${1:-$here/../../build/esp32-test}
idf.py -C "$here" -B "$build" -D SDKCONFIG="$build/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$here/../esp32/sdkconfig.defaults;$here/sdkconfig.defaults" build
(cd "$build" && python -m esptool --chip esp32s3 merge_bin --fill-flash-size 4MB -o flash.bin @flash_args)
python "$here/../tools/check_interrupts.py" "$build/esp32_test.elf"
[ -n "${BUILD_ONLY:-}" ] || python "$here/power_cuts.py" "$build/flash.bin"
