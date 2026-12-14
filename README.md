# Phnom Penh Drive

ហ្គេមបើកបរលើ **ផែនទីភ្នំពេញពិត** សរសេរជា C++ សុទ្ធ (OpenGL ES 3, NativeActivity)
រត់លើទូរស័ព្ទ Android។ អគារ និងផ្លូវមកពីទិន្នន័យ **OpenStreetMap** ពិត
ហើយជញ្ជាំងអគារប្រើ **រូបថតពិតរបស់អគារនៅភ្នំពេញ** (Wikimedia Commons) ជា texture។

## អ្វីដែលមានក្នុងហ្គេម

| ផ្នែក | ព័ត៌មាន |
|---|---|
| ផែនទី | ភ្នំពេញទាំងមូល ~26 × 27 គ.ម (ខណ្ឌទាំង ១៤, តាម bbox 11.42–11.66 N, 104.78–105.04 E) ពី OpenStreetMap |
| ធរណីមាត្រ | 45,742 ផ្លូវ, 63,544 អគារ (កម្ពស់តាម `height`/`building:levels` ពិត), 2,975 ផ្ទៃទឹក |
| រូបភាព | 8 facade module បង្កើតដោយកូដ + គំរូ 3D PBR: ១០០ យាន, ១០០ មនុស្ស, ២ យន្តហោះ |
| ការបើកបរ | ឡាន ១ គ្រឿង + ចរាចរណ៍ ១១០ គ្រឿង (១០០ ម៉ូដែល) + មនុស្សដើរ ៣២០ នាក់ (១០០ ម៉ូដែល) + យន្តហោះ ៣ គ្រឿងលើមេឃ |
| អេក្រង់ | វដ្តថ្ងៃ/យប់ (២៤ នាទី/ថ្ងៃ), ពពក + ផ្កាយ + ព្រះច័ន្ទ, បង្អួចភ្លឺពេលយប់, ដើមឈើ, ស្រមោល, HUD, minimap |

កាមេរ៉ាជា **chase camera** (ដូច GTA) ប៉ុន្តែអគារត្រូវបានធ្វើជាប្រអប់ទាញចេញពី
footprint ពិត ហើយបិទជញ្ជាំងដោយរូបថត — មិនមែនម៉ូដែល 3D សាងដោយដៃទេ។

## គុណភាពខ្ពស់ (v1.2)

ហ្គេមឥឡូវរត់ជា **high quality** សម្រាប់ទូរស័ព្ទដែលមាន RAM ច្រើន (ឧ. 18 GB)៖

| មុខងារ | ព័ត៌មាន |
|---|---|
| MSAA 4× | គែមអគារ/ឡានរលោង; បើ GPU មិនគាំទ្រ ហ្គេមថយមក 2× ឬបិទ |
| ស្រមោលព្រះអាទិត្យ | shadow map 2048×2048, ៥ taps PCF, ស្រមោលពណ៌ខៀវតាមមេឃ |
| Anisotropic 16× | ជញ្ជាំងអគារនៅមុំទាបនៅតែច្បាស់ |
| ចម្ងាយមើលឃើញ | ៥២០ ម៉ែត្រ (មុន ៤៣០ ម៉ែត្រ) |
| ចរាចរណ៍ | ឡាន ១១០ គ្រឿង, មនុស្ស ៣២០ នាក់ |
| FPS | បង្ហាញនៅជ្រុងខាងលើឆ្វេង |

ស្រមោលគ្របដណ្តប់ ១៩០ × ១៩០ ម៉ែត្រជុំវិញឡាន ហើយរសាត់បន្តិចៗនៅជិតគែម
ដើម្បីកុំឱ្យឃើញខ្សែកាត់។ ពេលយប់ ឬព្រះអាទិត្យក្រោមផ្តេក ស្រមោលបិទដោយស្វ័យប្រវត្តិ។

## គំរូ 3D និង PBR (v1.3)

រថយន្ត ម៉ូតូ មនុស្ស និងយន្តហោះ ឥឡូវជា **គំរូ 3D ពិត** (មិនមែនរូបស្ព្រីទេ)។

| ផ្នែក | ព័ត៌មាន |
|---|---|
| យាន | ១០០ ម៉ូដែល: sedan, SUV, pickup, van, minibus, truck, bus, tuk-tuk, scooter, underbone, sport, touring |
| មនុស្ស | ១០០ ម៉ូដែល: កម្ពស់/ទម្ងន់, ពណ៌សម្បុរ, សក់, អាវ, ខោ, មួក, កាបូប, សំពត់ |
| យន្តហោះ | ២ ម៉ូដែល (narrow body / wide body) ហោះជុំវិញក្រុង |
| PBR | Albedo + Normal + AO/Roughness/Metallic, GGX specular, IBL មេឃ/ដី, ស្រមោលព្រះអាទិត្យ |
| ចលនា | ជើង/ដៃមនុស្ស និងកង់ឡាន បង្វិលនៅ GPU (vertex shader) |
| ដំណើរការ | ១ draw call ក្នុងមួយម៉ូដែលដែលឃើញ (instancing) |

គំរូទាំងអស់បង្កើតដោយកូដ (`app/src/main/cpp/models.cpp`) ហើយ texture PBR
បង្កើតដោយ `tools/build_pbr.py`។

## ដំឡើងលើទូរស័ព្ទ

APK ស្រាប់៖ `PhnomPenhDrive.apk` (នៅ root នៃ project នេះ និងក្នុង `build/`)

- Android 7.0 (API 24) ឡើងទៅ
- ត្រូវការ OpenGL ES 3.0
- ABI៖ `arm64-v8a` និង `armeabi-v7a`
- ទំហំ ~៦៤៤ MB (v2.5, មានដើមឈើពី Sentinel-2); ទាញយកពី GitHub Releases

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

- **ផ្ទាំងចាប់ផ្តើម**៖ ចុចម្តងលើ TAP TO START ដើម្បីចាប់ផ្តើម
- **ដំបងឆ្វេង**៖ ដើរ (ជើង) ឬចង្កូត (ឡាន) — អូសក្នុងរង្វង់
- **CAR**៖ ឡើង/ចុះពីឡាន
- **JUMP** (ក្រហម)៖ លោត — **SPRINT** (បៃតង)៖ រត់
- **GAS / BRAKE**៖ ហ្គាស និងហ្វ្រាំង
- **មើលជុំវិញ**៖ អូសម្រាមដៃលើផ្ទៃទទេ (ឆ្វេង-ស្តាំ ឡើង-ក្រោម)
- **Zum**៖ ច្របាច់ ២ ម្រាមលើផ្ទៃទទេ (កាមេរ៉ាជិត/ឆ្ងាយ) ឬលើផែនទី (ផែនទីធំ/តូច)
- **ផែនទី**៖ ចុចលើរង្វង់ minimap ដើម្បីបើកផែនទីទីក្រុងទាំងមូល
- **PLACE** (ម្ជុលមាស)៖ ចុចម្តង = ទៅកន្លែងពិតបន្ទាប់ (ទីតាំង ២២ រៀងគ្នា) — ដូច្នេះអ្នក
  ឃើញពីមួយតំបន់ទៅមួយតំបន់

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

