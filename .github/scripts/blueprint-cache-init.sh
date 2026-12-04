#!/usr/bin/env bash
# A compiler cache is an optimization, never a build requirement.
set -euo pipefail
launcher=""
remote=false
if command -v sccache >/dev/null 2>&1; then
  export SCCACHE_GHA_ENABLED=true
  export SCCACHE_IGNORE_SERVER_IO_ERROR=1
  if sccache --start-server; then
    launcher=sccache
    remote=true
  else
    echo "::warning::Remote compiler cache unavailable; building directly."
    sccache --stop-server || true
  fi
fi
{
  echo "NX_BLUEPRINT_CACHE_LAUNCHER=$launcher"
  echo "SCCACHE_GHA_ENABLED=$remote"
  echo "SCCACHE_IGNORE_SERVER_IO_ERROR=1"
  if [[ -z "$launcher" ]]; then echo "NX_BLUEPRINT_DISABLE_CACHE=1"; fi
} >> "$GITHUB_ENV"
