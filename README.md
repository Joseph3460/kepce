<img src="app/kepce.svg" width="96" alt="">

# Kepçe

Linux ve Windows için indirme yöneticisi. Dosyaları aynı anda birden çok bağlantıyla indirir, kesilen indirmeyi kaldığı yerden sürdürür.

![Kepçe penceresi](docs/rapor/asamalar/05-zamanlama/liste.png)

> **Erken aşama:** Pencereli arayüz ve komut satırı aracı çalışıyor. Zen, Firefox ve Chrome eklentisi indirmeleri Kepçe'ye aktarır. Videoların üstündeki simge `yt-dlp` ile indirir. İndirmeler belirli bir saate veya günlük bir saat aralığına bırakılabilir.

**[Kullanım rehberi](docs/REHBER.md):** bütün özellikler ve nasıl kullanıldıkları.

## Kurulum

| Linux | Windows | macOS |
|---|---|---|
| Çalışıyor | Deneme sürümü | Henüz yok |

**[Hazır kurulum dosyaları](https://github.com/Joseph3460/kepce/releases)** · adım adım anlatım: **[Kurulum](docs/KURULUM.md)**. Kaynaktan derlemek için, gerekenler kuruluysa:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
cmake --install build --prefix ~/.local   # uygulama menüsüne ekler
```

Arayüzsüz derlemek için ilk komuta `-DKEPCE_GUI=OFF` ekle. Testler için `-DBUILD_TESTING=OFF` yazma; ayrıca Python 3 gerekir.

## Tarayıcı eklentisi

Önce Kepçe'yi bir kez aç; tarayıcılara kendini tanıtır. Eklenti dosyaları `share/kepce/eklenti` içindedir (Ayarlar → Tarayıcı eklentisi).

- **Zen:** `about:config` içinde `xpinstall.signatures.required` değerini `false` yap, sonra `kepce-firefox.xpi` dosyasını pencereye sürükle.
- **Firefox:** İmzasız eklenti yalnızca geçici kurulur: `about:debugging` → Bu Firefox → Geçici eklenti yükle.
- **Chrome:** `chrome://extensions` → Geliştirici modu → Paketlenmemiş öğe yükle → `chrome` klasörü.

1 MB'den küçük dosyalar, gizli pencereler ve form yanıtları tarayıcıda kalır. Kepçe dosyayı alamazsa indirmeyi tarayıcı sürdürür.

## Video indirme

`yt-dlp` ve `ffmpeg` gerekir; YouTube için ayrıca Node.js. Videonun sağ üstündeki simgeye tıkla veya video sayfasının linkini **Link ekle**'ye yapıştır. Menüdeki **Bir bölümünü indir** ile yalnızca seçtiğin aralığı alabilirsin. **Yalnızca altyazı** seçeneği Türkçe ve İngilizce altyazıyı SRT olarak indirir. Oynatma listesi linki yapıştırınca inecek videoları listeden seçersin. Kopya korumalı yayınlar inmez. Yalnızca indirme hakkın olan içerikleri indir.

## Akıllı hız

Oyun açıkken veya bir uygulama mikrofonu kullanırken (görüşme) indirmeler kendiliğinden yavaşlar. Ses dinlenmez; yalnızca mikrofonun kullanılıp kullanılmadığına bakılır. Ayarlar'dan kapatılabilir.

## Telefona gönderme

Biten indirmenin yanındaki telefon simgesi bir QR kod gösterir; aynı ağdaki telefonla okutulunca dosya iner. Eşleşmiş KDE Connect telefonuna doğrudan da gönderilebilir. QR için `prison` gerekir.

Bağlantı TCP 1750-1764 aralığını kullanır. Bu aralık, KDE Connect için açılan 1714-1764'ün içindedir; güvenlik duvarında KDE Connect'e izin yoksa aralığı açman gerekir. QR aktarımı şifresizdir.

## Kolaylıklar

- **İnerken aç:** inen video veya müziğin yanındaki göz simgesi, dosyayı bitmeden Haruna, mpv veya VLC'de açar. Görüntüsü ve sesi ayrı inen videolarda (ör. YouTube) çıkmaz.
- **Siteye göre klasör:** Ayarlar'dan "bu siteden gelenler şu klasöre" kuralı eklenir.
- **Dosyayı denetle:** biten indirmeye sağ tıkla. Arşiv, video ve ses için `bsdtar` ve `ffmpeg` kullanılır.
- **Bitince kapat:** alttaki güç düğmesi, son indirme bitince bilgisayarı 60 saniyelik geri sayımla kapatır.
- **Aylık özet:** neyi, nereden, ne kadar indirdiğini gösterir. Kayıtlar yalnızca bu bilgisayarda durur.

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
tests/virtual_desktop.sh "python3 tests/e2e_browser.py build zen-browser"   # gerçek tarayıcıda
```

## Lisans

[GPL-3.0](LICENSE) veya sonrası.
