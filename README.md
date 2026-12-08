# Phnom Penh Drive

ហ្គេមបើកបរលើ **ផែនទីភ្នំពេញពិត** សរសេរជា C++ សុទ្ធ (OpenGL ES 3, NativeActivity)
រត់លើទូរស័ព្ទ Android។ អគារ និងផ្លូវមកពីទិន្នន័យ **OpenStreetMap** ពិត
ហើយជញ្ជាំងអគារប្រើ **រូបថតពិតរបស់អគារនៅភ្នំពេញ** (Wikimedia Commons) ជា texture។

## អ្វីដែលមានក្នុងហ្គេម

| ផ្នែក | ព័ត៌មាន |
|---|---|
| ផែនទី | តំបន់កណ្តាលភ្នំពេញ ~5.0 × 5.8 គ.ម (ដូនពេញ, ផ្សារថ្មី, ចំការមន, កោះពេជ្រ, ទន្លេសាប) |
| ធរណីមាត្រ | 4,977 ផ្លូវ, 11,793 អគារ (កម្ពស់តាម `height`/`building:levels` ពិត), 23 ផ្ទៃទឹក |
| រូបភាព | 8 facade module បង្កើតដោយកូដ (បង្អួច ៣ម៉ែត្រ) + រថយន្ត/ម៉ូតូ/pickup/មនុស្ស |
| ការបើកបរ | ឡាន ១ គ្រឿង + ចរាចរណ៍ ៧០ គ្រឿង (ឡាន, SUV, តុកតុក, ម៉ូតូ, pickup) + មនុស្សដើរ ២២០ នាក់តាមដងផ្លូវ |
| អេក្រង់ | វដ្តថ្ងៃ/យប់ (២៤ នាទី/ថ្ងៃ), ពពក + ផ្កាយ + ព្រះច័ន្ទ, បង្អួចភ្លឺពេលយប់, ដើមឈើ, ស្រមោល, HUD, minimap |

កាមេរ៉ាជា **chase camera** (ដូច GTA) ប៉ុន្តែអគារត្រូវបានធ្វើជាប្រអប់ទាញចេញពី
footprint ពិត ហើយបិទជញ្ជាំងដោយរូបថត — មិនមែនម៉ូដែល 3D សាងដោយដៃទេ។

## ដំឡើងលើទូរស័ព្ទ

APK ស្រាប់៖ `PhnomPenhDrive.apk` (នៅ root នៃ project នេះ និងក្នុង `build/`)

- Android 7.0 (API 24) ឡើងទៅ
- ត្រូវការ OpenGL ES 3.0
- ABI៖ `arm64-v8a` និង `armeabi-v7a`
- ទំហំ ~7 MB

```bash
adb install -r PhnomPenhDrive.apk
```

ឬចម្លងឯកសារទៅទូរស័ព្ទ ហើយបើកដំឡើង (ត្រូវអនុញ្ញាត "Install unknown apps")។

បើ app មិនបើក សូមមើល log៖

```bash
adb logcat -s PPDrive
```

app ក៏សរសេរ log ទៅ `/sdcard/Android/data/com.phnompenh.drive/files/ppdrive.log` ដែរ។

## ការគ្រប់គ្រង

- **ចង្កូត**៖ ចុច/អូសផ្នែកខាងឆ្វេងនៃអេក្រង់ (ឆ្វេង-ស្តាំ)
- **Gas**៖ ចុចពាក់កណ្តាលខាងក្រោមនៃផ្នែកខាងស្តាំ
- **ហ្វ្រាំង/បញ្ច្រាស**៖ ចុចផ្នែកខាងលើនៃផ្នែកខាងស្តាំ

## សាង APK ឡើងវិញ

