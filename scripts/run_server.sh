#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

if [ ! -x "build/server/risk_server" ]; then
    echo "Build the project first: cmake -S . -B build && cmake --build build" >&2
    exit 1
fi

exec ./build/server/risk_server --port "${PORT:-5555}" "$@"
