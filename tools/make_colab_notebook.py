#!/usr/bin/env python3
"""Build the Colab notebook (valid nbformat 4 JSON) without hand-escaping."""
import json
import os

CELLS = []


def md(text):
    CELLS.append({"cell_type": "markdown", "metadata": {}, "source": text})


def code(text):
    CELLS.append({
        "cell_type": "code",
        "execution_count": None,
        "metadata": {},
        "outputs": [],
        "source": text,
    })


md("""# Phnom Penh Drive — Colab pipeline

បង្កើតផែនទីភ្នំពេញពិតពី **OpenStreetMap**, បិទ **CC0 PBR** (ឥដ្ឋ/បេតុង/កញ្ចក់/កៅស៊ូ),
**Blender Bake** AO ចូល texture, រួច **build APK** និង ZIP សម្រាប់ទាញយក។

> **ចំណាំច្បាប់:** មិនប្រើ Google Maps tile ទេ។ Google ហាមទាញ tile ធ្វើ game map។
> យើងប្រើ OpenStreetMap (ODbL) ដែលជាផ្លូវត្រឹមត្រូវ។

ដំណើរការតាមលំដាប់៖ រត់ cell មួយម្តងពីលើចុះក្រោម។
Runtime → **Change runtime type → CPU** គឺគ្រប់គ្រាន់ (GPU មិនចាំបាច់)។
""")

code("""#@title 1) ទាញ project ពី GitHub
import os, subprocess

REPO = "https://github.com/kitreaksa78-debug/PhnomPenhDrive.git"
DST = "/content/PhnomPenhDrive"

if not os.path.isdir(DST):
    !git clone --depth 1 "$REPO" "$DST"
%cd $DST
!git pull --ff-only || true
!nvidia-smi -L || echo "no GPU: CPU build is fine"
""")

code("""#@title 2) ដំឡើង Python tools
!apt-get -qq update
!pip -q install osmium pillow numpy
""")

md("""## 3) ទាញ OSM: ផ្លូវ អគារ ស្ពាន ទឹក

ប្រភព: Geofabrik `cambodia-latest.osm.pbf` (© OpenStreetMap contributors, ODbL 1.0).
`tools/import_map.py` កាត់តំបន់ភ្នំពេញទាំងមូល ហើយសរសេរ `assets/map.ppmap`។
ស្ពានត្រូវបានសម្គាល់ដោយ tag `bridge` ។
""")

code("""#@title 4) OSM → map.ppmap + រូបភាពត្រួតពិនិត្យ
import os
PBF = "/content/cambodia-latest.osm.pbf"
if not os.path.exists(PBF):
    !wget -q --show-progress -O $PBF https://download.geofabrik.de/asia/cambodia-latest.osm.pbf

!python3 tools/import_map.py --pbf $PBF \\
  --out app/src/main/assets/map.ppmap \\
  --preview /content/pp_map.png \\
  --south 11.416 --west 104.776 --north 11.664 --east 105.044 \\
  --min-area 20

from IPython.display import Image, display
display(Image("/content/pp_map.png"))
""")

md("""## 5) CC0 PBR models (ឥដ្ឋ បេតុង កញ្ចក់ កៅស៊ូ)

- `tools/fetch_cc0_glb.py` — អគារ/ឡាន CC0 ពី mint.gg
- `tools/fetch_polyhaven.py` — គ្រឿងសង្ហារឹមផ្លូវ CC0 ពី Poly Haven (មាន Normal + Roughness + AO)
- `tools/build_glb_pack.py` — cook ទៅ `.ppmesh`/`.pptex` ដែលទូរស័ព្ទអានផ្ទាល់
""")

code("""#@title 6) ទាញ + cook models
!python3 tools/fetch_cc0_glb.py || echo "cc0 fetch failed"
!python3 tools/fetch_polyhaven.py || echo "polyhaven fetch failed"
!python3 tools/build_glb_pack.py
print("--- manifest.txt ---")
!head -n 15 app/src/main/assets/models/city/manifest.txt
""")

md("""## 7) Blender Bake (ស្រេចចិត្ត)

`tools/blender_bake.py` គណនា AO + ពន្លឺថ្ងៃ រួចដុតចូល base-colour texture នៃម៉ូដែល។
វាដំណើរការតែលើម៉ូដែលតូចៗ (limit) ដើម្បីកុំឲ្យ CPU យូរ។
បើ `bpy` មិនដំឡើងបាន ឬ bake បរាជ័យ cell នេះនឹងរំលង ហើយបន្តទៅ APK។
""")

