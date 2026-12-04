#!/usr/bin/env bash
# Shared document compile: per-translation-unit caching, identical strict warnings.
set -euo pipefail
mode="${1:?quick or sanitizer}"
out="${2:?output executable}"
case "$mode" in
  quick) extra=(-O1) ;;
  sanitizer) extra=(-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie) ;;
  *) echo "Unknown mode: $mode" >&2; exit 2 ;;
esac
compiler=(g++)
if [[ "${NX_BLUEPRINT_DISABLE_CACHE:-0}" != 1 ]] && command -v sccache >/dev/null 2>&1; then compiler=(sccache g++); fi
flags=(-std=c++20 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -Iengine "${extra[@]}")
sources=(engine/tests/main.cpp engine/tests/test_blueprint_document.cpp
  engine/tools/blueprint/native_document.cpp engine/tools/blueprint/native_compile.cpp
  engine/tools/blueprint/native_import.cpp engine/base/json_tree.cpp engine/base/json_value.cpp
  engine/base/memory.cpp engine/base/log.cpp engine/base/math.cpp)
objdir="$(mktemp -d)"
trap 'rm -rf "$objdir"' EXIT
objects=()
pids=()
for source in "${sources[@]}"; do
  obj="$objdir/${source##*/}.o"
  objects+=("$obj")
  "${compiler[@]}" "${flags[@]}" -c "$source" -o "$obj" &
  pids+=("$!")
  if (( ${#pids[@]} >= 4 )); then
    for pid in "${pids[@]}"; do wait "$pid"; done
    pids=()
  fi
done
for pid in "${pids[@]}"; do wait "$pid"; done
link=()
if [[ "$mode" == sanitizer ]]; then link=(-fsanitize=address,undefined -no-pie); fi
g++ "${objects[@]}" "${link[@]}" -o "$out"
