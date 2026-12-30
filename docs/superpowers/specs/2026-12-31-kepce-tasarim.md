# Kepçe: Linux için indirme yöneticisi, tasarım belgesi

Tarih: 2026-12-31 · Durum: onay bekliyor · "Kepçe" geçici addır.

İşaretler: **[K]** kullanıcının kararı, **[Ö]** Claude'un önerisi (itiraz edilebilir).

## 1. Amaç

Internet Download Manager (IDM) Linux'ta resmi olarak çalışmıyor. **[K]** Kepçe, IDM'in en çok kullanılan
özelliklerini Linux'a getiren, GitHub'da yayımlanacak bir masaüstü uygulamasıdır. **[K]** En önemli ölçüt,
arayüzün kullanıcı dostu olmasıdır.

## 2. Kapsam

### İlk sürümde var [K]
- Parçalı indirme ve dinamik bölme
- Aynı anda birden çok dosya indirme, kuyruk
- Duraklatma, devam etme, kopunca yeniden deneme
- Tarayıcı eklentisiyle indirme yakalama
- Sayfadaki video ve sesin üstünde "indir" düğmesi
- Kategoriler, zamanlama, hız sınırı
- Düşük bellek ve işlemci kullanımı

### İlk sürümde yok [Ö]
Site tarayıcı (Grabber), numaralı toplu link, FTP, torrent, proxy, virüs taraması, ZIP önizleme,
bitince bilgisayarı kapatma, Windows/macOS sürümü.

### Kaçınılacaklar [Ö]
- Kopya korumasını (DRM) aşmak. Korumalı yayınlar indirilmez, kullanıcıya nedeni söylenir.
- Teknik ayarları ana ekrana yığmak.
- Yarım veya bozuk dosyayı "bitti" diye göstermek.
- Tarayıcının indirmesini iptal edip dosyayı ortada bırakmak.
- Kullanıcı verisini herhangi bir sunucuya göndermek.

## 3. Yaklaşımlar

| Yol | Artı | Eksi |
|---|---|---|
| **C++ + Qt Quick (seçildi [K])** | Az bellek, hızlı, KDE'ye uyumlu | Kodu daha uzun |
| Python + Qt Quick | Kısa kod | Daha çok bellek |
| Electron | Esnek tasarım | En çok bellek |

İndirme motoru için `aria2` kullanmak da mümkündü. Kendi motorumuz seçildi [Ö]: tek süreç yeter, bölme ve
hız sınırı tamamen bizde olur. HTTP, TLS ve yönlendirme işini `libcurl` yapar.

## 4. Parçalar

```
Tarayıcı eklentisi ──(native messaging)── kepce-host ──(yerel soket)── kepce
                                                                       ├─ arayüz (QML + Kirigami)
                                                                       ├─ core (motor, kuyruk, kayıt)
                                                                       └─ yt-dlp süreci (video)
```

- **core:** Arayüzden bağımsız C++20 kitaplığı. Tek başına test edilir.
- **kepce:** Arayüz ve sistem tepsisi. Tek kopya çalışır; ikinci açılış var olan pencereyi öne getirir.
- **kepce-host:** Tarayıcının başlattığı küçük aracı program. Uygulama kapalıysa açar.
- **eklenti:** WebExtension. Firefox/Zen ve Chrome için ortak kod, ayrı manifest.

Derleme: CMake + Ninja. `extra-cmake-modules` şu an kurulu değil, kurulması gerekecek.

## 5. İndirme motoru

**Başlangıç yoklaması.** `Range: bytes=0-` ile GET atılır.
- `206` ve geçerli `Content-Range`: parçalı indirme ve devam etme açılır.
- `200`: tek bağlantıyla iner. Arayüz "Bu sunucu devam etmeyi desteklemiyor" der.
- Boyut bilinmiyorsa tek bağlantı, yüzde yerine inen miktar gösterilir.

**Bölme.**
- Varsayılan dosya başına 8 bağlantı, Gelişmiş ayarlarda 1–32. [Ö]
- Biten bağlantı, kalan en büyük parçanın ikinci yarısını devralır. 1 MiB'den küçük kalan bölünmez. [Ö]
- Parça bağlantıları HTTP/1.1 kullanır. HTTP/2 istekleri tek bağlantıda birleştirip parçalamanın yararını azaltabilir.
- Sunucu `429` veya `503` dönerse bağlantı sayısı yarıya iner, `Retry-After` süresine uyulur.

