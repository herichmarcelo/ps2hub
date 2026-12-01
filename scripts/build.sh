#!/bin/sh
set -e
cd "$(dirname "$0")/.."
TARGET="${1:-debug}"
shift 2>/dev/null || true
docker run --rm -v "$PWD:/src" -w /src ps2hub-builder make "$TARGET" "$@"
