"""Lists MISRA findings in the shared library, and fails if there are any."""
import argparse
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]

LIBRARY = "firmware/lib/HeatTreatFurnace/"
EXCLUDED = (LIBRARY + "Communication/Generated/",)


def declared_type(physical_location):
    """Returns the source text of a parameter's or return value's type, from the location of its name."""
    region = physical_location["region"]
    lines = (ROOT / physical_location["artifactLocation"]["uri"]).read_text(encoding="utf-8").splitlines()
    before_name = lines[region["startLine"] - 1][:region["startColumn"] - 1]
    without_attributes = re.sub(r"\[\[.*?\]\]", "", before_name)
    return without_attributes.replace("(", ",").rsplit(",", 1)[-1].strip()


def is_false_alias_mismatch(result):
    """CodeQL sometimes reports a type alias mismatch between two declarations that name the same type."""
    if result["ruleId"] != "cpp/misra/type-aliases-declaration":
        return False
    here = declared_type(result["locations"][0]["physicalLocation"])
    other = declared_type(result["relatedLocations"][0]["physicalLocation"])
    return here != "" and here == other


def load_findings(path):
    with open(path, encoding="utf-8") as handle:
        run = json.load(handle)["runs"][0]
    findings = set()
    for result in run["results"]:
        location = result["locations"][0]["physicalLocation"]
        uri = location["artifactLocation"]["uri"]
        if uri.startswith(LIBRARY) and not uri.startswith(EXCLUDED) and not is_false_alias_mismatch(result):
            line = location.get("region", {}).get("startLine", 1)
            message = result["message"]["text"].splitlines()[0]
            findings.add((uri, line, result["ruleId"], message))
    return sorted(findings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sarif")
    findings = load_findings(parser.parse_args().sarif)

    for uri, line, rule, message in findings:
        print(f"{uri}:{line}: {rule}: {message}")
    print(f"{len(findings)} findings")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
