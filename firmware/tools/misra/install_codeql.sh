#!/usr/bin/env bash
# Installs CodeQL and the MISRA C++:2023 queries on a GitHub runner. The dev container already has them.
set -euo pipefail

curl -fsSL -o /tmp/codeql.zip https://github.com/github/codeql-cli-binaries/releases/download/v2.23.9/codeql-linux64.zip
curl -fsSL -o /tmp/packs.zip https://github.com/github/codeql-coding-standards/releases/download/v2.63.0/coding-standards-codeql-packs.zip
sha256sum -c - <<'SUMS'
15e935b4e96fb86141d435ec07d4fda8355e1e2152cf5a4b6d9080ae7290a9a5  /tmp/codeql.zip
897f8bfb5a13683ad611fcdd07e4cd2cd96ab3973253c439ea6fc8882b32c8cc  /tmp/packs.zip
SUMS
mkdir -p "$RUNNER_TEMP/packs" "$RUNNER_TEMP/standards/misra-cpp"
unzip -q /tmp/codeql.zip -d "$RUNNER_TEMP"
unzip -q /tmp/packs.zip -d "$RUNNER_TEMP/packs"
tar xzf "$RUNNER_TEMP/packs/misra-cpp-coding-standards.tgz" -C "$RUNNER_TEMP/standards/misra-cpp"
echo "$RUNNER_TEMP/codeql" >> "$GITHUB_PATH"
echo "CODING_STANDARDS_DIR=$RUNNER_TEMP/standards" >> "$GITHUB_ENV"
