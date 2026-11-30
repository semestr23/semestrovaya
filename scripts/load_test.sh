#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

exec "${PYTHON:-python3}" scripts/load_test.py "$@"