**Dosya güvenliği.**
- Veri, hedef klasörde `ad.uzantı.kepce-part` dosyasına yazılır, bitince asıl ada çevrilir.
- Başlamadan disk alanı kontrol edilir.
- Parça konumları SQLite'a saniyede bir, veri diske yazıldıktan sonra kaydedilir. Çökmede en fazla son saniyeler yeniden iner.
- Devam ederken `ETag` / `Last-Modified` ile `If-Range` gönderilir. Dosya sunucuda değiştiyse kullanıcıya baştan indirme sorulur; eski ve yeni veri karıştırılmaz.
- Aynı adlı dosya varsa üstüne yazılmaz, `ad (1).uzantı` olur.
- Sunucudan gelen dosya adındaki `/`, `..` ve denetim karakterleri temizlenir.

**Yeniden deneme.** Ağ hatasında 5 deneme: 2, 4, 8, 16, 30 sn arayla. Veri akarsa sayaç sıfırlanır.
`401`, `403`, `404`, `410` yeniden denenmez; kullanıcıya nedeni ve "Linki yenile" sunulur.

**Linki yenile.** Kullanıcı yeni linki yapıştırır. Boyut ve varsa `ETag` tutuyorsa kaldığı yerden sürer.

**Hız sınırı.** Tüm indirmelerin toplamına uygulanır, indirme sürerken değiştirilebilir.

**İş parçacıkları.** Ağ, tek bir iş parçacığında `curl_multi` ile yürür. Disk ve veritabanı işi arayüzü bekletmez.

## 6. Kuyruk, kategori, zamanlama

- Aynı anda varsayılan 3 dosya iner, 1–10 arası ayarlanır. [Ö]
- Durumlar: Sırada, Zamanlandı, İniyor, Duraklatıldı, Bitti, Hata.
- Uygulama kapanıp açılınca yarım kalanlar kendiliğinden sürer; elle duraklatılanlar duraklatılmış kalır.
- Kategoriler: Video, Müzik, Arşiv, Belge, Program, Diğer. Uzantıya, yoksa MIME türüne göre seçilir. Her birinin klasörü ayarlanır; varsayılan `~/İndirilenler/<kategori>` (sistemin indirme klasörü okunur).
- Dosyaya özel başlama saati verilir. Genel ayarda kuyruk için günlük başlama ve bitiş saati vardır; bitişte süren indirmeler duraklar.
- Zamanlama için uygulamanın tepside açık olması gerekir. Bilgisayar o saatte uykudaysa indirme uyanınca başlar. Arayüz bunu belirtir.

## 7. Arayüz

```
┌──────────────────────────────────────────────────────┐
│ [+ Link ekle]    [Ara...]          ↓ 42 MB/sn   [⚙]  │
├─────────────┬────────────────────────────────────────┤
│ Tümü     12 │ ders-kaydi.mp4               [⏸] [✕]   │
│ İniyor    2 │ ███████████░░░░░  68%                  │
│ Sırada    3 │ 30 MB/sn · 1 dk 12 sn kaldı            │
│ Bitti     7 │────────────────────────────────────────│
│─────────────│ kitap.pdf              [Aç] [Klasör]   │
│ Video       │ Bitti · 18 MB                          │
│ Müzik ...   │                                        │
├─────────────┴────────────────────────────────────────┤
│ Hız sınırı: [Kapalı ▾]    Zamanlama: [23:00 ▾]       │
└──────────────────────────────────────────────────────┘
```

Bu düzen onaylandı. [K] Ayrıntılar [Ö]:
- Pano'da link varsa "Link ekle" penceresi onu hazır getirir. Pencerede link, dosya adı, klasör, "Şimdi / Sıraya / Saatinde" bulunur.
- Link pencereye sürüklenip bırakılabilir.
- Bağlantı sayısı ve benzeri ayarlar "Gelişmiş" altındadır.
- Hata metni sadedir ve çözüm düğmesi taşır. Teknik ayrıntı istenirse açılır.
- `✕` listeden kaldırır. İnmiş dosyayı silmek ayrı ve onaylı bir seçimdir. Yarım indirmede geçici dosya onayla silinir.
- Pencere kapanınca uygulama tepside sürer; ilk seferde bildirimle söylenir. Tam çıkış tepsi menüsündedir.
- Bitişte ve hatada masaüstü bildirimi gelir.
- Boş listede ne yapılacağı ve eklenti kurulumu gösterilir.
- Klavyeyle kullanılabilir; durum yalnızca renkle anlatılmaz.
- Sistem teması ve koyu/açık renk izlenir. İlk dil Türkçe; metinler çeviriye hazır yazılır, sonra İngilizce eklenir.

## 8. Tarayıcı eklentisi

