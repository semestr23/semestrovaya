#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

PYTHON="${PYTHON:-python3}"
"$PYTHON" client-python/main.py --host 127.0.0.1 --port "${PORT:-5555}" --nick Anna &
first=$!
"$PYTHON" client-python/main.py --host 127.0.0.1 --port "${PORT:-5555}" --nick Boris &
second=$!
wait "$first" "$second"
