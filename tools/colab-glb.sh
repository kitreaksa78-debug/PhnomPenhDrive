#!/bin/sh
# One-line Colab job: Malaysia OSM buildings -> 3D -> .glb download.
#
# In a Google Colab cell run:
#
#   !curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-glb.sh | sh
#
# Pick the area with an environment variable (optional):
#
#   PP_BBOX="3.05,101.60,3.24,101.78"   # south,west,north,east (default: Kuala Lumpur)
#   PP_PLACE=penang|johor|malaysia      # ready-made boxes
#
# The GLB lands in /content/out and the browser asks where to save it.
# Map data: (c) OpenStreetMap contributors, ODbL 1.0.
set -eu

REPO="${PP_REPO:-https://github.com/kitreaksa78-debug/PhnomPenhDrive.git}"
DST="${PP_DIR:-/content/PhnomPenhDrive}"
PBF="${PP_PBF:-/content/malaysia-latest.osm.pbf}"
OUT="${PP_OUT:-/content/out}"
GLB="$OUT/malaysia_3d.glb"

case "${PP_PLACE:-kl}" in
  penang)   BBOX="${PP_BBOX:-5.30,100.26,5.44,100.34}" ;;
  johor)    BBOX="${PP_BBOX:-1.42,103.70,1.56,103.82}" ;;
  malaysia) BBOX="${PP_BBOX:-0.85,101.10,6.75,119.30}" ;;
  *)        BBOX="${PP_BBOX:-3.05,101.60,3.24,101.78}" ;;
esac

S=$(echo "$BBOX" | cut -d, -f1)
W=$(echo "$BBOX" | cut -d, -f2)
N=$(echo "$BBOX" | cut -d, -f3)
E=$(echo "$BBOX" | cut -d, -f4)

echo "[1/4] project"
if [ -d "$DST/.git" ]; then
  git -C "$DST" pull --ff-only || true
else
  git clone --depth 1 "$REPO" "$DST"
fi

echo "[2/4] python tools"
python3 -m pip -q install --upgrade pip || true
python3 -m pip -q install osmium numpy pillow

echo "[3/4] Malaysia OSM (Geofabrik, about 500 MB first time)"
if [ ! -s "$PBF" ]; then
  curl -fL --retry 3 -o "$PBF" \
    https://download.geofabrik.de/asia/malaysia-latest.osm.pbf
fi

echo "[4/4] buildings -> 3D GLB, area $S,$W .. $N,$E"
mkdir -p "$OUT"
python3 "$DST/tools/osm_to_glb.py" --pbf "$PBF" \
  --out "$GLB" \
  --south "$S" --west "$W" --north "$N" --east "$E" \
  --preview "$OUT/malaysia_3d.png"

ls -lh "$GLB" "$OUT/malaysia_3d.png"

PP_GLB="$GLB" python3 - <<'PY' || true
import os
try:
    from google.colab import files
    files.download(os.environ["PP_GLB"])
except Exception as exc:
    print("auto-download did not work, use the Files panel on the left:", exc)
PY

echo "done: $GLB"