**Yakalama sırası.** Eklenti indirmeyi görür, linki uygulamaya yollar. Uygulama yoklamayı başarıyla yapıp
"aldım" derse tarayıcıdaki indirme iptal edilir. Yanıt gelmezse veya hata olursa tarayıcı indirmeyi sürdürür.
- `blob:`, `data:` ve form gönderimiyle (POST) başlayan indirmeler tarayıcıda kalır.
- 1 MB'den küçük dosyalar varsayılan olarak yakalanmaz. [Ö]
- Site bazında ve tümden kapatma düğmesi vardır.

**Oturumlu indirmeler.** Gerekli çerez, `Referer` ve tarayıcı kimliği uygulamaya iletilir. Çerezler yalnızca
ait oldukları siteye gönderilir, günlüğe yazılmaz, veritabanı dosyası `0600` izinlidir, indirme bitince silinir.

**Güvenlik.** `kepce-host` yalnızca bizim eklenti kimliğimizi kabul eder. Yerel soket yalnızca aynı kullanıcıya
açıktır. Yalnızca `http` ve `https` kabul edilir, gelen iletiler boyut ve biçim açısından denetlenir.

**Kurulum.**
- Firefox ve Zen: İmzasız eklenti normal sürümlere kalıcı kurulamayabilir. Dağıtım için Mozilla'da "listelenmemiş" imza hedeflenir; bu, kullanıcının Mozilla hesabını gerektirir.
- Zen'in native messaging klasörü kesinleşmedi. `~/.mozilla/native-messaging-hosts` bu bilgisayarda var; eklenti aşamasının ilk işi bunu Zen'de denemektir.
- Chrome: İlk aşamada geliştirici kipinde klasörden yüklenir.

## 9. Video ve ses düğmesi

- Eklenti, sayfadaki yeterince büyük `<video>` ve `<audio>` öğelerinin köşesinde küçük bir düğme gösterir.
- Kaynak doğrudan bir dosyaysa kendi motorumuz indirir.
- Değilse sayfa adresi `yt-dlp`ye verilir. Kullanıcıya sade seçenekler çıkar: En iyi, 1080p, 720p, Yalnızca ses.
- `yt-dlp` ayrı paket olarak kurulur (şu an kurulu değil). Yoksa düğme kurulum yönergesi gösterir.
- YouTube için `yt-dlp` bir JavaScript çalıştırıcısı ister. Kurulu Node `--js-runtimes node` ile kullanılır.
- Görüntü ve sesi birleştirmek için `ffmpeg` kullanılır (kurulu).
- `yt-dlp` kabuk üzerinden değil, ayrı bağımsız değişkenlerle çalıştırılır; link komut olarak yorumlanamaz.
- Duraklatma süreci durdurur, devam etme yarım dosyadan sürdürür.
- Hız sınırı açıkken `yt-dlp`ye toplamdan bir pay verilir. Sınır değişirse süreç yeniden başlatılır.

## 10. Başarı ölçütleri

- Yerel test sunucusunda, bağlantı başına hız sınırlıyken 8 bağlantı tek bağlantıdan belirgin biçimde hızlıdır.
- İndirme sırasında süreç zorla kapatılıp açılınca dosya tamamlanır ve SHA-256 değeri aslıyla aynıdır.
- Hedef [Ö]: boşta 150 MB altı bellek, %1 altı işlemci. Ölçülecek, şu an kanıtlanmış değil.
- 1.000 kayıtlık listede kaydırma takılmaz.
- Link yapıştırıp indirmeyi başlatmak en fazla iki tıklama sürer.

Kendi sunucusu yavaş olan veya internet hattı zaten dolu olan indirmelerde parçalama hız kazandırmaz.

## 11. Testler

Motor testleri yerel bir sunucuya karşı çalışır: Range destekli ve desteksiz, bağlantı koparan, yavaş, `429`
dönen, dosyası değişen, boyut bildirmeyen, yanlış `Content-Range` veren. Ayrıca bölme mantığı, dosya adı
temizliği, kuyruk ve zamanlama birim testleri, eklenti için elle Zen/Firefox/Chrome kontrol listesi olur.

## 12. Yapım aşamaları

1. **Motor:** core ve testler, küçük bir komut satırı denemesi
2. **Arayüz:** liste, link ekleme, kuyruk, kategoriler, tepsi, bildirim
3. **Eklenti:** yakalama ve kepce-host
4. **Video düğmesi:** yt-dlp
5. **Zamanlama, hız sınırı ve yayın:** README, Arch paketi (PKGBUILD)

Her aşama sonunda çalışan bir şey denenir. Motor, hız sınırına baştan uygun kurulur.

## 13. Yapana bırakılanlar

Sınıf ve dosya düzeni, veritabanı şeması, soket ileti biçimi, simge ve küçük görsel ayrıntılar.
Lisans önerisi GPL-3.0 [Ö]; GitHub'da yayımlanmadan önce kullanıcıya sorulur.
