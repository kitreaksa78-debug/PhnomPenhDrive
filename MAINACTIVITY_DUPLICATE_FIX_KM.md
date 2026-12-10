# ការកែបញ្ហា MainActivity ស្ទួន

- កំហុសក្នុង Gradle Diagnostics គឺ `CLASSIFIER_REDECLARATION` នៅ `:app:compileReleaseKotlin`។
- កំណែ ZIP នេះមាន `class MainActivity : ComponentActivity()` តែមួយ នៅ `app/src/main/java/com/phnompenh/drive/MainActivity.kt`។
- មិនមាន `MainActivity : NativeActivity` ស្ទួនក្នុង source Kotlin ដែលបានផ្ដល់ទេ។
- AndroidManifest ត្រូវបានកែឱ្យប្រើ `android:name=".MainActivity"` ហើយដក `package` attribute ចាស់ចេញ។
- GitHub Actions មាន preflight check ដើម្បីបញ្ឈប់ build ជាមួយសារច្បាស់ ប្រសិនបើមាន MainActivity ស្ទួន ឬ Manifest មិនចង្អុលទៅ Activity ត្រឹមត្រូវ។

ចំណាំ៖ នេះជាការផ្ទៀងផ្ទាត់ source និងកែ workflow/manifest។ មិនមែនជាការអះអាងថាបានរត់ Android Release build ឬសាកល្បងលើឧបករណ៍ HONOR ទេ។
