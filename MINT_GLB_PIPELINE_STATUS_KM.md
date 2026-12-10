# Hh Mint GLB → Game Runtime Models

កំណែនេះដោះស្រាយបញ្ហាសំខាន់ពីមុន៖ GLB ត្រូវបាន download និងដាក់ក្នុង APK ប៉ុណ្ណោះ ប៉ុន្តែ OpenGL renderer របស់ Game មិនអាចគូរឯកសារ GLB ដោយផ្ទាល់បានទេ។

## អ្វីដែលបានកែ
- GitHub Actions ទាញ GLB models មនុស្ស និងរថយន្តពី Mint catalog ដោយ retry និងពិនិត្យ signature។
- បន្ថែម `tools/convert_mint_glb.py` ប្រើ trimesh ដើម្បីបម្លែង geometry GLB ទៅ format ដែល engine មានស្រាប់ (`PPMESH01` / `PPPK0001`)។
- បង្កើត `human_real.ppmesh`, `human_pack.pppack`, `vehicle_pack.pppack` មុន Gradle build ដូច្នេះ renderer អាច load geometry ពេលចាប់ផ្តើម Game ដោយមិនត្រូវការ Internet។
- Vehicle pack មាន 3 LOD slots ដើម្បីឱ្យ renderer អាចជ្រើស LOD ដោយមិនបាន mesh ទទេ។ ម៉ូដែលធំពេកត្រូវបាន decimate ក្នុង CI ដើម្បីគោរព 16-bit index limit។
- បើគ្មាន texture atlas ពិសេសសម្រាប់ GLB pack នឹងប្រើ atlas actor/car ដែលមានស្រាប់ ដើម្បីកុំឱ្យលក្ខខណ្ឌ texture=0 រារាំងការបង្ហាញ model។
- APK verification ពិនិត្យទាំង source GLB និង runtime-native mesh files។

## ចំណាំសំខាន់
- GLB models ត្រូវបានបម្លែងជា static geometry។ តួអង្គ GLB បច្ចុប្បន្នជាម៉ូដែល static (root transform/bob ប៉ុណ្ណោះ); GLB skeleton/skin animation និង PBR materials មិនទាន់ត្រូវបាន import ទេ។
- រថយន្ត GLB ប្រើ geometry និង texture atlas របស់ game បច្ចុប្បន្ន; wheel physics/animation នៅតែគ្រប់គ្រងដោយ engine។
- ដើមឈើ និងទឹកប្រើ EnvironmentMeshLibrary និង Water shader ដែលមានស្រាប់ក្នុង engine (មាន LOD ដើមឈើ, foliage shading និង animated water/reflection)។
- Models ទាញពី catalog អាចផ្លាស់ប្តូរ។ ត្រូវពិនិត្យ license របស់ model នីមួយៗមុនចែកចាយ APK។
- មិនអាចធានាថា CI build នឹងជោគជ័យទេ ប្រសិនបើ Mint catalog/URLs ឬ dependency host មិនអាចប្រើបាន។ Workflow នឹងឈប់ ប្រសិនបើ conversion ឬ verification បរាជ័យ។
