#!/usr/bin/env bash
# The fork's root README is Studio-owned. The upstream README follows the
# upstream commit actually included in this branch, not unrelated newer work.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
mode="${1:---check}"
case "$mode" in --sync|--check) ;; *) echo "Usage: $0 [--check|--sync]" >&2; exit 2;; esac
canonical=docs/blueprint-studio/README.md
test -s "$canonical"
grep -Fq 'BLUEPRINT_STUDIO_README' "$canonical"
python3 - "$canonical" <<'PY'
import re
import sys
from pathlib import Path

text = Path(sys.argv[1]).read_text(encoding="utf-8")
for number, line in enumerate(text.splitlines(), 1):
    if re.search(r"(?<!Nexgen )\bRedux\b", line):
        sys.exit(f"{sys.argv[1]}:{number}: use the full product name Nexgen Redux.")
PY
for asset in hero workspaces vision; do
  test -s "docs/blueprint-studio/art/$asset.webp"
done
git fetch --no-tags https://github.com/Team-Resurgent/NexgenRedux.git refs/heads/main
upstream_revision=$(git merge-base HEAD FETCH_HEAD)
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
git show "$upstream_revision:README.md" > "$tmp"
if [[ "$mode" == --sync ]]; then
  cp "$canonical" README.md
  cp "$tmp" README-UPSTREAM.md
else
  cmp -s "$canonical" README.md || { echo "Studio README differs from its canonical copy. Resolve the merge using the Studio version and run --sync." >&2; exit 1; }
  cmp -s "$tmp" README-UPSTREAM.md || { echo "Upstream README archive is stale. Run --sync." >&2; exit 1; }
fi
echo "Studio README protected; upstream README matches $upstream_revision."
