"""Run the file store test on emulated ESP32-S3s, cutting the power at random moments and restarting from the same flash

Usage: power_cuts.py <merged flash image> [boards] [cuts for each board]
"""
import random
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

START_TIMEOUT = 60
SMALLEST_STACK_LEFT = 1024
CRASHES = ("FAIL", "Guru", "***ERROR***", "assert failed", "abort()")


def run_board(image: bytes, folder: Path, board: int, cuts: int) -> list[str]:
    choose = random.Random(board)
    flash = folder / f"flash{board}.bin"
    flash.write_bytes(image)
    last = {"REPLACED": 0, "APPENDED": 0}
    problems = []
    least = sys.maxsize
    for cut in range(cuts):
        log = folder / f"board{board}-{cut}.log"
        log.touch()
        qemu = subprocess.Popen(
            ["qemu-system-xtensa", "-M", "esp32s3", "-display", "none", "-monitor", "none", "-serial", f"file:{log}",
             "-drive", f"file={flash},if=mtd,format=raw"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.monotonic() + START_TIMEOUT
        while not re.search(rb"FOUND-APPENDED|Rebooting", log.read_bytes()) and time.monotonic() < end and qemu.poll() is None:
            time.sleep(0.05)
        time.sleep(choose.uniform(0.05, 1.5))
        qemu.kill()
        qemu.wait()

        text = log.read_text(errors="replace")
        problems += [f"board {board}, start {cut + 1}: {line}" for line in text.splitlines() if any(crash in line for crash in CRASHES)]
        stack = [int(left) for left in re.findall(r"^STACK-LEFT (\d+)", text, re.M)]
        least = min([least, *stack])
        if cut == 0 and "CHECKED failures=0" not in text:
            problems.append(f"board {board}: the checks didn't finish")
        for name, number in last.items():
            found = re.search(rf"^FOUND-{name} (-?\d+)", text, re.M)
            # The write that was cut off may or may not have finished
            if not found or int(found[1]) not in (number, number + 1):
                problems.append(f"board {board}, start {cut + 1}: {name} was {number}, found {found and found[1]}")
            done = re.findall(rf"^{name} (\d+)\r?$", text, re.M)
            last[name] = int(done[-1]) if done else int(found[1]) if found else number
    if least < SMALLEST_STACK_LEFT:
        problems.append(f"board {board}: only {least} bytes of stack left")
    print(f"board {board}: {cuts} power cuts, {least} bytes of stack left, {last['REPLACED']} files replaced, {last['APPENDED']} lines added", flush=True)
    return problems


def main() -> int:
    image = Path(sys.argv[1]).read_bytes()
    boards = int(sys.argv[2]) if len(sys.argv) > 2 else 6
    cuts = int(sys.argv[3]) if len(sys.argv) > 3 else 10
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(boards) as pool:
        results = pool.map(lambda board: run_board(image, Path(folder), board, cuts), range(boards))
        problems = [problem for result in results for problem in result]
    print("\n".join(problems) if problems else "All passed")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
