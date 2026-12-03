#!/usr/bin/env bash
# Brings this repository up to date with the port itself: src/ (this repository's
# own src/web kept, since the port does not have it) and data/.
set -euo pipefail

PORT="${1:-$HOME/Documents/github/conceptsforsher/unciv.cpp}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"

if [ ! -d "$PORT/src" ]; then
  echo "no port at $PORT" >&2
  exit 1
fi

rsync -a --delete --exclude='web/' "$PORT/src/" "$HERE/src/"
rsync -a --delete "$PORT/data/" "$HERE/data/"
echo "synced from $PORT"
echo "  now run: git diff --stat"