## មើលផែនទី live ហើយគូសអគារ

ហ្គេមអាន **ទិន្នន័យ OSM ផ្ទាល់**។ ដូច្នេះអ្វីដែលអ្នកគូសក្នុងផែនទី OSM
អាចចូលមកក្នុងហ្គេមបានភ្លាមៗ។

1. បើក **https://www.openstreetmap.org** ហើយចុច **Edit** (iD editor)។
   នេះជាផែនទី live ពិត ដែលកែបានផ្ទាល់។
2. បើកស្រទាប់រូបភាពផ្កាយរណប (Bing / Esri) ក្នុង iD ដើម្បីមើលដំបូលពិត
   ហើយគូសបញ្ចកោណអគារ។ iD អនុញ្ញាតឱ្យគូសតាមរូបភាពនេះ។
3. ដាក់ tag ឱ្យត្រូវ៖ `building=yes` (ឬ `apartments`, `shop`, `temple`),
   `building:levels=4` (ចំនួនជាន់) ឬ `height=13`។ ហ្គេមអានតម្លៃទាំងនេះ។
4. បន្ទាប់មកទាញទិន្នន័យ live ចូល project (គ្មាន pbf ៣០០ MB)៖

```bash
# តំបន់ទាំងមូលនៃហ្គេម (តាម colab-run.sh); យកតែតំបន់អ្នកគូសក៏បាន
python3 tools/fetch_live_area.py \
    --south 11.416 --west 104.776 --north 11.664 --east 105.044 \
    --out /tmp/live.osm
python3 tools/import_map.py --pbf /tmp/live.osm --min-area 20 \
    --out app/src/main/assets/map.ppmap --preview preview/live.png
bash build-apk.sh
```

`fetch_live_area.py` ទាញតាម tile តូចៗ ពី `api.openstreetmap.org/api/0.6/map`
ដែលជាទិន្នន័យដូច iD editor កំពុងបង្ហាញ។ កំណត់តំបន់ដោយ
`--south --west --north --east`។ ទាំងទីក្រុងយក ~៣០ request និង ~២–៣ នាទី។
បើគ្រាន់តែគូសមួយផ្ទៃតូច ដាក់ bbox តូចជាងនេះ ហើយទាញលឿនជាង។

**មិនអាចប្រើ Google Maps ឬ Google Earth បានទេ**៖ លក្ខខណ្ឌ Google
ហាមការគូសតាមរូបភាព (trace), ការទាញ tile ច្រើន និងការប្រើក្នុងហ្គេម។
ដូច្នេះផែនទីយោងត្រូវតែជា OSM + រូបភាពដែល iD អនុញ្ញាត។

## 3D mesh ពិត (មិនមែនប្រអប់រាបស្មើ)

អគារនីមួយៗត្រូវបានសង់ជា **geometry ពិត** ក្នុង `buildChunk()`៖
- ជាន់នីមួយៗមាន **cornice slab** ប៉ោងចេញ ២២ សង់ទីម៉ែត្រ (មានមុខ + ស្រទាប់កំពូល + ស្រទាប់ក្រោម)
- **បង្អួចស្រុតចូល ១៨ សង់ទីម៉ែត្រ** (recess) → មានស្រមោលជម្រៅពិត
- **ដំបូលជម្រាល** (hip roof) លើអគារទាប ≤ 13.5 ម៉ែត្រ៖ គែមហូរចេញ ០.៥៥ ម៉ែត្រ,
  កំពូលដំបូលពិត, ពណ៌ ៥ បែប (ក្បឿងក្រហម, ក្បឿងខ្មៅ, ដែកច្រែះ, ដែកខៀវ, ដែកចាស់)
- **parapet** ជុំវិញដំបូល + ដំបូលក្រាល (roof deck) សម្រាប់អគារខ្ពស់
- **ធុងទឹក / ប្រអប់ម៉ាស៊ីនត្រជាក់** លើដំបូល (ឆ្នេរមេឃមិនរាបស្មើ)
- ហាងមាន **awning** ប៉ោងចេញ ១.៨៥ ម៉ែត្រ ពីលើចិញ្ចើមផ្លូវ
- វត្តមាន **ដំបូលមាស ៣ ជាន់ + កំពូល** ដែលរួមតូចឡើងៗ

atlas ឥឡូវ ២០៤៨×៥១២ (៨ ជួរ × ២ ជួរ)៖ ជួរទី ១ = façade module, ជួរទី ២ = សម្ភារ (បេតុង, បន្ទះពណ៌ខ្មៅ, មាស, ដំបូល, កញ្ចក់ហាង, ដែក)។

## façade បង្កើតដោយកូដ

`tools/build_facades.py` បង្កើត façade ៨ ប្រភេទ (ផ្ទះជួរចាស់, អាផាតមិន, កញ្ចក់ការិយាល័យ,
ហាង, ឥដ្ឋ, វត្ត, ប៉មងងឹត, ឃ្លាំង) ជា module ៣ម × ៣ម។ Renderer បែងចែកជញ្ជាំងអគារ
ជាបន្ទះ ៣ម៉ែត្រ ដូច្នេះបង្អួចមានទំហំត្រឹមត្រូវលើអគារគ្រប់ទំហំ។ ឆានែល alpha
របស់ atlas ជា **mask ភ្លើងបង្អួច** ដែល shader បន្ថែមពេលយប់។

## ពន្លឺពេលយប់ និងរូបរាងទីក្រុង (v1.4)

- **ភ្លើងផ្លូវ**៖ បង្គោលភ្លើង និងរង្វង់ពន្លឺលើផ្លូវ តាមផ្លូវ trunk/primary/
  secondary/tertiary ក្នុងរង្វង់ ២២០ ម៉ែត្រ។ មានពណ៌ sodium (លឿងក្រហម),
  ស LED, និងផ្ទាំងពាណិជ្ជកម្ម neon (ស្វាយ/ខៀវ)។
