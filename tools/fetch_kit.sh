#!/bin/bash
# Descarga del kit Big Rusty Drums (Karoryfer, CC0) solo las articulaciones que usa el plugin:
# hasta 8 capas de velocity repartidas y todos los round robins (hasta 4), todos los micros de cada pieza.
set -euo pipefail
DEST="${1:-tools/data/brd}"
BASE="https://raw.githubusercontent.com/sfzinstruments/karoryfer.big-rusty-drums/main"
mkdir -p "$DEST"
[ -f "$DEST/tree.json" ] || curl -sf "https://api.github.com/repos/sfzinstruments/karoryfer.big-rusty-drums/git/trees/HEAD?recursive=1" -o "$DEST/tree.json"
curl -sf "$BASE/LICENSE" -o "$DEST/LICENSE"

DIRS="kick_24/kick snare_14/center snare_14/sidestick hihat_14/cl hihat_14/chik hihat_14/open tom_14/center tom_15/center tom_18/center crash_17/cr ride_22/rd ride_22/bl"
PATHS=$(grep '"path": "Samples/' "$DEST/tree.json" | sed 's/.*"path": "//; s/",//' | grep '\.flac$')

for d in $DIRS; do
  files=$(echo "$PATHS" | grep "^Samples/$d/[^/]*/[^/]*\.flac$" || true)
  n=$(echo "$files" | grep -oE '_vl[0-9]+_' | sort -u | wc -l | tr -d ' ')
  # capas elegidas: hasta 8 repartidas entre 1 y n
  layers=$(awk -v n="$n" 'BEGIN{ k=(n<8)?n:8; for(i=0;i<k;i++){ v=(k==1)?n:int(1+i*(n-1)/(k-1)+0.5); printf "%d ", v } }')
  for l in $layers; do
    for f in $(echo "$files" | grep -E "_vl${l}_rr[1-4]\.flac$"); do
      out="$DEST/$f"
      [ -f "$out" ] && continue
      mkdir -p "$(dirname "$out")"
      curl -sf "$BASE/$f" -o "$out"
    done
  done
  echo "$d: $n capas -> $layers"
done
