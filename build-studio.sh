#!/usr/bin/env bash
# Build Blueprint Studio on Linux or macOS.  Usage: ./build-studio.sh [--run]
set -euo pipefail
cd "$(dirname "$0")"
case "${1:-}" in ""|--run) ;; *) echo "Usage: $0 [--run]" >&2; exit 2;; esac
command -v cmake >/dev/null || { echo "CMake 3.21 or newer is needed." >&2; exit 1; }
if [[ ! -d NexgenRedux-Media/media/showcase || ! -d engine/third_party/angelscript ]]; then
  echo "Fetching required submodules..."
  git submodule update --init engine/third_party NexgenRedux-Media
fi
cmake -S engine -B build-studio-local -DCMAKE_BUILD_TYPE=Release
cmake --build build-studio-local --config Release --target blueprint_studio --parallel
studio=$(find build-studio-local -type f -name nexgen-blueprint-studio | head -n 1)
[[ -n $studio ]] || { echo "Build finished but the Studio executable was not found." >&2; exit 1; }
echo "Built: $studio"
if [[ "${1:-}" == --run ]]; then exec "$studio"; fi
