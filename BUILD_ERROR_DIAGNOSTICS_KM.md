# ការបង្ហាញ Build Error ឱ្យច្បាស់ (Khmer)

ZIP នេះកែ GitHub Actions workflow ដើម្បីរក្សា Gradle output ពេញលេញ និងបង្ហាញមូលហេតុដែល Build បរាជ័យ។ វាមិនអះអាងថាបានកែ root cause នៃ Build failure បច្ចុប្បន្នទេ ព្រោះ Screenshot ដែលបានផ្ញើបង្ហាញតែផ្នែកចុងក្រោយនៃ stack trace ហើយមិនមាន `What went wrong` ឬ `Caused by` ដំបូងឡើយ។

## អ្វីដែលបានបន្ថែម
- `--console=plain` ដើម្បីឱ្យ log អានងាយលើ GitHub Mobile។
- រក្សា output ទាំងអស់ក្នុង `build-release.log`។
- ពេល Build បរាជ័យ បង្ហាញ error markers និង 120 បន្ទាត់ចុងក្រោយក្នុង job log។
- Upload artifact `PhnomPenhDrive-Gradle-Diagnostics` ជានិច្ច ទោះ Build បរាជ័យក៏ដោយ។

## បន្ទាប់ពី Push
1. បើក GitHub → Actions → run ថ្មី។
2. បើ Build បរាជ័យ សូមទាញយក artifact `PhnomPenhDrive-Gradle-Diagnostics`។
3. ផ្ញើ `build-release.log` ឬ Screenshot ចាប់ពី `FAILURE: Build failed` / `What went wrong` / `Caused by` មក។

ពេលមាន error ដើមពេញលេញ ទើបអាចកែបញ្ហា Gradle/Java/Kotlin/NDK/Assets តាមមូលហេតុពិត មិនមែនកែដោយស្មាន។
