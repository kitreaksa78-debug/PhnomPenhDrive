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
# At the end the job starts a 3D viewer and prints a clickable link to it.
#
# Everything is free and has no limit: OSM data, free Python packages, free
# viewer. No account, no API key, no paid model.
#
# Map data: (c) OpenStreetMap contributors, ODbL 1.0.
set -eu

REPO="${PP_REPO:-https://github.com/kitreaksa78-debug/PhnomPenhDrive.git}"
DST="${PP_DIR:-/content/PhnomPenhDrive}"
PBF="${PP_PBF:-/content/malaysia-latest.osm.pbf}"
OUT="${PP_OUT:-/content/out}"
GLB="$OUT/malaysia_3d.glb"
PORT="${PP_PORT:-8000}"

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

echo "[1/5] project"
if [ -d "$DST/.git" ]; then
  git -C "$DST" pull --ff-only || true
else
  git clone --depth 1 "$REPO" "$DST"
fi

echo "[2/5] python tools"
python3 -m pip -q install --upgrade pip || true
python3 -m pip -q install osmium numpy pillow

echo "[3/5] Malaysia OSM (Geofabrik, about 500 MB first time)"
if [ ! -s "$PBF" ]; then
  curl -fL --retry 3 -o "$PBF" \
    https://download.geofabrik.de/asia/malaysia-latest.osm.pbf
fi

echo "[4/5] buildings -> 3D GLB, area $S,$W .. $N,$E"
mkdir -p "$OUT"
python3 "$DST/tools/osm_to_glb.py" --pbf "$PBF" \
  --out "$GLB" \
  --south "$S" --west "$W" --north "$N" --east "$E" \
  --preview "$OUT/malaysia_3d.png"

ls -lh "$GLB" "$OUT/malaysia_3d.png"

echo "[5/5] 3D viewer on port $PORT"
if [ -f "$DST/tools/glb_viewer.html" ]; then
  cp "$DST/tools/glb_viewer.html" "$OUT/index.html"
  cp "$GLB" "$OUT/model.glb"
  if [ "${PP_NO_SERVE:-0}" != "1" ]; then
    if ! curl -fsS "http://127.0.0.1:$PORT/" >/dev/null 2>&1; then
      ( cd "$OUT" && setsid python3 -m http.server "$PORT" --bind 127.0.0.1 \
          >/dev/null 2>&1 & ) || true
    fi
    sleep 2
  fi
  PP_PORT="$PORT" python3 - <<'PY' || true
import os
port = int(os.environ["PP_PORT"])
try:
    from google.colab import output
    url = output.eval_js("google.colab.kernel.proxyPort(%d)" % port)
except Exception:
    url = "http://localhost:%d/" % port
print("")
print("CLICK HERE TO SEE THE 3D MODEL:", url)
print("")
PY
else
  echo "viewer page not in the repo yet, skip the web viewer"
fi

PP_GLB="$GLB" python3 - <<'PY' || true
import os
try:
    from google.colab import files
    files.download(os.environ["PP_GLB"])
except Exception as exc:
    print("auto-download did not work, use the Files panel on the left:", exc)
PY

echo "done: $GLB"
