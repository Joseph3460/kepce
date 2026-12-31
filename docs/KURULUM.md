# Kurulum

| İşletim sistemi | Durum |
|---|---|
| [Linux](#linux) | Çalışıyor |
| [Windows](#windows) | Henüz yok |
| [macOS](#macos) | Henüz yok |

## Linux

Hazır paket henüz yok; Kepçe kaynak koddan derlenir. Qt 6.7 veya yenisi gerekir.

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

> Kepçe CachyOS'ta denendi. Fedora, Debian ve Ubuntu paket adları resmi depolardan doğrulandı, ama kurulum o sistemlerde henüz denenmedi.

### 2. İndir, derle, kur

```sh
git clone https://github.com/Joseph3460/kepce.git
cd kepce
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix ~/.local
```

Depo şu an gizli olduğu için `git clone` yalnızca erişimi olan GitHub hesabıyla çalışır.

### 3. Aç

Uygulama menüsünden **Kepçe**'yi aç. Menüde görünmüyorsa oturumu kapatıp aç. Sonra [tarayıcı eklentisini kur](REHBER.md#tarayıcı-eklentisi).

### Güncelleme

Tepsideki Kepçe simgesine sağ tıklayıp **Çık** de, sonra `kepce` klasöründe:

```sh
git pull
cmake --build build
cmake --install build --prefix ~/.local
```

### Kaldırma

`kepce` klasöründe şu komut, kurulan dosyaları siler. İndirdiklerine, ayarlarına ve geçmişine dokunmaz.

```sh
xargs -d '\n' rm -f < build/install_manifest.txt
```

## Windows

Kepçe şu an Windows'ta çalışmaz ve derlenmez. Dosya yazma, video işlemlerini yönetme, tarayıcıya bağlanma, oyun algılama ve bilgisayarı kapatma bölümleri Linux'a özgü yazıldı; bunların Windows karşılıkları gerekiyor.

## macOS

macOS'ta da çalışmaz ve derlenmez; aynı bölümlerin macOS karşılıkları gerekiyor.

Windows veya macOS desteği eklenince kurulum adımları burada yer alacak.
