#!/usr/bin/env bash
# Download the Cesium for Unreal plugin for one engine version.
# Usage: bash unreal/fetch_cesium_plugin.sh 56   (56 = UE 5.6, 57, 58)
set -euo pipefail

VER="${1:-56}"
VERSION="v2.32.0"
BASE="https://github.com/CesiumGS/cesium-unreal/releases/download/${VERSION}"
ZIP="CesiumForUnreal-${VER}-${VERSION}.zip"

case "$VER" in
  56|57|58) ;;
  *) echo "usage: $0 56|57|58" >&2; exit 2 ;;
esac

HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="$HERE/PhnomPenhDrive/Plugins"
mkdir -p "$DEST"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "downloading $ZIP"
curl -fL --progress-bar -o "$TMP/$ZIP" "$BASE/$ZIP"

rm -rf "$DEST/CesiumForUnreal"
unzip -q "$TMP/$ZIP" -d "$DEST"
echo "plugin installed at $DEST/CesiumForUnreal"
echo "open unreal/PhnomPenhDrive/PhnomPenhDrive.uproject"
