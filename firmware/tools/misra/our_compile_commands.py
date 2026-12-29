"""Picks out the commands that compile our own C++ files in an ESP-IDF build, for the tools that check them."""
import argparse
import json
import pathlib
import shlex
import subprocess
import sys

GCC_ONLY = {"-fno-tree-switch-conversion", "-fstrict-volatile-bitfields", "-mdisable-hardware-atomics", "-mlongcalls",
            "-fno-shrink-wrap", "-Wno-old-style-declaration"}


def gcc_include_folders(compiler):
    """The C++ library's headers belong to GCC, and clang doesn't find them by itself."""
    text = subprocess.run([compiler, "-E", "-x", "c++", "-v", "/dev/null"], capture_output=True, text=True, check=True).stderr
    listed = text.split("#include <...> search starts here:")[1].split("End of search list.")[0]
    return [str(pathlib.Path(line.strip()).resolve()) for line in listed.splitlines() if line.strip()]


def expand(arguments, directory):
    """Replaces each @file with the arguments inside it."""
    for argument in arguments:
        if argument.startswith("@"):
            yield from expand(shlex.split((pathlib.Path(directory) / argument[1:]).read_text(encoding="utf-8")), directory)
        else:
            yield argument


def for_clang(arguments, directory):
    # GCC's own headers, such as stddef.h, would clash with clang's
    folders = [folder for folder in gcc_include_folders(arguments[0]) if "/lib/gcc/" not in folder]
    kept = [argument for argument in expand(arguments[1:], directory) if argument not in GCC_ONLY]
    target = ["--target=xtensa-esp-elf", "-mcpu=esp32s3", "-nostdinc++", "-Wno-unknown-warning-option",
              "-DFMT_USE_BITINT=0"]  # clang has no _BitInt for this chip
    return ["clang++", *target, *kept, *(part for folder in folders for part in ("-isystem", folder))]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compile_commands", type=pathlib.Path)
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--format", choices=["shell", "clang"], required=True,
                        help="shell: a script that runs them. clang: a compile_commands.json that clang understands")
    args = parser.parse_args()

    entries = []
    for entry in json.loads(args.compile_commands.read_text(encoding="utf-8")):
        file = pathlib.Path(entry["file"]).resolve()
        if file.suffix == ".cpp" and args.folder.resolve() in file.parents and "managed_components" not in file.parts:
            arguments = shlex.split(entry["command"])
            if pathlib.Path(arguments[0]).name == "ccache":  # CodeQL doesn't see compilers that ccache starts
                arguments = arguments[1:]
            entries.append({"directory": entry["directory"], "file": str(file), "arguments": arguments})
    if not entries:
        sys.exit("No source files found to check")

    if args.format == "clang":
        for entry in entries:
            entry["arguments"] = for_clang(entry["arguments"], entry["directory"])
        print(json.dumps(entries, indent=1))
    else:
        for entry in entries:
            print(f"cd {shlex.quote(entry['directory'])} && {shlex.join(entry['arguments'])}")


if __name__ == "__main__":
    main()
