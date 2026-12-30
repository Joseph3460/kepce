# Kepçe

Linux için indirme yöneticisi. Dosyaları aynı anda birden çok bağlantıyla indirir, kesilen indirmeyi kaldığı yerden sürdürür.

> **Erken aşama:** Şu an yalnızca indirme motoru ve komut satırı aracı var. Pencereli arayüz, tarayıcı eklentisi ve video indirme düğmesi yapım aşamasında.

## Derleme

Gerekenler: C++20 derleyicisi, CMake, Ninja, libcurl, SQLite. Testler için ayrıca Qt 6 ve Python 3.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Testleri istemiyorsan ilk komuta `-DBUILD_TESTING=OFF` ekle.

## Kullanım

```sh
build/cli/kepce-cli https://ornek.com/dosya.zip
build/cli/kepce-cli -d ~/İndirilenler -n 16 --limit 5M URL1 URL2
build/cli/kepce-cli --resume    # yarım kalanları sürdür
build/cli/kepce-cli --restart   # sunucuda değişmiş olanları baştan indir
build/cli/kepce-cli --clear     # yarım kalanları sil
```

Ctrl+C ile durdurulan indirme `--resume` ile sürer. İndirme bitene kadar dosyanın adı `.kepce-part` ile biter.

Parçalı indirme, sunucu bağlantı başına hızı sınırladığında işe yarar. İnternet hattın zaten doluysa hızlandırmaz.

## Test

```sh
tests/run_all.sh
```
