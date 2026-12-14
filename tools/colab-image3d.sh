#!/bin/sh
# One-line Colab job: photo -> 3D model -> .glb + web viewer link.
#
# In a Google Colab cell run:
#
#   !curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
#
# The cell asks you to upload a photo, then makes a 3D model from it with
# TripoSR (free, open source, runs on the free Colab GPU), saves
# /content/out/photo_3d.glb, opens a viewer page and prints a clickable link.
#
# Free and with no limit: the TripoSR model is free to download and use
# (MIT licence), the packages are free, there is no account and no API key.
#
# Knobs (optional):
#   PP_IMAGE=/content/a.jpg   # use this photo, skip the upload box
#   PP_IMAGES=2               # number of upload boxes
#   PP_PORT=8000              # viewer port
#   PP_TEXTURE=0              # vertex colours instead of a texture atlas
#   PP_TEX_RES=2048           # texture atlas size in pixels
#   PP_MC_RES=256             # mesh detail (lower = faster, rougher)
#   PP_FG_RATIO=0.85          # how much of the photo the object fills
#   PP_SIZE=1.0               # longest side of the model in metres (0 = keep)
#   PP_UP=z                   # up axis of the TripoSR mesh (z = default, y = keep)
#   PP_NO_RMBG=1              # photo already has a plain background
#   PP_NO_SERVE=1             # no viewer, download only
#   PP_TRY_MCUBES=1           # try to build torchmcubes (slow, can hang)
#   PP_UPLOAD_PORT=8124       # port of the photo upload page
#   PP_UPLOAD_WAIT=600        # seconds to wait for the upload
set -eu

REPO="${PP_REPO:-https://github.com/kitreaksa78-debug/PhnomPenhDrive.git}"
DST="${PP_DIR:-/content/PhnomPenhDrive}"
TSR="${PP_TSR_DIR:-/content/TripoSR}"
OUT="${PP_OUT:-/content/out}"
PORT="${PP_PORT:-8000}"
GLB="$OUT/photo_3d.glb"

echo "[1/5] project"
if [ -d "$DST/.git" ]; then
  git -C "$DST" pull --ff-only || true
else
  git clone --depth 1 "$REPO" "$DST"
fi

echo "[2/5] TripoSR code and python packages"
if [ -d "$TSR/.git" ]; then
  git -C "$TSR" pull --ff-only || true
else
  git clone --depth 1 https://github.com/VAST-AI-Research/TripoSR.git "$TSR"
fi
python3 -m pip -q install --upgrade pip || true
python3 -m pip -q install omegaconf einops trimesh "imageio[ffmpeg]" \
  rembg onnxruntime huggingface_hub xatlas scikit-image moderngl || true
# TripoSR weights are saved with transformers 4.35 layer names; newer
# versions rename the vision layers and the weights will not load.
python3 -m pip -q install "transformers==4.35.0" \
  || python3 -m pip -q install transformers || true
# TripoSR wants torchmcubes for mesh extraction. Building it with pip can take
# many minutes and sometimes hangs, so by default we skip the build and use the
# bundled scikit-image marching cubes (same result, a little slower).
# PP_TRY_MCUBES=1 tries the build with a time limit.
if [ "${PP_TRY_MCUBES:-0}" = "1" ]; then
  timeout 240 python3 -m pip -q install --no-build-isolation \
    "git+https://github.com/tatsy/torchmcubes.git" \
    || echo "torchmcubes did not build, the bundled fallback will be used"
fi
if ! python3 -c "import torchmcubes" >/dev/null 2>&1; then
  mkdir -p "$OUT/mcfb"
  cp "$DST/tools/torchmcubes_fallback.py" "$OUT/mcfb/torchmcubes.py"
  PYTHONPATH="$OUT/mcfb${PYTHONPATH:+:$PYTHONPATH}"
  export PYTHONPATH
  echo "using the bundled scikit-image marching cubes"
fi

echo "[3/5] model weights (free download, about 1.7 GB the first time)"
python3 - <<'PY' || true
from huggingface_hub import snapshot_download
snapshot_download("stabilityai/TripoSR")
print("weights ready")
PY

