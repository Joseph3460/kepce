# Kepçe

Linux için indirme yöneticisi. Dosyaları aynı anda birden çok bağlantıyla indirir, kesilen indirmeyi kaldığı yerden sürdürür.

![Kepçe penceresi](docs/rapor/asamalar/02-arayuz/3-liste.png)

> **Erken aşama:** Pencereli arayüz ve komut satırı aracı çalışıyor. Tarayıcı eklentisi, video indirme düğmesi ve zamanlama henüz yok.

## Derleme

Gerekenler: C++20 derleyicisi, CMake, Ninja, libcurl, SQLite, Qt 6.7+, Kirigami. Testler için ayrıca Python 3.
Arayüzsüz derlemek için `-DKEPCE_GUI=OFF -DBUILD_TESTING=OFF` kullan.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix ~/.local   # uygulama menüsüne ekler
```

Testleri istemiyorsan ilk komuta `-DBUILD_TESTING=OFF` ekle.

## Komut satırı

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
