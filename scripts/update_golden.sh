#!/usr/bin/env bash
# Rewrites one golden test's expected file from its input: scripts/update_golden.sh <name>
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ $# -ne 1 ]]; then
    echo "usage: scripts/update_golden.sh <name>" >&2
    exit 2
fi
cmake --preset debug > /dev/null
cmake --build --preset debug --target "$1_golden_tool"
"build/debug/bin/$1_golden_tool"
echo "Read the new expected file before committing it."
