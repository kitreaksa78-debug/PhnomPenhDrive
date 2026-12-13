#!/usr/bin/env bash
# Full Colab pipeline, started by tools/colab-start.sh.
#
#   OSM (roads, buildings, bridges) -> map.ppmap
#   CC0 PBR models (mint.gg + Poly Haven) -> cooked .ppmesh
#   Android SDK + NDK -> build-apk.sh -> PhnomPenhDrive.apk
#   ZIP of the source -> /content/out
#
# Map data: (c) OpenStreetMap contributors, ODbL 1.0.
set -euo pipefail
trap 'echo "STOPPED: line $LINENO returned an error. Copy the lines above." >&2' ERR

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
echo "project: $ROOT"

# ---------------------------------------------------------------- 1. python --
echo "[1/6] Python tools"
python3 -m pip -q install --upgrade pip || true
python3 -m pip -q install osmium pillow numpy rasterio


# ------------------------------------------------------------------- 2. OSM --
echo "[2/6] OpenStreetMap extract -> map.ppmap"
# PP_LIVE=1 pulls the map as it is right now from the OSM editor endpoint, so
# buildings drawn in iD today are in the APK. Otherwise the Geofabrik pbf is
# used (one day old, faster to download for a big area).
if [ "${PP_LIVE:-0}" = "1" ]; then
  echo "  live mode: api.openstreetmap.org (current map data)"
  python3 tools/fetch_live_area.py --out /content/live.osm \
    --south 11.416 --west 104.776 --north 11.664 --east 105.044
  python3 tools/import_map.py --pbf /content/live.osm \
    --out app/src/main/assets/map.ppmap \
    --preview /content/pp_map.png \
    --south 11.416 --west 104.776 --north 11.664 --east 105.044 \
    --min-area 20
else
  PBF=/content/cambodia-latest.osm.pbf
  if [ ! -s "$PBF" ]; then
    wget -q --show-progress -O "$PBF" \
      https://download.geofabrik.de/asia/cambodia-latest.osm.pbf
  fi
  python3 tools/import_map.py --pbf "$PBF" \
    --out app/src/main/assets/map.ppmap \
    --preview /content/pp_map.png \
    --south 11.416 --west 104.776 --north 11.664 --east 105.044 \
    --min-area 20
fi

# Trees from Sentinel-2: the engine scatters them where the satellite sees
# plants, so parks and gardens get trees like the real city. Optional: the
# build continues without veg.bin.
echo "[2b/6] Sentinel-2 vegetation grid -> veg.bin"
python3 tools/fetch_sentinel.py --out app/src/main/assets/veg.bin \
  || echo "warning: Sentinel-2 fetch failed, trees stay on the roads only" >&2

# ---------------------------------------------------------------- 3. models --
echo "[3/6] CC0 PBR models (mint.gg + Poly Haven)"
python3 tools/fetch_cc0_glb.py || echo "warning: CC0 fetch failed, using cache" >&2
python3 tools/fetch_polyhaven.py || echo "warning: Poly Haven fetch failed, using cache" >&2
python3 tools/build_glb_pack.py || echo "warning: cook failed, using committed models" >&2
test -s app/src/main/assets/models/city/manifest.txt

# ------------------------------------------------------------ 4. Android SDK --
echo "[4/6] Android SDK + NDK"
# Colab already has Java; only install it when javac is absent.
if ! command -v javac >/dev/null 2>&1; then
  echo "installing JDK"
  ( apt-get -qq update && apt-get -qq install -y openjdk-17-jdk-headless ) >/dev/null 2>&1 \
    || apt-get -qq install -y default-jdk-headless >/dev/null 2>&1 || true
fi
if ! command -v javac >/dev/null 2>&1; then
  for jd in /usr/lib/jvm/*/bin; do
    [ -x "$jd/javac" ] && export PATH="$jd:$PATH"
  done
fi
command -v javac >/dev/null 2>&1 || { echo "ERROR: no javac. Report this line." >&2; exit 1; }
export JAVA_HOME="$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")"
export PATH="$JAVA_HOME/bin:$PATH"
echo "java: $JAVA_HOME"

SDK=/content/android-sdk
CLT="$SDK/cmdline-tools/latest/bin/sdkmanager"
if [ ! -x "$CLT" ]; then
  mkdir -p "$SDK/cmdline-tools"
  wget -q -O /tmp/clt.zip \
    https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
  unzip -q -o /tmp/clt.zip -d "$SDK/cmdline-tools"
  if [ -d "$SDK/cmdline-tools/cmdline-tools" ]; then
    mv "$SDK/cmdline-tools/cmdline-tools" "$SDK/cmdline-tools/latest"
  fi
fi
export ANDROID_SDK_ROOT="$SDK"
export ANDROID_HOME="$SDK"
# `yes |` exits with SIGPIPE, so the pipe must not trip `set -o pipefail`.
( yes | "$CLT" --sdk_root="$SDK" \
    "platforms;android-34" "build-tools;34.0.0" "ndk;26.3.11579264" >/dev/null ) || true
for need in "$SDK/platforms/android-34/android.jar" "$SDK/build-tools/34.0.0/aapt2" \
            "$SDK/ndk/26.3.11579264/toolchains/llvm/prebuilt/linux-x86_64/bin/clang++"; do
  [ -e "$need" ] || { echo "ERROR: SDK part missing: $need" >&2; exit 1; }
done
export ANDROID_NDK_HOME="$SDK/ndk/26.3.11579264"
echo "sdk: $SDK"

# -------------------------------------------------------------------- 5. APK --
echo "[5/6] Build APK"
bash build-apk.sh
test -s build/PhnomPenhDrive.apk

# --------------------------------------------------------- 6. zip + download --
echo "[6/6] Package and download"
OUT=/content/out
mkdir -p "$OUT"
cp build/PhnomPenhDrive.apk "$OUT/PhnomPenhDrive.apk"
( cd /content && zip -q -r out/PhnomPenhDrive_game.zip PhnomPenhDrive \
    -x "PhnomPenhDrive/assets_src/*" "PhnomPenhDrive/build/*" "PhnomPenhDrive/.git/*" )
ls -lh "$OUT"

# A public link, so the phone can download the APK without a Google login.
echo "uploading the APK so you get a link (about 600 MB)..."
LINK=$(curl -sS -m 2400 -F "reqtype=fileupload" -F "time=72h" \
  -F "fileToUpload=@$OUT/PhnomPenhDrive.apk" \
  https://litterbox.catbox.moe/resources/internals/api.php 2>/dev/null || true)
case "$LINK" in
  https://*) echo "APK LINK (works 72 hours): $LINK" ;;
  *) echo "no public link this time. Open the Files panel on the left and download: $OUT" ;;
esac

python3 - <<'PY' || true
try:
    from google.colab import files
    for p in ("/content/out/PhnomPenhDrive.apk",
              "/content/out/PhnomPenhDrive_game.zip"):
        files.download(p)
except Exception as exc:
    print("auto-download did not work, use the Colab file browser:", exc)
PY

echo "done: /content/out/PhnomPenhDrive.apk and /content/out/PhnomPenhDrive_game.zip"