code("""#@title 8) Blender bake + cook ឡើងវិញ
import glob, os, shutil

RUN_BAKE = True   # ប្តូរជា False ដើម្បីរំលង

if RUN_BAKE:
    try:
        !pip -q install bpy
        !python3 tools/blender_bake.py -- --src assets_src/polyhaven \\
            --out app/src/main/assets/models/baked --limit 24 --samples 12
        baked = glob.glob("app/src/main/assets/models/baked/*.glb")
        for p in baked:
            dst = os.path.join("assets_src/polyhaven", os.path.basename(p))
            if os.path.exists(dst):
                shutil.copy2(p, dst)  # ប្រើម៉ូដែលដែលបាន bake
        print("baked models in use:", len(baked))
        !python3 tools/build_glb_pack.py
    except Exception as exc:
        print("bake skipped:", exc)
""")

md("""## 9) Build APK (Android SDK + NDK)

ដំឡើង JDK 17, Android SDK 34, build-tools 34, NDK 26.3 (~1.2 GB)។
បន្ទាប់មក `build-apk.sh` បង្កើត `build/PhnomPenhDrive.apk`។
""")

code("""#@title 10) ដំឡើង Android tools
import os

!apt-get -qq install -y openjdk-17-jdk-headless unzip zip >/dev/null
os.environ["JAVA_HOME"] = "/usr/lib/jvm/java-17-openjdk-amd64"

SDK = "/content/android-sdk"
CLT = f"{SDK}/cmdline-tools/latest/bin/sdkmanager"
if not os.path.exists(CLT):
    !mkdir -p $SDK/cmdline-tools
    !wget -q -O /tmp/clt.zip https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
    !unzip -q /tmp/clt.zip -d $SDK/cmdline-tools
    !mv $SDK/cmdline-tools/cmdline-tools $SDK/cmdline-tools/latest

os.environ["ANDROID_SDK_ROOT"] = SDK
os.environ["ANDROID_HOME"] = SDK
os.environ["PATH"] = "/usr/lib/jvm/java-17-openjdk-amd64/bin:" + os.environ["PATH"]
!yes | $CLT --sdk_root=$SDK "platforms;android-34" "build-tools;34.0.0" "ndk;26.3.11579264" >/dev/null
!ls $SDK/ndk
""")

code("""#@title 11) Build APK
import os
os.environ["JAVA_HOME"] = "/usr/lib/jvm/java-17-openjdk-amd64"
os.environ["ANDROID_SDK_ROOT"] = "/content/android-sdk"
os.environ["ANDROID_HOME"] = "/content/android-sdk"
os.environ["ANDROID_NDK_HOME"] = "/content/android-sdk/ndk/26.3.11579264"
os.environ["PATH"] = "/usr/lib/jvm/java-17-openjdk-amd64/bin:" + os.environ["PATH"]

!bash build-apk.sh
!ls -lh build/PhnomPenhDrive.apk
""")

md("""## 12) ទាញយក ZIP + APK

- `PhnomPenhDrive.apk` — ហ្គេមដំឡើងលើទូរស័ព្ទ
- `PhnomPenhDrive_game.zip` — source ទាំងមូល (មិនរួមឯកសារទាញយកធំ)
""")

code("""#@title 13) បង្កើត ZIP និងទាញយក
import os, shutil
from google.colab import files

os.makedirs("/content/out", exist_ok=True)
apk = "build/PhnomPenhDrive.apk"
if os.path.exists(apk):
    shutil.copy2(apk, "/content/out/PhnomPenhDrive.apk")

!cd /content && zip -q -r out/PhnomPenhDrive_game.zip PhnomPenhDrive \\
  -x "PhnomPenhDrive/assets_src/*" "PhnomPenhDrive/build/*" "PhnomPenhDrive/.git/*"

!ls -lh /content/out
files.download("/content/out/PhnomPenhDrive.apk")
files.download("/content/out/PhnomPenhDrive_game.zip")
""")


def main():
    nb = {
        "nbformat": 4,
        "nbformat_minor": 5,
        "metadata": {
            "colab": {"provenance": [], "name": "PhnomPenhDrive_Pipeline.ipynb"},
            "kernelspec": {"name": "python3", "display_name": "Python 3"},
            "language_info": {"name": "python"},
        },
        "cells": [],
    }
    for c in CELLS:
        src = c["source"]
        lines = src.splitlines(keepends=True)
        nb["cells"].append({
            "cell_type": c["cell_type"],
            "metadata": c.get("metadata", {}),
            "source": lines,
            **({"execution_count": None, "outputs": []}
               if c["cell_type"] == "code" else {}),
        })
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                       "colab", "PhnomPenhDrive_Pipeline.ipynb")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(nb, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print("wrote", out)


if __name__ == "__main__":
    main()