- **ដើមត្នោត**៖ `tools/build_palm.py` បង្កើត sprite ត្នោត (គ្មាន licence ខាងក្រៅ)។
  វាដុះតាមវិថីធំ (trunk/primary) ឯផ្លូវតូចនៅដើមឈើស្រមោលធម្មតា។
- **ផ្លូវធ្លាក់ទឹក (wet sheen)**៖ ផ្ទៃរាបនៅពេលយប់ឆ្លុះពន្លឺមេឃនៅមុំទាប;
  ថ្មើរដីក៏ងងឹតតាមម៉ោង មិនភ្លឺដូចថ្ងៃទេ។
- **មេឃយប់**៖ ពន្លឺទីក្រុង (light pollution) ពណ៌លឿងក្រហមនៅជិតជើងមេឃ,
  ផ្កាយ និងព្រះច័ន្ទ។
- **ឡានអ្នកលេង** ពណ៌ទឹកក្រូច ដើម្បីងាយឃើញក្នុងចរាចរណ៍។
- **ពន្លឺស្រមោលលើតួអង្គ**៖ ពន្លឺក្រោមភ្លើងផ្លូវបន្ថែមលើឡាន និងមនុស្ស
  នៅពេលយប់ ដូច្នេះពួកគេមិនក្លាយជារូបខ្មៅទាំងស្រុង។

## គំរូឡានពី mint.gg (CC0) — v1.5

ឡាន ៥ ម៉ូដែលឥឡូវមកពី mint.gg (CC0 1.0)៖ sport, sedan, SUV, van, tuk-tuk។
ឡានអ្នកលេង និងឡានចរាចរណ៍ជិតបំផុត (≤150 m, អតិបរមា 26 គ្រឿង) ប្រើគំរូទាំងនេះ។
ឡានផ្សេងទៀត និងមនុស្សនៅតែបង្កើតដោយកូដ (`models.cpp`)។

```bash
# បម្លែង GLB → .ppmesh + .pptex (ធ្វើម្តង ពេល build)
python3 tools/import_gltf_car.py --glb /tmp/sport.glb --name sport
# លទ្ធផល: app/src/main/assets/models/sport.ppmesh + sport_{alb,orm,nrm}.pptex
```

ឯកសារ `tools/import_gltf_car.py` អាន GLB ដោយខ្លួនឯង (គ្មាន library ខាងក្រៅ),
ដក POSITION/NORMAL/TEXCOORD_0, បម្លែង JPEG ទៅ `.pptex` ៥១២×៥១២។
ក្នុងហ្គេម ឡានទាំងនេះគូរដោយ shader PBR ដែលមាន normal map,
metallic/roughness និង clearcoat reflection។

## កង់វិល ស្រមោលព្រះអាទិត្យ និងជាន់ហាង — v1.6

- **កង់វិល**៖ ពេលផ្ទុកម៉ូដែល កូដរកកង់ ៤ (ឬ ៣ សម្រាប់ tuk-tuk) ដោយ fit
  រង្វង់លើចំណុចកង់ប៉ះដី។ ត្រីកោណរបស់កង់ដាក់ក្នុង index buffer ដោយឡែក
  ហើយ vertex shader បង្វិលវាជុំវិញអ័ក្សកង់។ មុំកង់គណនាពីចម្ងាយដែលឡាន
  បានធ្វើដំណើរ ដូច្នេះមិនត្រូវការ state បន្ថែមទេ។
- **ស្រមោលព្រះអាទិត្យ**៖ ឡាន mint.gg ត្រូវបានគូរចូល shadow map ដូចអគារ និង
  តួអង្គដែរ ដូច្នេះពួកវាបញ្ចេញស្រមោលពិតលើផ្លូវ។
- **ជាន់ហាង**៖ អគារគ្រប់ប្រភេទ (លើកលែងវត្ត) មានជាន់ក្រោមជាហាង៖ plinth ទាប,
  កញ្ចក់ហាងខ្ពស់ (ភ្លឺពេលយប់), បន្ទះសញ្ញាពណ៌ និង awning លើចិញ្ចើមផ្លូវ។
- **បង្អួចកញ្ចក់**៖ ប៉មខ្ពស់ខ្លះប្រើ curtain wall កញ្ចក់ពេញជាន់ (`kCurtain`)
  ដែលឆ្លុះមេឃតាម fresnel នៅមុំទាប។
- atlas បន្ថែម ២ tile ថ្មី៖ `tile_signs` (បន្ទះសញ្ញាហាង) និង `tile_glasswall`
  (curtain wall), ហើយ `tile_shopglass` ត្រូវបានកែឱ្យងងឹតជាងមុន។

## ផ្ទុះ និងអគារ GLB — v1.7

- **ផ្ទុះ**៖ ប្រព័ន្ធផ្នែក (particle) fire + smoke បង្ហាញជា billboard ពេលឡានបុក
  (speed ធ្លាក់ខ្លាំង) និងមាន demo ២ កន្លែងក្បែរអ្នកលេង។ ប្រើ glow shader បន្ថែម
  (additive) ដើម្បីឱ្យភ្លឺដូចភ្លើង។
- **អគារ GLB**៖ នាំចូល ៤ ម៉ូដែលអគារ CC0 ពី mint.gg (residential, cafe, apartment,
  factory) តាម importer ដែលមានស្រាប់ ហើយគូរជាមួយ shader PBR ដូចឡាន។ ពួកវាត្រូវ
  បានដាក់ក្បែរអ្នកលេងដើម្បីឱ្យ skyline មានភាពខុសគ្នា (GTA-like)។
- កង់វិលត្រូវបានបិទសម្រាប់អគារ (isBuilding) ដើម្បីកុំឱ្យផ្នែកអគារបង្វិល។
- versionCode 8 / versionName 1.7។

## ផែនទីពេញ (full map) — v1.8

- ចុចលើ **minimap** (ជ្រុងខាងលើឆ្វេង) នោះផែនទីភ្នំពេញទាំងមូលបើកពេញអេក្រង់។
- ពេលផែនទីបើក ឡានមិនទទួល input ទេ។ ចុចកន្លែងណាក៏បាន ដើម្បីបិទវិញ។
- ចំណុចលឿង = ទីតាំងឡាន; “N” = ទិសខាងជើង។ ផ្លូវធំពណ៌មាស, ផ្លូវតូចពណ៌ប្រផេះ។
- រូបភាព: `preview/v18_fullmap.png` (ផែនទីពេញ) និង `preview/v18_minimap.png` (minimap + ពាក្យ “TAP MAP”)។
- តេស្តលើ Linux: `PP_FULLMAP=1 /tmp/host_render app/src/main/assets out.ppm 60 21.5`។
- versionCode 9 / versionName 1.8។

