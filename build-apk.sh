#!/usr/bin/env bash
# Build the Phnom Penh Drive APK (C++ / OpenGL ES 3 / NativeActivity).
#
# Needs: Android NDK r26+ (ANDROID_NDK_HOME), JDK 17 (JAVA_HOME),
#        Android SDK with platforms;android-34 and build-tools;34.0.0
#        (ANDROID_SDK_ROOT). Defaults below match the sandbox layout.
set -euo pipefail

cd "$(dirname "$0")"

NDK="${ANDROID_NDK_HOME:-/tmp/android-ndk-r26d}"
JAVA_HOME="${JAVA_HOME:-/tmp/tools/jdk}"
SDK="${ANDROID_SDK_ROOT:-/tmp/tools/sdk}"
API="${API_LEVEL:-24}"
AJ="$SDK/platforms/android-34/android.jar"
BT="$SDK/build-tools/34.0.0"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
GLUE="$NDK/sources/android/native_app_glue"

BUILD=build
STAGE="$BUILD/assets"
LIB=ppdrive
APP=PhnomPenhDrive

export JAVA_HOME
export PATH="$JAVA_HOME/bin:$PATH"

for tool in "$TC/bin/clang++" "$AJ" "$BT/aapt2" "$JAVA_HOME/bin/javac"; do
  [ -e "$tool" ] || { echo "missing build tool: $tool" >&2; exit 1; }
done

rm -rf "$BUILD/java" "$BUILD/dex" "$BUILD/lib" "$BUILD/arm64-v8a" "$BUILD/armeabi-v7a" "$STAGE"
# Native libraries MUST live under lib/<abi>/ inside the APK, otherwise Android
# cannot load them and NativeActivity dies right after launch.
mkdir -p "$BUILD/java" "$BUILD/dex" "$BUILD/lib/arm64-v8a" "$BUILD/lib/armeabi-v7a" "$STAGE/tex"
LIB64="$BUILD/lib/arm64-v8a/lib$LIB.so"
LIB32="$BUILD/lib/armeabi-v7a/lib$LIB.so"

