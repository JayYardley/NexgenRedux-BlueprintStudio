#!/usr/bin/env bash
# Preserve genuine compiler failures. Retry identical work directly only for
# diagnosed cache infrastructure errors, keeping existing compiler settings.
set -euo pipefail
mode="${1:?cmake or document}"
shift
case "$mode" in
  cmake) command=(cmake --build build "$@") ;;
  document) command=(bash .github/scripts/build-blueprint-document.sh "$@") ;;
  *) echo "Unknown build mode: $mode" >&2; exit 2 ;;
esac
log="$(mktemp)"
trap 'rm -f "$log"' EXIT
set +e
"${command[@]}" 2>&1 | tee "$log"
result=${PIPESTATUS[0]}
set -e
if (( result == 0 )); then exit 0; fi
if ! grep -Eiq 'sccache: error:|cache storage failed|ServerBusy|Egress is over the account limit' "$log"; then exit "$result"; fi
echo "::warning::Compiler cache failed; retrying the same build without the cache."
export NX_BLUEPRINT_DISABLE_CACHE=1
export SCCACHE_GHA_ENABLED=false
if [[ -n "${GITHUB_ENV:-}" ]]; then
  printf '%s\n' 'NX_BLUEPRINT_DISABLE_CACHE=1' 'SCCACHE_GHA_ENABLED=false' >> "$GITHUB_ENV"
fi
if [[ "$mode" == cmake ]]; then
  cmake -S engine -B build -DCMAKE_C_COMPILER_LAUNCHER:STRING= -DCMAKE_CXX_COMPILER_LAUNCHER:STRING=
fi
"${command[@]}"