## រូបភាពពី engine

`preview/night_street.png`, `preview/night_city.png` និង `preview/day_street.png`
បង្ហាញភ្លើងផ្លូវ ដើមត្នោត និងផ្លូវធ្លាក់ទឹកពេលយប់ (ថតចេញពី renderer ពិត)។

`preview/quality_day.png` និង `preview/quality_dusk.png` បង្ហាញគុណភាពថ្មី (MSAA, ស្រមោល, ចម្ងាយមើលឃើញ ៥២០ ម៉ែត្រ)។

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
    app/src/main/cpp/models.cpp tools/host_sim.cpp -o /tmp/host_sim
/tmp/host_sim app/src/main/assets/map.ppmap
```

វាផ្ទៀងផ្ទាត់៖ ការអាន map, ចំនួនផ្លូវ/អគារ/ទឹក, ការរត់ឡាន ៦០ វិនាទី
(ល្បឿន, ទីតាំង, តម្លៃ finite), ការរុញចេញពីអគារ, ចរាចរណ៍នៅក្នុងតំបន់,
និងការបដិសេធ map ដែលខូច។

## ផ្ទៀងផ្ទាត់ផែនទី និងតំបន់សំខាន់

`tools/check_landmarks.py` ពិនិត្យ 12 ទីតាំងពិតក្នុងភ្នំពេញ ប្រឆាំងនឹង
ទិន្នន័យក្នុង `map.ppmap`៖ ចម្ងាយទៅផ្លូវជិតបំផុត, ចំនួនអគារក្នុង 150 m,
កម្ពស់អគារខ្ពស់បំផុតក្នុង 300 m។

```bash
python3 tools/check_landmarks.py --map app/src/main/assets/map.ppmap \
    --out preview/landmark_map.png