ត្រូវការ Android NDK r26+, JDK 17, Android SDK (platform 34 + build-tools 34.0.0)។

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk-r26d
export JAVA_HOME=/path/to/jdk-17
export ANDROID_SDK_ROOT=/path/to/android-sdk
bash build-apk.sh
```

## ទិន្នន័យ និងប្រភព

1. **ផែនទី** — extract ផ្លូវការរបស់កម្ពុជាពី Geofabrik (`cambodia-latest.osm.pbf`),
   កាត់តំបន់ភ្នំពេញដោយ `tools/import_map.py`។
   ទិន្នន័យ © OpenStreetMap contributors, អាជ្ញាបណ្ណ **ODbL 1.0**។
2. **រូបថតអគារ** — ទាញដោយ `tools/fetch_photos.py` ពី Wikimedia Commons
   (តែឯកសារ license សេរីប៉ុណ្ណោះ)។ ឈ្មោះឯកសារ អ្នកនិពន្ធ និង license
   មានក្នុង `app/src/main/assets/CREDITS.txt` និងនៅក្នុង APK (`assets/CREDITS.txt`)។
3. **រថយន្ត** — រូបភាពបង្កើតដោយ AI សម្រាប់ project នេះ (មិនមែនរូបថត)។

ដំណើរការបង្កើត asset ទាំងអស់៖

```bash
python3 tools/import_map.py --pbf /tmp/cambodia.osm.pbf \
    --out app/src/main/assets/map.ppmap --preview /tmp/pp_preview.png
python3 tools/fetch_photos.py --out app/src/main/assets/tex
python3 tools/build_vehicles.py --src-dir /tmp/cars --out app/src/main/assets/tex
python3 tools/build_atlas.py --dir app/src/main/assets/tex
```

## 3D mesh ពិត (មិនមែនប្រអប់រាបស្មើ)

អគារនីមួយៗត្រូវបានសង់ជា **geometry ពិត** ក្នុង `buildChunk()`៖
- ជាន់នីមួយៗមាន **cornice slab** ប៉ោងចេញ ២២ សង់ទីម៉ែត្រ (មានមុខ + ស្រទាប់កំពូល + ស្រទាប់ក្រោម)
- **បង្អួចស្រុតចូល ១៨ សង់ទីម៉ែត្រ** (recess) → មានស្រមោលជម្រៅពិត
- **parapet** ជុំវិញដំបូល + ដំបូលក្រាល (roof deck)
- **ធុងទឹក / ប្រអប់ម៉ាស៊ីនត្រជាក់** លើដំបូល (ឆ្នេរមេឃមិនរាបស្មើ)
- ហាងមាន **awning** ប៉ោងចេញ ១.៨៥ ម៉ែត្រ ពីលើចិញ្ចើមផ្លូវ
- វត្តមាន **ដំបូលមាស ៣ ជាន់ + កំពូល** ដែលរួមតូចឡើងៗ

atlas ឥឡូវ ២០៤៨×៥១២ (៨ ជួរ × ២ ជួរ)៖ ជួរទី ១ = façade module, ជួរទី ២ = សម្ភារ (បេតុង, បន្ទះពណ៌ខ្មៅ, មាស, ដំបូល, កញ្ចក់ហាង, ដែក)។

## façade បង្កើតដោយកូដ

`tools/build_facades.py` បង្កើត façade ៨ ប្រភេទ (ផ្ទះជួរចាស់, អាផាតមិន, កញ្ចក់ការិយាល័យ,
ហាង, ឥដ្ឋ, វត្ត, ប៉មងងឹត, ឃ្លាំង) ជា module ៣ម × ៣ម។ Renderer បែងចែកជញ្ជាំងអគារ
ជាបន្ទះ ៣ម៉ែត្រ ដូច្នេះបង្អួចមានទំហំត្រឹមត្រូវលើអគារគ្រប់ទំហំ។ ឆានែល alpha
របស់ atlas ជា **mask ភ្លើងបង្អួច** ដែល shader បន្ថែមពេលយប់។

## រូបភាពពី engine

`preview/ingame_street.png`, `preview/ingame_citylife.png` និង
`preview/ingame_avenue.png` ជារូបភាពដែលថតចេញពី renderer ពិត (មិនមែនរូបគំនូរ)៖
អគារពិតពី OSM ជាមួយ facade រូបថត, ដើមឈើតាមដងផ្លូវ, ម៉ូតូ/ឡាន/pickup,
មនុស្សដើរ, ស្រមោល, minimap និង HUD។

```bash
# បង្កើតរូបភាពពី engine លើ Linux (Mesa llvmpipe, គ្មាន GPU)
python3 tools/fetch_mesa_sysroot.py            # ដំឡើង Mesa ទៅ /tmp/mesa
g++ -std=c++17 -O2 -I/tmp/glinc -Iapp/src/main/cpp \
    app/src/main/cpp/core_map.cpp app/src/main/cpp/core_game.cpp \
    app/src/main/cpp/render_gl.cpp tools/host_render.cpp \
    -L/tmp/mesa/usr/lib/x86_64-linux-gnu -l:libEGL.so.1 -l:libGLESv2.so.2 \
    -l:libGLdispatch.so.0 -ldl -lpthread -lm -o /tmp/host_render
LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe \
LD_LIBRARY_PATH=/tmp/mesa/usr/lib/x86_64-linux-gnu \
LIBGL_DRIVERS_PATH=/tmp/mesa/usr/lib/x86_64-linux-gnu/dri \
__EGL_VENDOR_LIBRARY_FILENAMES=/tmp/mesa/usr/share/glvnd/egl_vendor.d/50_mesa.json \
/tmp/host_render app/src/main/assets /tmp/game.ppm 90
```

## តេស្ត

```bash
g++ -std=c++17 -O2 -Wall -Wextra \
    app/src/main/cpp/core_map.cpp app/src/main/cpp/core_game.cpp \
    tools/host_sim.cpp -o /tmp/host_sim
/tmp/host_sim app/src/main/assets/map.ppmap
```

វាផ្ទៀងផ្ទាត់៖ ការអាន map, ចំនួនផ្លូវ/អគារ/ទឹក, ការរត់ឡាន ៦០ វិនាទី
(ល្បឿន, ទីតាំង, តម្លៃ finite), ការរុញចេញពីអគារ, ចរាចរណ៍នៅក្នុងតំបន់,
និងការបដិសេធ map ដែលខូច។

## ដែនកំណត់ដែលដឹង

- **មិនទាន់បានរត់លើទូរស័ព្ទ** — កូដ compile សម្រាប់ arm64 និង armv7, ហើយ
  renderer ពិត (render_gl.cpp) ត្រូវបានរត់លើ host ដោយ Mesa/llvmpipe
  (OpenGL ES 3.2) ដើម្បីផលិតរូបភាពក្នុង `preview/ingame_*.png`។
  អ្វីដែលមិនទាន់ផ្ទៀងផ្ទាត់គឺ៖ ការរត់លើ GPU ទូរស័ព្ទពិត (Adreno/Mali),
  FPS, ការប៉ះអេក្រង់, និងអាកប្បកិរិយាពេលបើក/បិទ app។
- ផ្លូវលើស្ពាន (bridge) ត្រូវបានគូររាបស្មើ ដូចផ្លូវធម្មតា។
- ចរាចរណ៍រត់តាមបន្ទាត់ផ្លូវមួយៗ ហើយបត់ត្រឡប់នៅចុងផ្លូវ (មិនមែន AI
  ជ្រើសផ្លូវឆ្លាតវៃ) ហើយមិនមានការប៉ះទង្គិចរវាងឡាននឹងឡានទេ។
- មិនប្រើ Google Maps tiles ព្រោះខុសលក្ខខណ្ឌប្រើប្រាស់របស់ Google។
  ផែនទីនេះមកពី OpenStreetMap ដែលអនុញ្ញាតឱ្យប្រើក្នុង app ដោយបញ្ជាក់
  attribution។
- មិនមានសំឡេង, មិនមានភ្លើងពេលយប់, មិនមានជើងទម្រអគារបន្ថែម។

## រចនាសម្ព័ន្ធ

```
app/src/main/cpp/core_math.h     គណិតវិទ្យា (V3, M4)
app/src/main/cpp/core_map.*      អាន .ppmap, grid index, ការប៉ះទង្គិច
app/src/main/cpp/core_game.*     រូបវិទ្យាឡាន, ចរាចរណ៍, កាមេរ៉ា
app/src/main/cpp/render_gl.*     renderer OpenGL ES 3 (chunk, texture, HUD)
app/src/main/cpp/main.cpp        NativeActivity, EGL, touch
app/src/main/cpp/car_atlas_gen.h UV សម្រាប់រថយន្ត (បង្កើតដោយ tools/build_atlas.py)
tools/                           importer, photo fetcher, atlases, actor packer, host test, host render
build-apk.sh                     សាង APK ដោយ NDK + aapt2 + d8 + apksigner
```
