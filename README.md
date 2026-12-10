# Phnom Penh Drive

An open-world driving and exploration Android app set across a real **OpenStreetMap** map of central Phnom Penh, rewritten in **Kotlin** and **Jetpack Compose** with an **OpenGL ES 3.0** 3D renderer.

## Features

- **Phnom Penh City Map (`map.ppmap`)**: Real roads, building footprints and heights, Mekong and Tonlé Sap river polygons, elevated bridges, and landmarks (Independence Monument, Royal Palace, Wat Phnom, Central Market, Olympic Stadium, Vattanac Capital, National Museum, NagaWorld, Aeon Mall 1, Koh Pich, and the NW highlands).
- **Driving, Traffic & Pedestrians**: Steer, accelerate, brake/reverse, enter/exit vehicles (tuk-tuks, sedans, SUVs, pickups, buses, trucks, and motorcycles), and explore on foot or swim in the rivers, surrounded by ambient traffic, rigged pedestrians, and orbiting airplanes.
- **OpenGL ES 3.0 Rendering**: Procedural and textured PBR materials, dynamic day/night sky cycle with lit night windows, 2048×2048 directional shadow map, chunked building geometry, custom HUD, circular minimap radar, and interactive pan/zoom full-screen city map.
- **Khmer Car Radio**: Plays and loops `assets/khmer_radio.m4a` automatically while driving.

## Controls

- **Driving**: Touch/drag the left pad to steer; hold the lower-right gas pedal to accelerate or upper-right brake pedal to brake/reverse; tap the enter/exit button to step out.
- **On Foot**: Drag the left thumbstick to walk/run; tap jump on the right; tap enter/exit near any vehicle to drive.
- **Map**: Tap the circular minimap in the top-left to open the full interactive city map; drag to pan, tap `+` / `-` to zoom, or tap `CLOSE` (or system Back).

## Project Structure

- `app/src/main/java/com/phnompenh/drive/MainActivity.kt` — Edge-to-edge activity lifecycle and car radio audio playback (`khmer_radio.m4a`).
- `app/src/main/java/com/phnompenh/drive/ui/` — Jetpack Compose host (`DriveScreen.kt`) with `GLSurfaceView`, loading/error overlays, Back handling, and Material 3 theme.
- `app/src/main/java/com/phnompenh/drive/engine/` — Kotlin port of math, `.ppmap` parser & spatial grids (`MapData.kt`), physics/traffic/pedestrian simulation (`GameSimulation.kt`), `.ppmesh` skeletal character rig (`CharacterRig.kt`), procedural vehicles (`VehicleMeshLibrary.kt`), landmarks (`LandmarkLibrary.kt`), and street props/bridges (`EnvironmentMeshLibrary.kt`).
- `app/src/main/java/com/phnompenh/drive/gl/` — OpenGL ES 3.0 GLSL shaders (`Shaders.kt`), texture/atlas decoding (`TextureLoader.kt`), chunked world geometry (`WorldGeometryBuilder.kt`), HUD & interactive map (`HudAndMapBuilder.kt`), and frame renderer/touch controller (`PhnomPenhRenderer.kt`).
- `app/src/main/assets/` — Bundled map (`map.ppmap`), human mesh (`human_real.ppmesh`), audio (`khmer_radio.m4a`), textures (`tex/`), and attribution (`CREDITS.txt`).

## Building & Testing

Build the debug APK with Gradle (JDK 21, Android SDK 36):

```bash
./gradlew assembleDebug
```

Run JVM simulation and asset-loading unit tests:

```bash
./gradlew :app:testDebugUnitTest
```

## Data & Credits

Map data © OpenStreetMap contributors (ODbL 1.0). Asset attributions and licenses are documented in `app/src/main/assets/CREDITS.txt`.


## Startup diagnostics update

- EGL config selection no longer requires multisampling; it prefers an RGBA8 OpenGL ES 3 config with a 16-bit depth buffer for broader Android GPU compatibility.
- If an ES3 config/context cannot be created, the Compose UI receives a readable graphics startup error instead of relying only on a blank surface.
- Renderer initialization errors now include the exception class and message, while Logcat retains the full stack trace under `PPDriveRenderer`.
- The renderer logs the detected OpenGL version and GPU renderer after surface creation.
- This update improves compatibility and diagnostics; a successful CI build does not prove that every device GPU can create the runtime GL context.
