#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

cd "$(dirname "$0")"

echo "[1/5] Checking Termux packages..."
for cmd in wget unzip zip aapt2 d8 apksigner javac keytool; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    pkg update -y && pkg install -y openjdk-17 aapt2 d8 apksigner zip unzip wget
    break
  fi
done

NDK_DIR="$HOME/android-ndk-r29"
if [ ! -d "$NDK_DIR/toolchains/llvm/prebuilt/linux-aarch64" ]; then
  echo "[2/5] Downloading ARM64 Android NDK (344 MB, one-time)..."
  wget -c -O "$HOME/ndk.tar.xz" \
    https://github.com/lzhiyong/termux-ndk/releases/latest/download/android-ndk-r29-aarch64.tar.xz
  tar -xf "$HOME/ndk.tar.xz" -C "$HOME"
  rm -f "$HOME/ndk.tar.xz"
fi

AJ="$HOME/android-sdk/platforms/android-34/android.jar"
if [ ! -f "$AJ" ]; then
  echo "[3/5] Downloading Android 34 platform jar (one-time)..."
  mkdir -p "$HOME/android-sdk/platforms"
  wget -c -O "$HOME/platform34.zip" \
    https://dl.google.com/android/repository/platform-34_r02.zip
  unzip -q -o "$HOME/platform34.zip" -d "$HOME/android-sdk/platforms/"
  mv "$HOME/android-sdk/platforms/android-14" "$HOME/android-sdk/platforms/android-34" 2>/dev/null || true
  rm -f "$HOME/platform34.zip"
fi

TC="$NDK_DIR/toolchains/llvm/prebuilt/linux-aarch64"
GLUE="$NDK_DIR/sources/android/native_app_glue"

echo "[4/5] Compiling C++ & Java..."
rm -rf build/java build/dex build/lib build/assets
mkdir -p build/lib/arm64-v8a build/java build/dex build/assets/tex
cp app/src/main/assets/map.ppmap build/assets/
cp app/src/main/assets/*.ppmesh build/assets/ 2>/dev/null || true
cp app/src/main/assets/*.pppack build/assets/ 2>/dev/null || true
cp app/src/main/assets/*.m4a build/assets/ 2>/dev/null || true
cp app/src/main/assets/mint_manifest.json build/assets/ 2>/dev/null || true
cp app/src/main/assets/tex/*.pptex build/assets/tex/
cp app/src/main/assets/tex/*.png build/assets/tex/ 2>/dev/null || true

"$TC/bin/clang" --target=aarch64-linux-android24 -fPIC -O2 -c \
  "$GLUE/android_native_app_glue.c" -o build/glue64.o

"$TC/bin/clang++" --target=aarch64-linux-android24 -fPIC -shared -O2 -std=c++17 \
  -I"$GLUE" -Iapp/src/main/cpp \
  app/src/main/cpp/core_map.cpp \
  app/src/main/cpp/core_game.cpp \
  app/src/main/cpp/mesh_system.cpp \
  app/src/main/cpp/mesh_vehicles.cpp \
  app/src/main/cpp/mesh_character.cpp \
  app/src/main/cpp/mesh_landmarks.cpp \
  app/src/main/cpp/mesh_environment.cpp \
  app/src/main/cpp/render_gl.cpp \
  app/src/main/cpp/main.cpp \
  build/glue64.o -o build/lib/arm64-v8a/libppdrive.so \
  -landroid -llog -lGLESv3 -lEGL -lm -static-libstdc++ -u ANativeActivity_onCreate

javac -source 8 -target 8 -bootclasspath "$AJ" -d build/java \
  app/src/main/java/com/phnompenh/drive/MainActivity.java
d8 --lib "$AJ" --min-api 24 --output build/dex $(find build/java -name '*.class')

echo "[5/5] Packaging & signing APK..."
aapt2 link -o build/base.apk -I "$AJ" \
  --manifest app/src/main/AndroidManifest.xml \
  -A build/assets \
  -0 .m4a \
  --min-sdk-version 24 --target-sdk-version 34 \
  --version-code 2 --version-name 1.1

(cd build && cp dex/classes.dex . && zip -q base.apk classes.dex lib/arm64-v8a/libppdrive.so)

if [ ! -f build/debug.keystore ]; then
  keytool -genkeypair -keystore build/debug.keystore -storepass android -keypass android \
    -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
    -keyalg RSA -keysize 2048 -validity 10000 >/dev/null 2>&1
fi

OUT="$HOME/storage/downloads/PhnomPenhDrive_New.apk"
apksigner sign --ks build/debug.keystore --ks-pass pass:android --key-pass pass:android \
  --out "$OUT" build/base.apk

echo "SUCCESS! APK saved to: $OUT"