```

លទ្ធផល (v1.3, 9 ធ្នូ 2026): រាល់ទីតាំង 12 មានផ្លូវក្នុង 123 m។
ផ្លូវពិតនៅជុំវិញ Independence Monument និងរចនាសម្ព័ន្ធដំបូល Central Market
ត្រូវនឹងផែនទីពិត។ ព្រលានយន្តហោះជាទីតាំងតែមួយដែលគ្មានផ្លូវក្នុង 120 m
(ផ្លូវជិតបំផុត 123 m) ព្រោះវាជាចំណតយន្តហោះ។

ដើម្បីមើលទីតាំងណាមួយពី engine (ត្រូវការ Mesa llvmpipe):

```bash
/tmp/host_render app/src/main/assets royal.ppm 40 15.5 11.5637 104.9316 -90 120
#                                     assets           out  frames hour lat     lon     deg  alt
```

រូបភាព: `preview/landmarks.png` (8 ទីតាំង), `preview/landmark_map.png`
(ផែនទីពីលើជាមួយសញ្ញាទីតាំង)។

## ដែនកំណត់ដែលដឹង

- **មិនទាន់បានរត់លើទូរស័ព្ទ** — កូដ compile សម្រាប់ arm64 និង armv7, ហើយ
  renderer ពិត (render_gl.cpp) ត្រូវបានរត់លើ host ដោយ Mesa/llvmpipe
  (OpenGL ES 3.2) ដើម្បីផលិតរូបភាពក្នុង `preview/ingame_*.png`។
  អ្វីដែលមិនទាន់ផ្ទៀងផ្ទាត់គឺ៖ ការរត់លើ GPU ទូរស័ព្ទពិត (Adreno/Mali),
  FPS, ការប៉ះអេក្រង់, និងអាកប្បកិរិយាពេលបើក/បិទ app។
  MSAA និង shadow map ត្រូវបានសាកលើ Mesa/llvmpipe (រូបភាពខាងលើ) តែមិនទាន់សាក
  លើ GPU ទូរស័ព្ទពិត (Adreno/Mali) ទេ។ បើ GPU មិនគាំទ្រ MSAA ហ្គេមនឹងបន្ថយដោយខ្លួនឯង។
- ផ្លូវលើស្ពាន (bridge) ត្រូវបានគូររាបស្មើ ដូចផ្លូវធម្មតា។
- ចរាចរណ៍រត់តាមបន្ទាត់ផ្លូវមួយៗ ហើយបត់ត្រឡប់នៅចុងផ្លូវ (មិនមែន AI
  ជ្រើសផ្លូវឆ្លាតវៃ) ហើយមិនមានការប៉ះទង្គិចរវាងឡាននឹងឡានទេ។
- មិនប្រើ Google Maps tiles ព្រោះខុសលក្ខខណ្ឌប្រើប្រាស់របស់ Google។
  ផែនទីនេះមកពី OpenStreetMap ដែលអនុញ្ញាតឱ្យប្រើក្នុង app ដោយបញ្ជាក់
  attribution។
- មិនមានសំឡេង, មិនមានជើងទម្រអគារបន្ថែម។ ភ្លើងផ្លូវពេលយប់មាន តែជាពន្លឺ
  បន្ថែម (additive glow) មិនមែនជាពន្លឺដែលគណនាស្រមោលពិតទេ។
- គំរូមនុស្ស/ឡាន/យន្តហោះ នៅតែបង្កើតដោយកូដ (`models.cpp`)។ មិនទាន់មាន
  asset ខាងក្រៅដែលមានសិទ្ធិចែកចាយក្នុង APK ជំនួសបានទេ។
- រូបភាពមិនដូច GTA V ១០០% ទេ។ ភាពខុសគ្នាសំខាន់៖ អគារជាប្លុកធរណីមាត្រ
  ពី OSM (គ្មានរូបចម្លាក់ facade ពិតលើគ្រប់អគារ), គ្មានកញ្ចក់ឆ្លុះពិត,
  គ្មានពន្លឺផ្លូវដែលបញ្ចេញស្រមោល និងគ្មានរថយន្តម៉ូដែលកម្រិតខ្ពស់។
- គំរូ mint.gg ជាការរចនាសាមញ្ញដែលបង្កើតដោយ Mint (មិនមែនស្កេនឡានពិត)។
  ពួកវាមាន ~19,500 ត្រីកោណ និង texture ៥១២×៥១២។ ដូច្នេះវាល្អជាងម៉ូដែល
  កូដ តែមិនដូចរថយន្តកម្រិត GTA V ទេ។
- ឡានដែលនាំចូលមានកង់វិល និងបញ្ចេញស្រមោលព្រះអាទិត្យ (v1.6)។ កង់ត្រូវបានរក
  ដោយស្វ័យប្រវត្តិពីធរណីមាត្រ ដូច្នេះម៉ូដែលខ្លះអាចមានកង់ខុសបន្តិច។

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

## អគារ GLB ពី mint.gg — v1.9

ដំណើរការ ៣ ជំហាន ដូចគម្រោង Hh៖

1. `tools/fetch_cc0_glb.py` ទាញ GLB CC0 ពី catalogue សាធារណៈរបស់ mint.gg
   ទៅ `assets_src/cc0/` **ពេល build** (មិនមែនពេលរត់លើទូរស័ព្ទ)។
2. `tools/build_glb_pack.py` បំប្លែង GLB ទៅជា `.ppmesh` + `.pptex` របស់ engine
   ក្នុង `app/src/main/assets/models/city/`។
3. `build-apk.sh` (និង `.github/workflows/build-apk.yml`) ដាក់ឯកសារទាំងនោះក្នុង APK
   ហើយពិនិត្យថាមានពិតមុន upload។

C++ អាន `models/city/manifest.txt` ហើយដាក់ម៉ូដែលលើអគារ OSM ពិត (១ ក្នុង ៣)។
ការគូរប្រើ instancing៖ draw call មួយក្នុងមួយម៉ូដែល តែដល់ទៅ ១៨០ អគារ
ក្នុងរង្វង់ ២៦០ m។ ម៉ូដែលក៏បញ្ចេញស្រមោលព្រះអាទិត្យដែរ។

ម៉ូដែលបច្ចុប្បន្ន ១១៖ asian shophouse row, vietnamese tube house,
vietnamese country house, two-storey house, art deco apartment, art deco
skyscraper, angkor wat temple, bayon face tower, covered market hall,
village school, industrial warehouse។ ទំហំ assets ~18 MB។

សាកល្បងលើ host (Mesa)៖ `city models: 21044 of 63544 buildings draw a
downloaded CC0 mesh`។ រូបភាព `preview/v19_watphnom_day.png`,
`preview/v19_watphnom_night.png`, `preview/v19_palace_155.png`។
មិនទាន់សាកលើទូរស័ព្ទពិត — FPS មិនទាន់ដឹង។

## អគារ ឡាន ម៉ូតូ GLB — v2.0

ដំណើរការដូច v1.9 តែធំជាង៖ ពេល build ទាញ ៦៤ ម៉ូដែល CC0 (៥២ អគារ + ១២
យានយន្ត) រួច cook ជា `.ppmesh`/`.pptex` ទំហំ texture ៣៨៤ px។ assets/models/city
= ~១៦៦ MB, APK ~៩៥ MB។

- `models/city/manifest.txt` — អគារ (shop, house, apartment, tower, temple,
  market, school, industrial)។
- `models/city/cars.txt` — ឡាន និងម៉ូតូពិត (`veh_*`) ជាមួយប្រវែងគិតជាម៉ែត្រ។
- ឡានចរាចរណ៍ជិតកាមេរ៉ាជ្រើសម៉ូដែលពិតតាម hash។
- ឡាន/ម៉ូតូចត់ចត់តាមគែមផ្លូវ៖ គណនាម្ដងពេល load (១២០ ០០០ កន្លែង)
  ហើយគូរតែក្នុង ១៧០ m ជុំវិញកាមេរ៉ា។
- ម៉ូដែលស គ្មាន texture ត្រូវរំលងពេល cook។ ឈ្មោះបែប រ៉ូម៉ាំង/ឥណ្ឌា/ជប៉ុន
  ត្រូវដកចេញ ដើម្បីកុំឱ្យខុសពីទីក្រុងភ្នំពេញ។

ផែនទី: `map.ppmap` គ្របដណ្ដប់ ~២៩ × ២៧ km (ភ្នំពេញទាំងមូល), ៦៣ ៥៤៤
អគារពិតពី OSM។ ហ្គេមមិនប្រើរូបភាព Google Maps ទេ (សិទ្ធិផ្ដាច់មុខ) — ប្រើ
geometry OSM ដែលមានសិទ្ធិ ODbL។

## Open world ដើរលើជើង និងហែលទឹក — v2.1

- **ចុះពីលើឡាន**៖ ចុចប៊ូតុ EXIT (ពេលបើកឡាន) ឬ ENTER CAR (ពេលដើរ)។
  ឡាននៅកន្លែងដែលឈប់; ដើរទៅជិតឡានណាមួយក៏ចូលបាន។
- **ដើរ / រត់ / លោត**៖ stick ឆ្វេងសម្រាប់ដើរ, ប៊ូតុ RUN សម្រាប់រត់ (៦.៦ m/s),
  ប៊ូតុ JUMP សម្រាប់លោត។
- **ហែលទឹក**៖ ពេលចូលទឹក (ទន្លេសាប/ទន្លេមេគង្គ/បឹង) ហ្គេមប្តូរទៅ mode ហែល
  (យឺតជាង, គ្មានលោត) ហើយ HUD បង្ហាញ SWIMMING។ ឡានមិនអាចបើកចូលទឹកបានទេ។
- **មនុស្សពេញទីក្រុង**៖ ៥២០ នាក់ បែងចែកក្នុង ៤២០ m ជុំវិញ; ពេលដើរដល់ចុងផ្លូវ
  ពួកគេប្តូរទៅផ្លូវផ្សេង (មិនដើរទៅមកកន្លែងតែមួយទៀត)។
- **ការប៉ះទង្គិច**៖ ឡាននិងមនុស្សរុញចេញពីគ្នា, គ្មានការលុបចេញពីហ្គេម, គ្មាន NaN។
  ឡានដែលឃ្លាតឆ្ងាយលើស ៣៨០ m ទើបផ្លាស់ទៅផ្លូវថ្មី។
- ម៉ូដែល GLB ១៤៨ (១៣៦ អគារ + ១២ យានយន្ត), texture ៥១២ px។

សាកល្បងលើ host៖ `PP_ONFOOT=1 host_render ...` និង `PP_ONFOOT=1 PP_EXACT=1`
នៅកូអរដោនេទន្លេ ដើម្បីមើល mode ហែល។

## ទីក្រុងធំ — v2.4 (អគារ ៥០០, ដើមឈើ ៦០, វត្ថុលម្អ ៤៨)

- **អគារ/ផ្ទះ GLB ៥០០ ម៉ូដែល** ទាញពី Mint CC0៖ ផ្ទះ ១៥៥, ហាង ៣៦, ប៉ម ៤៣,
  អគារទូទៅ ២៦៦។ (បញ្ជី CC0 មានតែ ៥៩៣ អគារ realistic; ដូច្នេះចំនួនតាមប្រភេទ
  គឺតាមអ្វីដែលមានពិត ហើយបំពេញឱ្យគ្រប់ ៥០០ ដោយអគារទូទៅ។)
- **ដើមឈើ ៦០ ម៉ូដែល** (បាត់/ដូង ១១ + ដើមឈើទីក្រុង ៤៥) និង **វត្ថុលម្អ ៤៨**
  (កៅអី, តំភ្លើង, ស្លាក, ធុងសំរាម, ទូក)។ កូដដាក់វាជាប់ដៃផ្លូវ និងលើទឹក។
- **Streaming**៖ ម៉ូដែលឡើងទៅ GPU តែពេលកាមេរ៉ាខិតមកជិត (អតិបរមា ៨០)
  ហើយបញ្ចេញវិញពេលឃ្លាតទៅ។ ៦០០ ម៉ូដែលមិននៅក្នុង memory ទាំងអស់ទេ។
- Texture ២៥៦ px; assets/models/city ≈ ១.២ GB (APK ~១.២ GB)។

## មនុស្សខ្មែរ ៣០០ នាក់ និងអ្នកបើកបរ — v2.2

- តួអង្គដើរត្រូវសាងឡើងវិញជា **ដុំមូល** (cylinder) មិនមែនប្រអប់ទៀតទេ៖
  ដងខ្លួន, ដៃ, ជើង, ក, និងក្បាល។ ជើងនិងដៃនៅមាន bone ដើរញ័រពេលដើរ។
- **៣០០ វ៉ារ្យ៉ង់** (`kPedVariants = 300`) ជាមួយស្បែកខ្មែរ (ត្នោតស្រាល → ត្នោតចាស់),
  អាវពណ៌, ក្រមាជុំវិញក, សំពត់/ស្រោមជើងវែង, មួក, កាបូបស្ពាយ។
- **អ្នកបើកបរ**៖ ឡានចរាចរណ៍នីមួយៗក្នុង ១៣០ m មានតួអង្គអង្គុយនៅកៅអីស្តាំ
  (ប្រទេសកម្ពុជាបើកខាងស្តាំ)។
- ម៉ូតូ/ស្កូតឺ GLB ៣ ម៉ូដែល នៅក្នុងចរាចរណ៍ និងចតតាមដៃផ្លូវ។

## ផ្ទាំងចាប់ផ្តើម និងទីតាំងសំខាន់ — v2.6

![ផ្ទាំងចាប់ផ្តើម](preview/v26_title.png)

- **ផ្ទាំងចាប់ផ្តើម**៖ សាងដោយ HUD quad និង font 5x7 ក្នុងកូដ — គ្មានរូបភាពបន្ថែម។
  មានមេឃព្រះអាទិត្យលិច, skyline, ទង់ជាតិ, និងប៊ូតុង TAP TO START។ ហ្គេមឈប់
  នៅខាងក្រោយ ហើយចាប់ផ្តើមតែពេលចុច។
- **ទីតាំងពិត ១០ កន្លែង** ដាក់តាមកូអរដោនេ OpenStreetMap ដូចគ្នានឹងផែនទី
  (បម្លែង lat/lon → ម៉ែត្រដូច `tools/import_map.py`):

| ទីតាំង | lat, lon | ម៉ូដែល CC0 ជំនួស |
|---|---|---|
| វត្តភ្នំ | 11.57633, 104.92306 | golden-temple |
| ព្រះបរមរាជវាំង | 11.56370, 104.93100 | mysore-palace |
| វត្តព្រះកែវមរកត | 11.56290, 104.93170 | nepali-pagoda-temple |
| វិមានឯករាជ្យ | 11.55647, 104.92822 | big-wild-goose-pagoda |
| ផ្សារធំថ្មី | 11.56960, 104.92190 | covered-market-hall |
| វត្តនគរវត្ត (Vattanac) | 11.57360, 104.91890 | glass-skyscraper-tower |
| NagaWorld | 11.55330, 104.94170 | casino-building |
| ពហុកីឡដ្ឋានជាតិអូឡាំពិក | 11.55860, 104.91260 | football-stadium |
| ស្ថានីយរថភ្លើងភ្នំពេញ | 11.57230, 104.91890 | brick-train-station |
| អាកាសយានដ្ឋានភ្នំពេញ | 11.54650, 104.84410 | airport-terminal-building |

- ប្រអប់អគារ OSM ក្នុងរង្វង់ ៤៥–៩៥ ម៉ែត្រជុំវិញទីតាំងត្រូវដកចេញ ដើម្បីឱ្យម៉ូដែល
  មិនលាក់នៅខាងក្រោយ។
- **មិនដូចគ្នា**៖ អគារ GLB មានទំហំប្រែ ±៨% និងមុំប្រែ ±៣° តាមលេខសម្គាល់;
  ដើមឈើមានពណ៌ប្រែប្រួល។

![វត្តភ្នំ](preview/v26_wat2.png)

![ព្រះបរមរាជវាំង](preview/v26_palace.png)

![វិមានឯករាជ្យ](preview/v26_indep.png)

**ដែនកំណត់**៖ ម៉ូដែលទាំងនេះជា GLB CC0 ដែលជិតបំផុតតាមប្រភេទ — មិនមែនចម្លង 1:1
នៃស្ថាបត្យកម្មខ្មែរទេ។ កូអរដោនេត្រូវ ១០០% តាម OSM ប៉ុន្តែរូបរាងម៉ូដែលជា
ការជំនួស។ ផ្លូវនៅជា mesh បង្កើតដោយកូដតាម OSM (គ្មាន GLB ផ្លូវ CC0 ត្រឹមត្រូវ)។
ហ្គេមមិនបានសាង APK ក្នុងវគ្គនេះទេ (គ្មាន NDK); រូបទាំងនេះមកពី host renderer។

## ទីតាំង ២២ កន្លែង និងប៊ូតុង PLACE — v2.7

![ទីតាំងទាំង ២២](preview/tour_sheet.png)

- **ទីតាំងពិត ២២** ក្នុង `app/src/main/cpp/landmarks.h` (lat/lon ពី OSM/Google place
  data)។ ម៉ូដែល GLB CC0 + កូដ C++ ដាក់វត្ថុជុំវិញ (ដើមរប៉ុន្មាន ទង់ ការចតឡាន
  ផ្លាកហាង) ដើម្បីអោយទីតាំងមើលទៅដូចកន្លែងពិត។
- **ប៊ូតុង PLACE**៖ ចុចម្តង = ឡានទៅផ្លូវជិតបំផុតនៃទីតាំងបន្ទាប់ ហើយបែរមុខទៅ
  ទីតាំងនោះ។ ចុច ២២ ដង = ដើរមើលគ្រប់ទីក្រុង ពីតំបន់មួយទៅតំបន់មួយ។
- **ឈ្មោះខណ្ឌ**៖ HUD ខាងលើបង្ហាញខណ្ឌជិតបំផុត (ឧ. KHAN DAUN PENH) និង
  ទីតាំងជិតបំផុត + ចម្ងាយ។

| ទីតាំង | lat, lon | ម៉ូដែល |
|---|---|---|
| វត្តភ្នំ | 11.57633, 104.92306 | golden-temple |
| ព្រះបរមរាជវាំង | 11.56370, 104.93100 | mysore-palace |
| វត្តព្រះកែវមរកត | 11.56290, 104.93170 | nepali-pagoda-temple |
| សារមន្ទីរជាតិ | 11.56550, 104.92928 | museum-exhibition-hall |
| វត្តឧណ្ណាលោម | 11.56806, 104.92972 | angkor-wat-temple |
| ផ្សាររាត្រី | 11.57405, 104.92719 | open-air-street-market |
| ផ្សារធំថ្មី | 11.56960, 104.92190 | covered-market-hall |
| Vattanac Capital | 11.57360, 104.91890 | glass-skyscraper-tower |
| Exchange Square | 11.57380, 104.91780 | glass-office-building |
| ស្ថានីយរថភ្លើង | 11.57230, 104.91890 | brick-train-station |
| វិមានឯករាជ្យ | 11.55647, 104.92822 | big-wild-goose-pagoda |
| វត្តបទុមវតី | 11.55944, 104.93167 | golden-temple |
| ពហុកីឡដ្ឋានអូឡាំពិក | 11.55860, 104.91260 | football-stadium |
| សារមន្ទីរ Tuol Sleng | 11.54934, 104.91766 | modern-school-building |
| ផ្សារទូលទំពូង | 11.54081, 104.91437 | open-air-street-market |
| NagaWorld | 11.55330, 104.94170 | casino-building |
| កោះពេជ្រ | 11.54650, 104.94035 | arc-de-triomphe |
| AEON Mall ១ (សុធារស) | 11.54800, 104.93340 | supermarket-with-parking-lot |
| AEON Mall សែនសុខ | 11.59888, 104.88458 | shopping-mall-building |
| AEON Mall មានជ័យ | 11.48409, 104.91818 | modern-shopping-mall |
| Chip Mong 271 Mega Mall | 11.52591, 104.92335 | shopping-mall-building |
| អាកាសយានដ្ឋានភ្នំពេញ | 11.54650, 104.84410 | airport-terminal-building |

- **ពិនិត្យ**៖ `python3 tools/check_landmarks.py --map app/src/main/assets/map.ppmap --out preview/landmark_map.png`
  បញ្ជាក់ថាទីតាំងទាំង ២២ មានផ្លូវក្នុងផែនទីក្នុង ១២០ m (លទ្ធផលចុងក្រោយ: ទាំងអស់ជាប់)។
- **មើលម្តងមួយ**៖ `PP_TOUR=1 /tmp/host_render app/src/main/assets preview/tour.ppm 30 15.5`
  សរសេរ `tour_00..21.ppm` (រូបមួយក្នុងមួយទីតាំង)។

**ដែនកំណត់ v2.7**៖ ផ្លូវនៅតែជា mesh តាម OSM (គ្មាន GLB ផ្លូវក្លែង)។ ម៉ូដែល
GLB ជា CC0 ជិតបំផុតតាមប្រភេទ — មិនមែន 1:1 នៃស្ថាបត្យកម្មខ្មែរ។ មិនបានបន្ថែម
រូបភាព Google (គ្មាន license)។ ផ្លូវឡើងចុះ (slope) មិនទាន់មាន។ មិនបានសាង APK
ក្នុងវគ្គនេះ (គ្មាន NDK)។

**Poly Haven (v2.8)**៖ បន្ថែម model ចូលពី Poly Haven (polyhaven.com, CC0 1.0) —
ចង្កៀងផ្លូវ, បំពង់ទឹក, ប្រអប់អគ្គីសនី, បង្គោលភ្លើង, របង, ទ្វារដែក, រុក្ខជាតិ,
facade អគារ apartment និង factory។ `tools/fetch_polyhaven.py` download ពី
dl.polyhaven.org ពេល build ហើយ pack ជា GLB; `tools/build_glb_pack.py` cook ជា
.ppmesh/.pptex។ targetH (កម្ពស់ពិត) ត្រូវបានប្រើសម្រាប់ prop នីមួយៗ។

## Google Colab: OSM → PBR → Blender Bake → APK

Notebook: `colab/PhnomPenhDrive_Pipeline.ipynb`

Pipeline នេះធ្វើការទាំងអស់ក្នុង Colab (CPU គឺគ្រប់គ្រាន់)៖

1. ទាញ **OpenStreetMap** (`cambodia-latest.osm.pbf`) → កាត់ភ្នំពេញ → `assets/map.ppmap`
   (ផ្លូវ, អគារ, ស្ពាន, ទឹក)។
2. ទាញ **CC0 PBR** ពី mint.gg និង Poly Haven (ឥដ្ឋ, បេតុង, កញ្ចក់, កៅស៊ូ)។
3. (ស្រេចចិត្ត) **Blender Bake** AO ចូល texture ដោយ `tools/blender_bake.py`។
4. ដំឡើង Android SDK + NDK ក្នុង Colab → `build-apk.sh` → `PhnomPenhDrive.apk`។
5. បង្កើត ZIP (source) និង APK សម្រាប់ទាញយក។

ចំណាំ: មិនប្រើ Google Maps tile ទេ ព្រោះ Google ToS ហាមទាញ tile ធ្វើ game map។
ផែនទីមកពី OSM (ODbL 1.0) ដែលជាផ្លូវត្រឹមត្រូវ។

## បន្ទាត់តែមួយក្នុង Google Colab

បើក Colab ថ្មី រួចដាក់ cell នេះ៖

```python
!curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-start.sh | sh
```

វាធ្វើដោយស្វ័យប្រវត្តិ៖ clone repo → ទាញ OSM → កាត់ភ្នំពេញ → ទាញ CC0 PBR →
ដំឡើង Android SDK + NDK → build APK → បង្កើត ZIP → ទាញយក។
ឯកសារនៅ `/content/out/PhnomPenhDrive.apk` និង `PhnomPenhDrive_game.zip`។

## ម៉ាឡេស៊ី → 3D GLB (Colab បន្ទាត់តែមួយ)

បើក Colab ថ្មី រួចដាក់ cell នេះ៖

```python
!curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-glb.sh | sh
```

វាទាញ OSM ម៉ាឡេស៊ី (Geofabrik) → លើកអគារជា 3D តាមកម្ពស់ពិត → សរសេរ
`/content/out/malaysia_3d.glb` → ទាញយកចូលកុំព្យូទ័រ។ តំបន់លំនាំដើមគឺ កូឡាឡាំពួរ។

ពេលចប់ វាបើក web viewer តូចមួយ ហើយបង្ហាញ link ។ ចុច link នោះ
ដើម្បីមើល model 3D ក្នុង browser និងចុច "Download GLB" យកឯកសារ។
មិនត្រូវការ account, API key ឬការបង់ប្រាក់ទេ។ គ្មាន limit ពី script។
ចង់ប្តូរ port ដាក់ `PP_PORT=8080`; ចង់បិទ viewer ដាក់ `PP_NO_SERVE=1`។
ប្តូរតំបន់ដោយ `PP_PLACE=penang|johor|malaysia` ឬ `PP_BBOX="south,west,north,east"`។

ឯកសារ GLB បើកបានក្នុង Blender, Windows 3D Viewer, ឬ website ណាមួយដែលអាន glTF 2.0។
អគារមានជញ្ជាំង និងដំបូលរាបស្មើ។ ពណ៌បែងចែកតាមប្រភេទអគារ។

```bash
python3 tools/osm_to_glb.py --pbf /content/malaysia-latest.osm.pbf \
    --out /content/out/malaysia_3d.glb \
    --south 3.05 --west 101.60 --north 3.24 --east 101.78
