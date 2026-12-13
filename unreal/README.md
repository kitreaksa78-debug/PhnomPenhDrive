# Phnom Penh Drive — Unreal Engine + Google 3D Tiles

Folder នេះជា project Unreal ត្រៀមរួច។ វាប្រើ Google Photorealistic 3D Tiles
ដើម្បីបង្ហាញភ្នំពេញដូចពិត។

**សំខាន់៖ ខ្ញុំមិនបាន build ឬសាក project នេះទេ។** Unreal Engine មិនមានក្នុង VM។
Disk ក្នុង VM មាន ១៣ GB។ UE ត្រូវការ ~១០០ GB។ ដូច្នេះត្រូវធ្វើនៅលើកុំព្យូទ័រអ្នក។

## តម្រូវការ

| អ្វី | ប៉ុន្មាន |
|---|---|
| Unreal Engine | 5.6 ឬ 5.7 ឬ 5.8 |
| Disk ទំនេរ | ~១០០ GB |
| Cesium for Unreal | v2.32.0 (Apache-2.0, ឥតគិតថ្លៃ) |
| Google Maps API key | ត្រូវការ billing account |
| Internet | ត្រូវការពេលលេង (tile stream) |

## ជំហាន

1. ដំឡើង **Epic Games Launcher** ហើយដំឡើង **UE 5.6**។

2. ទាញ plugin Cesium៖

   ```bash
   bash unreal/fetch_cesium_plugin.sh 56
   ```

   ឬទាញដោយដៃពី
   `https://github.com/CesiumGS/cesium-unreal/releases/tag/v2.32.0`
   រួចដោះ zip ទៅ `unreal/PhnomPenhDrive/Plugins/CesiumForUnreal`។

3. យក **Google Maps Platform API key**៖
   - បើក https://console.cloud.google.com
   - បើក **Map Tiles API**
   - បង្កើត API key
   - key នេះជារបស់អ្នក។ កុំដាក់ក្នុង git។

4. បើក `unreal/PhnomPenhDrive/PhnomPenhDrive.uproject`។

5. រត់ script ដើម្បីសាងសង់ level៖
   - ក្នុង editor៖ **Tools → Execute Python Script…**
   - ជ្រើស `unreal/setup_level.py`
   - ឬក្នុង console៖ `py "<path>/unreal/setup_level.py"`
   - ដាក់ key ជា environment variable `PP_GOOGLE_KEY` មុនបើក editor។

6. ចុច **Play**។ អ្នកនឹងឃើញភ្នំពេញជា 3D។

7. បន្ថែមឡាន (ស្រេចចិត្ត)៖ **Add → Vehicle** ពី Vehicle template
   ឬ Third Person pawn។

8. Build APK (Android)៖
   - ដំឡើង Android Studio + SDK + NDK + JDK 17
   - **Edit → Project Settings → Platforms → Android SDK**
   - **Platforms → Android → Package Project**
   - ត្រូវការ keystore សម្រាប់ sign

## ដែនកំណត់ដែលអ្នកត្រូវដឹង

- **មិនអាច 100% ដូចពិតបានទេ។** 3D tile ជា photogrammetry។ វាមានស្នាម និងខូចខ្លះ។
- **APK ត្រូវការ internet។** Google ហាម cache និង offline។ ដូច្នេះហ្គេមមិនដើរដោយគ្មាន net ទេ។
- **ត្រូវបង្ហាញ logo Google** និង attribution។
- **គិតថ្លៃតាម session។** មើលតម្លៃនៅ Google Maps Platform pricing។
- **ខ្ញុំមិនបានផ្ទៀងផ្ទាត់ថា ភ្នំពេញមាន 3D tile គ្របលើទេ។** សាកមើលជាមុន។
- **ហាមគូស ឬទាញ model ចេញពី tile** ដើម្បីធ្វើ game asset ផ្ទាល់ខ្លួន។

## ហេតុអ្វីមិនប្រើ engine ចាស់ (C++/OpenGL ES)

Engine ចាស់ក្នុង folder មេមិនអាចអាន 3D Tiles បានទេ។
វាត្រូវការ 3D Tiles renderer + Google key + internet។
ការសរសេរវាឡើងវិញធំជាងការប្រើ Cesium ជាមួយ Unreal។