echo "[1/7] staging assets"
cp app/src/main/assets/map.ppmap "$STAGE/"
cp app/src/main/assets/splash.png "$STAGE/" 2>/dev/null || true
cp app/src/main/assets/*.ppmesh "$STAGE/" 2>/dev/null || true
cp app/src/main/assets/*.pppack "$STAGE/" 2>/dev/null || true
cp app/src/main/assets/*.m4a "$STAGE/" 2>/dev/null || true
cp app/src/main/assets/mint_manifest.json "$STAGE/" 2>/dev/null || true
cp app/src/main/assets/tex/facade_atlas.pptex "$STAGE/tex/"
cp app/src/main/assets/tex/car_atlas.pptex "$STAGE/tex/"
cp app/src/main/assets/tex/tree.pptex "$STAGE/tex/"
cp app/src/main/assets/tex/*.png "$STAGE/tex/" 2>/dev/null || true
cp app/src/main/assets/tex/actor_atlas.pptex "$STAGE/tex/"
if [ -f app/src/main/assets/CREDITS.txt ]; then
  cp app/src/main/assets/CREDITS.txt "$STAGE/CREDITS.txt"
  cat >> "$STAGE/CREDITS.txt" <<'NOTE'

Vehicles
--------
The vehicle textures (SUV, sedan, tuk-tuk, motorcycle, pickup), the pedestrian
sprites and the street tree sprite were generated with an image model for this
project; they are not photographs of real vehicles or people.
NOTE
fi
du -sh "$STAGE"

SRC="app/src/main/cpp/core_map.cpp app/src/main/cpp/core_game.cpp app/src/main/cpp/mesh_system.cpp app/src/main/cpp/mesh_vehicles.cpp app/src/main/cpp/mesh_character.cpp app/src/main/cpp/mesh_landmarks.cpp app/src/main/cpp/mesh_environment.cpp app/src/main/cpp/render_gl.cpp app/src/main/cpp/main.cpp"

echo "[2/7] native_app_glue"
"$TC/bin/clang" --target=aarch64-linux-android$API -fPIC -O2 -c \
  "$GLUE/android_native_app_glue.c" -o "$BUILD/glue64.o"
"$TC/bin/clang" --target=armv7a-linux-androideabi$API -fPIC -O2 -c \
  "$GLUE/android_native_app_glue.c" -o "$BUILD/glue32.o"

echo "[3/7] lib$LIB.so (arm64-v8a)"
"$TC/bin/clang++" --target=aarch64-linux-android$API -fPIC -shared -O2 -std=c++17 \
  -Wall -Wextra -Wno-unused-parameter \
  -I"$GLUE" -Iapp/src/main/cpp \
  $SRC "$BUILD/glue64.o" -o "$LIB64" \
  -landroid -llog -lGLESv3 -lEGL -lz -lm -static-libstdc++ -u ANativeActivity_onCreate

echo "[4/7] lib$LIB.so (armeabi-v7a)"
"$TC/bin/clang++" --target=armv7a-linux-androideabi$API -fPIC -shared -O2 -std=c++17 \
  -Wall -Wextra -Wno-unused-parameter \
  -I"$GLUE" -Iapp/src/main/cpp \
  $SRC "$BUILD/glue32.o" -o "$LIB32" \
  -landroid -llog -lGLESv3 -lEGL -lz -lm -static-libstdc++ -u ANativeActivity_onCreate

echo "[5/7] MainActivity + dex"
"$JAVA_HOME/bin/javac" -source 8 -target 8 -bootclasspath "$AJ" -d "$BUILD/java" \
  app/src/main/java/com/phnompenh/drive/MainActivity.java 2>&1 | grep -v 'bootstrap class path' || true
"$BT/d8" --lib "$AJ" --min-api "$API" --output "$BUILD/dex" \
  $(find "$BUILD/java" -name '*.class') > /dev/null
cp "$BUILD/dex/classes.dex" "$BUILD/classes.dex"

echo "[6/7] aapt2 link"
"$BT/aapt2" link -o "$BUILD/base.apk" -I "$AJ" \
  --manifest app/src/main/AndroidManifest.xml \
  -A "$STAGE" \
  -0 .m4a \
  --min-sdk-version "$API" --target-sdk-version 34 \
  --version-code 1 --version-name 1.0
(cd "$BUILD" && zip -q base.apk classes.dex lib/arm64-v8a/lib$LIB.so lib/armeabi-v7a/lib$LIB.so)

# Fail the build if the libraries are not at the path Android expects.
unzip -l "$BUILD/base.apk" | grep -q " lib/arm64-v8a/lib$LIB.so" || {
  echo "ERROR: lib/arm64-v8a/lib$LIB.so missing from APK" >&2; exit 1; }
unzip -l "$BUILD/base.apk" | grep -q " lib/armeabi-v7a/lib$LIB.so" || {
  echo "ERROR: lib/armeabi-v7a/lib$LIB.so missing from APK" >&2; exit 1; }

echo "[7/7] align + sign"
"$BT/zipalign" -f 4 "$BUILD/base.apk" "$BUILD/aligned.apk"
if [ ! -f build/debug.keystore ]; then
  keytool -genkeypair -keystore build/debug.keystore -storepass android -keypass android \
    -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
    -keyalg RSA -keysize 2048 -validity 10000 > /dev/null 2>&1
fi
"$BT/apksigner" sign --ks build/debug.keystore --ks-pass pass:android --key-pass pass:android \
  --out "$BUILD/$APP.apk" "$BUILD/aligned.apk"
"$BT/apksigner" verify --print-certs "$BUILD/$APP.apk" | head -3
ls -la "$BUILD/$APP.apk"
echo "APK: $(pwd)/$BUILD/$APP.apk"