```

ទិន្នន័យ OSM ជារបស់ © OpenStreetMap contributors, ODbL 1.0។ ពេលផ្សាយ GLB
សូមរក្សាបន្ទាត់ credit នេះ (វានៅក្នុង `asset.copyright` របស់ឯកសារ)។

## រូបភាព → 3D GLB (upload រូប, Colab បន្ទាត់តែមួយ)

បើក Colab ថ្មី (ជ្រើស GPU: Runtime → Change runtime type → T4 GPU) រួចដាក់ cell នេះ៖

```python
!curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
```

វាបើកប្រអប់ upload។ ជ្រើសរូបមួយ (JPG ឬ PNG)។ បន្ទាប់មកវាធ្វើ៖

1. ដំឡើង TripoSR — model ឥតគិតថ្លៃ (MIT) ដែលបំប្លែងរូបមួយទៅ 3D។
2. ទាញ weight ប្រហែល 1.7 GB (លើកដំបូងតែម្តង)។
3. បំប្លែងរូបទៅ 3D (1–3 នាទីលើ GPU)។
4. បិទភ្ជាប់ texture (2048 px) ដាក់លើម៉ូដែល។
5. តម្រង់ម៉ូដែលសម្រាប់ហ្គេម៖ បាតជើងនៅ y = 0, កណ្តាលនៅ x = 0, z = 0,
   ទំហំ 1 ម៉ែត្រ (កែដោយ `PP_SIZE`)។
6. សរសេរ `/content/out/photo_3d.glb` និងបើក viewer។
7. បង្ហាញ link `CLICK HERE TO SEE THE 3D MODEL: ...`។ ចុច link ដើម្បីមើល
   ក្នុង browser និងចុច "Download GLB" យកឯកសារ (ឯកសារក៏ចុះមកស្វ័យប្រវត្តិដែរ)។

គ្មាន account, គ្មាន API key, គ្មានការបង់ប្រាក់។ គ្មាន limit ពី script។

គន្លឹះ៖ ប្រើរូបដែលមានវត្ថុតែមួយ និង background សាមញ្ញ។ បើ GPU ទំនេរ
script ប្រើ CPU ដែលយូរជាង (ប្រហែល ១០ នាទី)។ បើរូបមាន background ស្អាតរួច
ហើយ ដាក់ `PP_NO_RMBG=1` ដើម្បីរហ័ស។

```bash
!PP_IMAGES=3 curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
!PP_IMAGE=/content/a.jpg curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
!PP_MC_RES=320 PP_TEX_RES=4096 curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
!PP_SIZE=2.0 curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-image3d.sh | sh
```

ដើម្បីឲ្យដូចរូបដើមជាងនេះ៖ ប្រើរូបដែលមានវត្ថុតែមួយ ថតពីចំហៀងត្រង់ៗ
background សាមញ្ញ។ ដាក់ `PP_MC_RES=320` និង `PP_TEX_RES=4096` បើ GPU នៅទំនេរ។
ម៉ូដែលមកពីរូបមួយសន្លឹក មិនអាចដូចរូបដើម 100% បានទេ — ផ្នែកខាងក្រោយ
ដែលរូបមើលមិនឃើញ គឺ TripoSR គូរបន្ថែម។

## ដើមឈើពី Sentinel-2 (ឥតគិតថ្លៃ)
ហ្គេមដាក់ដើមឈើតាមកន្លែងដែលមានរុក្ខជាតិពិត។ ទិន្នន័យមកពី
**Sentinel-2** (Copernicus/ESA) ដែលឥតគិតថ្លៃ និងឥតកំណត់។

```bash
python3 -m pip install --break-system-packages rasterio
python3 tools/fetch_sentinel.py --out app/src/main/assets/veg.bin \
    --preview preview/veg_city.png
```

- វាទាញរូប B04 (ក្រហម) និង B08 (NIR) ពី Earth Search STAC។ គ្មាន key។
- គណនា NDVI → សរសេរ `veg.bin` (ក្រឡា ២០ ម៉ែត្រ)។
- Engine អាន `veg.bin` ហើយដាក់ដើមឈើលើក្រឡាដែលមានរុក្ខជាតិ។
- វារំលងផ្លូវ និងអគារ។
- បើគ្មាន `veg.bin` ហ្គេមនៅតែដើរ។ ដើមឈើនៅតាមផ្លូវតែប៉ុណ្ណោះ។

ចំណាំ: ក្រឡា ២០ ម៉ែត្រ។ វាបង្ហាញតំបន់បៃតង មិនមែនដើមឈើម្តងមួយៗទេ។
