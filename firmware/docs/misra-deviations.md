# MISRA C++:2023 Checking and Deviations

The shared library, `firmware/lib/HeatTreatFurnace`, is checked against MISRA C++:2023. Describe it as "checked with deviations", not "compliant". Generated code, the ETL, fmt, FlatBuffers, the simulator, tests, and ESP32 app are out of scope.

## Running the check

In the dev container:

```bash
firmware/tools/misra/run.sh
```

It fails on any finding. Fix it rather than adding a deviation.

One CodeQL false positive is filtered out in `check_findings.py`: a type alias mismatch (rule 6.9.1) between two declarations that name the same type. It comes and goes between runs on `etl::string_view` parameters and return values. Real mismatches are still reported.

## Tools

- **CodeQL 2.23.9** with GitHub's coding standards queries 2.63.0. The two versions must be changed together
- **clang-tidy**, configured in `.clang-tidy`
- **Compiler warnings**, treated as errors with clang

## Deviations

| Rule | Deviation | Reason |
|---|---|---|
| 4.1.1 (required) | C++23 is allowed. The rule requires C++17 | Project decision. Features newer than C++17 aren't covered by the rules, so they need manual review |

## Not fully checked

| Rule | Gap |
|---|---|
| 8.7.1 | The CodeQL query never finishes if any code, including vendor headers, adds to a pointer in a loop: it follows the offset round the loop without a limit. clang-tidy bans all pointer arithmetic and variable indexing of plain arrays in our code instead |
| Rules marked audit or disabled by default in the query pack | Not run |
