#!/bin/bash
# Descarga de DRSKit (DrumGizmo, CC-BY 4.0) solo lo que usa el plugin: una articulación por pieza
# (los dos crash, como golpes alternos), hasta 8 capas de velocity y hasta 8 golpes por capa,
# con el micro cercano de cada pieza, los overheads y la sala.
# Deja cada golpe en <destino>/Samples/<articulación>/<micro>/<articulación>_vl<capa>_rr<golpe>.flac,
# que es lo que lee KitBuilder.
set -euo pipefail
DEST="${1:-tools/data/drs}"
mkdir -p "$DEST"
python3 -I - "$DEST" <<'EOF'
import collections, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

dest = sys.argv[1]
base = "https://raw.githubusercontent.com/sfzinstruments/DrumGizmo.DRSKit/master"
data = base + "/DrumGizmo/DRSKit"

def fetch(url, out=None):
    args = ["curl", "-sfL", "--retry", "3", url] + (["-o", out] if out else [])
    return subprocess.run(args, check=True, capture_output=out is None).stdout

# Articulación -> micros cercanos (los de sala van en todas)
articulations = {
    "Kdrum_without_contact": ["Kdrum_front", "Kdrum_back"],
    "Snare": ["Snare_top", "Snare_bottom"],
    "Snare_rim": ["Snare_top"],
    "Hihat_closed": ["Hihat"],
    "Hihat_foot": ["Hihat"],
    "Hihat_open": ["Hihat"],
    "Tom1": ["Tom1"],
    "Tom2": ["Tom2"],
    "Tom3": ["Tom3"],
    "Crash_right_shank": [],
    "Ride_tip": ["Ride"],
    "Ride_tip_bell": ["Ride"],
}
merged = {"Crash_left_shank": "Crash_right_shank"}  # el segundo crash, como golpes alternos del primero
room = ["OHL", "OHR", "AmbL", "AmbR"]
maxLayers, maxHits = 8, 8

def groups(art):
    # Golpes agrupados por capa de velocity, de flojo a fuerte, según el mapeo sfz del kit
    g = collections.OrderedDict()
    for line in fetch(f"{data}/Data/region/{art}.txt").decode().splitlines():
        m = re.search(r"lovel=\$v(\d+)l.*?sample=\$instr/(\d+)-", line)
        if m:
            g.setdefault(m.group(1), []).append(int(m.group(2)))
    return list(g.values())

fetch(base + "/LICENSE", os.path.join(dest, "LICENSE"))
jobs = []
for art, mics in articulations.items():
    layers = [[(art, s) for s in hits] for hits in groups(art)]
    for other, target in merged.items():
        if target == art:
            og = groups(other)
            layers = [hits + [(other, s) for s in og[round(i * (len(og) - 1) / max(1, len(layers) - 1))]]
                      for i, hits in enumerate(layers)]
    k = min(len(layers), maxLayers)
    chosen = sorted({round(i * (len(layers) - 1) / (k - 1)) for i in range(k)}) if k > 1 else [len(layers) - 1]
    for li, layer in enumerate(chosen):
        for rr, (src, s) in enumerate(layers[layer][:maxHits]):
            for mic in mics + room:
                out = f"{dest}/Samples/{art}/{mic}/{art}_vl{li + 1}_rr{rr + 1}.flac"
                if not os.path.exists(out):
                    os.makedirs(os.path.dirname(out), exist_ok=True)
                    jobs.append((f"{data}/Samples/{src}/{s}-{src}-{mic}.flac", out))
    print(f"{art}: {len(chosen)} capas", file=sys.stderr)

with ThreadPoolExecutor(16) as pool:
    list(pool.map(lambda j: fetch(*j), jobs))
print(f"{len(jobs)} ficheros descargados en {dest}", file=sys.stderr)
EOF