echo "[4/5] your photo"
mkdir -p "$OUT"
IMG_LIST="$OUT/photos.txt"
UPLOAD_DIR="$OUT/upload"
mkdir -p "$UPLOAD_DIR"
# The Colab upload box does not work in the mobile app, so we serve a small
# upload page and print its link. Open the link on the phone, pick a photo,
# and the job goes on by itself.
if [ -z "${PP_IMAGE:-}" ] && ! ls /content/*.jpg /content/*.jpeg \
     /content/*.png /content/*.webp >/dev/null 2>&1; then
  if [ -n "${PP_UPLOAD_PORT:-}" ]; then
    UP_PORT="$PP_UPLOAD_PORT"
  else
    # a free port, so the page never fights with something else
    UP_PORT=$(python3 -c "import socket;s=socket.socket();\
s.bind(('',0));print(s.getsockname()[1]);s.close()")
  fi
  ( setsid python3 "$DST/tools/colab_photo_server.py" --dir "$UPLOAD_DIR" \
      --port "$UP_PORT" >"$OUT/upload.log" 2>&1 & )
  sleep 2
  PP_PORT="$UP_PORT" python3 - <<'PY' || true
import os
port = int(os.environ["PP_PORT"])
try:
    from google.colab import output
    in_colab = True
except Exception:
    in_colab = False
if not in_colab:
    print("UPLOAD PAGE:", "http://localhost:%d/" % port)
else:
    try:
        print("UPLOAD PAGE - open this on your phone:",
              output.eval_js("google.colab.kernel.proxyPort(%d)" % port))
    except Exception:
        # This shell runs as a child of the notebook, so it cannot ask the
        # page for the real link. A notebook cell can.
        print("UPLOAD PAGE is ready on port %d." % port)
        print("One more step: open a NEW cell, paste this line, run it,")
        print("then open the link it prints on your phone:")
        print("")
        print("  from google.colab import output; "
              "print(output.eval_js('google.colab.kernel.proxyPort(%d)'))"
              % port)
        print("")
PY
  WAIT="${PP_UPLOAD_WAIT:-600}"
  echo "waiting for your photo (up to ${WAIT}s) ..."
  i=0
  while [ "$i" -lt "$WAIT" ]; do
    for f in "$UPLOAD_DIR"/photo.*; do
      [ -f "$f" ] && PP_IMAGE="$f" && break
    done
    [ -n "${PP_IMAGE:-}" ] && break
    sleep 2
    i=$((i + 2))
  done
  if [ -z "${PP_IMAGE:-}" ]; then
    echo "no photo after ${WAIT}s, stop" >&2
    exit 1
  fi
  export PP_IMAGE
fi
python3 "$DST/tools/colab_pick_image.py" "$IMG_LIST"
set --
while IFS= read -r line; do
  [ -n "$line" ] && set -- "$@" "$line"
done < "$IMG_LIST"
[ "$#" -gt 0 ] || { echo "no photo, stop" >&2; exit 1; }

echo "[5/5] photo -> 3D, this takes 1-3 minutes on a GPU"
i=0
while [ "$i" -lt "$#" ]; do
  mkdir -p "$OUT/tsr/$i"
  i=$((i + 1))
done
# A baked texture atlas is what game engines load without extra shaders, so
# it is on by default. PP_TEXTURE=0 keeps vertex colours instead.
# TripoSR's own .glb writer produces a broken file when it bakes a texture
# (it writes OBJ text with a .glb name), so we ask for OBJ and build the GLB
# here: mesh.obj + texture.png -> one .glb.
EXTRA="--bake-texture --texture-resolution ${PP_TEX_RES:-2048}"
FMT=obj
if [ "${PP_TEXTURE:-1}" = "0" ]; then
  EXTRA=""
  FMT=glb
fi
if [ "${PP_NO_RMBG:-0}" = "1" ]; then
  EXTRA="$EXTRA --no-remove-bg"
fi
( cd "$TSR" && python3 run.py "$@" \
    --output-dir "$OUT/tsr" \
    --model-save-format "$FMT" \
    --mc-resolution "${PP_MC_RES:-256}" \
    --foreground-ratio "${PP_FG_RATIO:-0.85}" \
    --device "${PP_DEVICE:-cuda:0}" $EXTRA )

SRC="$OUT/tsr/0/mesh.$FMT"
if [ "$FMT" = "obj" ]; then
  if python3 "$DST/tools/mesh_to_glb.py" "$SRC" "$OUT/tsr/0/texture.png" \
       "$OUT/mesh_textured.glb"; then
    SRC="$OUT/mesh_textured.glb"
  else
    echo "texture pack failed, falling back to a plain mesh"
    python3 - "$SRC" "$OUT/mesh_plain.glb" <<'PY'
import sys, trimesh
mesh = trimesh.load(sys.argv[1], force="mesh", process=False)
mesh.export(sys.argv[2])
print("wrote", sys.argv[2])
PY
    SRC="$OUT/mesh_plain.glb"
  fi
fi

# TripoSR writes the model Z-up, so it would lie on its back in a game. This
# stands it up (--up z), puts it on the ground, centres it and scales it.
python3 "$DST/tools/glb_for_game.py" "$SRC" "$GLB" \
  --size "${PP_SIZE:-1.0}" --up "${PP_UP:-z}"
ls -lh "$GLB"

if [ -f "$DST/tools/glb_viewer.html" ]; then
  cp "$DST/tools/glb_viewer.html" "$OUT/index.html"
  cp "$GLB" "$OUT/model.glb"
  if [ "${PP_NO_SERVE:-0}" != "1" ]; then
    if ! curl -fsS "http://127.0.0.1:$PORT/" >/dev/null 2>&1; then
      ( cd "$OUT" && setsid python3 -m http.server "$PORT" --bind 127.0.0.1 \
          >/dev/null 2>&1 & ) || true
    fi
    sleep 2
  else
    echo "viewer skipped (PP_NO_SERVE=1), the file is $GLB"
  fi
  [ "${PP_NO_SERVE:-0}" = "1" ] || PP_PORT="$PORT" python3 - <<'PY' || true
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
