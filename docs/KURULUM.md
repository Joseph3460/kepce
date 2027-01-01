# Kurulum

| İşletim sistemi | Durum |
|---|---|
| [Linux](#linux) | Çalışıyor |
| [Windows](#windows) | Deneme sürümü |
| [macOS](#macos) | Henüz yok |

## Linux

### Hazır paket (önerilen)

[Sürümler sayfasından](https://github.com/Joseph3460/kepce/releases) sistemine uygun dosyayı indir. İndirdiğin klasörde uçbirimi aç ve komutu çalıştır; gereken programlar kendiliğinden kurulur.

| Sistem | Dosya | Komut |
|---|---|---|
| Debian 13, Ubuntu 26.04 | `…-debian-ubuntu.deb` | `sudo apt install ./Kepce-*-debian-ubuntu.deb` |
| Fedora 44 | `…-fedora.rpm` | `sudo dnf install ./Kepce-*-fedora.rpm` |
| Arch, CachyOS, Manjaro | `…-arch.pkg.tar.zst` | `sudo pacman -U ./Kepce-*-arch.pkg.tar.zst` |

- **Güncelleme:** tepsideki Kepçe'den **Çık** de, yeni dosyayı aynı komutla kur.
- **Kaldırma:** `sudo apt remove kepce`, `sudo dnf remove kepce` veya `sudo pacman -R kepce`. İndirdiklerin, ayarların ve geçmişin kalır.

Kurduktan sonra uygulama menüsünden **Kepçe**'yi aç ve [tarayıcı eklentisini kur](REHBER.md#tarayıcı-eklentisi). Ubuntu 24.04 ve Linux Mint 22'de Qt sürümü eski olduğu için çalışmaz.

### Kaynaktan derleme

Yukarıdaki paketler sana uymuyorsa. Qt 6.7 veya yenisi gerekir.

### 1. Gerekenleri kur

**Arch, CachyOS, Manjaro**

```sh
sudo pacman -S --needed git gcc cmake ninja zip curl sqlite qt6-base qt6-declarative qt6-svg \
  kirigami prison qqc2-desktop-style yt-dlp ffmpeg nodejs libarchive
```

**Fedora 44 ve sonrası**

```sh
sudo dnf install git gcc-c++ cmake ninja-build zip libcurl-devel sqlite-devel \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel \
  kf6-kirigami kf6-prison kf6-qqc2-desktop-style yt-dlp ffmpeg-free nodejs bsdtar
```

**Debian 13, Ubuntu 25.10 ve sonrası**

```sh
sudo apt install git g++ cmake ninja-build pkg-config zip libcurl4-openssl-dev libsqlite3-dev \
  qt6-base-dev qt6-declarative-dev qt6-svg-dev qt6-svg-plugins \
  qml6-module-org-kde-kirigami qml6-module-org-kde-prison qml6-module-org-kde-desktop \
  qml6-module-qtquick-controls qml6-module-qtquick-dialogs qml6-module-qtquick-layouts \
  qml6-module-qtquick-window qml6-module-qtqml-workerscript \
  yt-dlp ffmpeg nodejs libarchive-tools
```

Ubuntu 24.04'te Qt 6.4 bulunduğu için Kepçe orada derlenmez. Debian'ın `yt-dlp` paketi eski kalabilir; video inmiyorsa [yt-dlp'nin kendi sayfasındaki](https://github.com/yt-dlp/yt-dlp/wiki/Installation) yolla güncelle.

### 2. İndir, derle, kur

```sh
git clone https://github.com/Joseph3460/kepce.git
cd kepce
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix ~/.local
```

### 3. Aç

Uygulama menüsünden **Kepçe**'yi aç. Menüde görünmüyorsa oturumu kapatıp aç. Sonra [tarayıcı eklentisini kur](REHBER.md#tarayıcı-eklentisi).

### Derlenen sürümü güncelleme

Tepsideki Kepçe simgesine sağ tıklayıp **Çık** de, sonra `kepce` klasöründe:

```sh
git pull
cmake --build build
cmake --install build --prefix ~/.local
```

### Derlenen sürümü kaldırma

`kepce` klasöründe şu komut, kurulan dosyaları siler. İndirdiklerine, ayarlarına ve geçmişine dokunmaz.

```sh
xargs -d '\n' rm -f < build/install_manifest.txt
```

## Windows

Windows 10 (1809) veya 11, 64 bit. **Deneme sürümüdür.**

1. [Sürümler sayfasından](https://github.com/Joseph3460/kepce/releases) `Kepce-…-kurulum.exe` dosyasını indirip aç. Yönetici izni istemez.
2. Windows "bilinmeyen yayımcı" uyarısı verirse, dosyayı bu depodan aldığından eminsen **Ek bilgi → Yine de çalıştır** de. Kurulum programı henüz imzalı değil.
3. Kepçe'yi Başlat menüsünden aç, sonra [tarayıcı eklentisini kur](REHBER.md#tarayıcı-eklentisi).

`yt-dlp` ve `ffmpeg` kurulumun içinde gelir. YouTube için ayrıca [Node.js](https://nodejs.org) kurman gerekebilir.

- **Güncelleme:** Kepçe'den çık, yeni kurulum dosyasını aç.
- **Video indirici:** Siteler değişince `yt-dlp` eskiyebilir. Video inmezse satırda **Güncelle** düğmesi çıkar. Kendiliğinden güncellensin istersen Ayarlar → Video indirici.
- **Vivaldi:** Tarayıcı indirmeden önce kendisi sorar; **Save**'e basınca dosya Kepçe'ye geçer.
- **Kaldırma:** Ayarlar → Uygulamalar → Kepçe. İndirdiklerin, ayarların ve geçmişin kalır.

Linux'tan farkları: telefona gönderme yalnızca QR kodla çalışır. Oyun algılama yalnızca tam ekran oyunları görür. `.gz`, `.xz`, `.bz2` ve `.zst` dosyaları kendi içinden denetlenemez.

Kaynaktan derlemek için MSYS2 UCRT64 gerekir; adımlar [`.github/workflows/windows.yml`](../.github/workflows/windows.yml) içindedir.

## macOS

Kepçe şu an macOS'ta çalışmaz ve derlenmez; sisteme özgü bölümlerin macOS karşılıkları gerekiyor.

macOS desteği eklenince kurulum adımları burada yer alacak.
