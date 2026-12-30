"""Check that the SSR's and the current sensor's interrupts never use the flash, which can't be read while it's being written

Usage: check_interrupts.py <app.elf>   Needs ESP-IDF's export.sh. Follows every call from each interrupt it finds in the app.
"""
import re
import subprocess
import sys

INTERRUPTS = ("Esp32::SsrDriver::PrivOnAlarm(", "Esp32::CurrentSensor::PrivOnSamples(")
FLASH = (range(0x42000000, 0x44000000), range(0x3C000000, 0x3E000000))  # The ESP32-S3's code and constants
# ESP-IDF's own, made for interrupts. They only use the flash for messages about a bug, so they aren't followed
TRUSTED = {"gpio_set_level", "xPortEnterCriticalTimeout", "vPortExitCritical"}


def main() -> int:
    text = subprocess.run(["xtensa-esp32s3-elf-objdump", "-dC", "--no-show-raw-insn", sys.argv[1]],
                          check=True, capture_output=True, text=True).stdout
    functions, names = {}, {}
    for match in re.finditer(r"^([0-9a-f]{8}) <(.+)>:\n((?:.+\n)*)", text, re.M):
        functions[int(match[1], 16)] = match[3]
        names[int(match[1], 16)] = match[2]

    starts = [address for address, name in names.items() if name.startswith(INTERRUPTS)]
    waiting, seen, problems = list(starts), set(starts), []
    while waiting:
        address = waiting.pop()
        name = names[address]
        if any(address in area for area in FLASH):
            problems.append(f"{name} is in flash")
        if name in TRUSTED:
            continue
        # A direct call or jump, or an address loaded from memory
        for found in re.finditer(r"\t(?:call\d+|j)\t([0-9a-f]+) |\tl32r\t.*?\(([0-9a-f]+)", functions[address]):
            target = int(found[1] or found[2], 16)
            if any(target in area for area in FLASH):
                problems.append(f"{name} uses {names.get(target, hex(target))}, which is in flash")
            elif target in names and target not in seen:
                seen.add(target)
                waiting.append(target)

    print("\n".join(sorted(set(problems))) or f"{len(starts)} interrupts and the {len(seen) - len(starts)} functions they use stay out of flash")
    return 1 if problems or not starts else 0


if __name__ == "__main__":
    sys.exit(main())
