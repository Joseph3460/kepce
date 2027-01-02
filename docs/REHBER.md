# Kepçe kullanım rehberi

Önce bütün özelliklerin listesi, ardından her birinin kullanımı var.

![Kepçe penceresi](rapor/asamalar/12-inerken-izle/liste-goz-simgesi.png)

## Özellikler

| Kategori | Özellikler |
|---|---|
| [Dosya indirme](#dosya-indirme) | Link ekleme, parçalı hızlı indirme, duraklatıp sürdürme, link yenileme |
| [Video ve ses](#video-ve-ses) | Video simgesi, kalite seçimi, MP3, altyazı, bölüm indirme, oynatma listesi, inerken izleme |
| [Tarayıcı eklentisi](#tarayıcı-eklentisi) | İndirmeleri otomatik devralma, sağ tık menüsü, siteye göre kapatma |
| [Zamanlama](#zamanlama) | Seçilen saatte başlatma, günlük indirme saatleri, bitince bilgisayarı kapatma |
| [Hız](#hız) | Hız sınırı, oyunda ve görüşmede yavaşlama, aynı anda inecek dosya sayısı |
| [Düzen](#düzen) | Türüne göre klasörler, siteye göre klasör, arama, tekrar uyarısı, aylık özet |
| [Biten dosyalar](#biten-dosyalar) | Açma, telefona gönderme, bozuk dosya denetimi |

## İlk kurulum

1. Kepçe'yi [kurulum adımlarıyla](KURULUM.md) kur ve uygulama menüsünden aç.
2. Sağ üstteki **Ayarlar** düğmesinden indirme klasörünü seç.
3. [Tarayıcı eklentisini](#tarayıcı-eklentisi) kur.

Video indirmek için `yt-dlp` ve `ffmpeg`, YouTube için ayrıca Node.js gerekir.

Pencereyi kapatınca Kepçe sistem tepsisinde (saatin yanındaki simgeler) çalışmayı sürdürür. Tamamen kapatmak için simgesine sağ tıkla → **Çık**.

## Dosya indirme

### Link ekleme

1. **Link ekle**'ye bas.
2. Linki yapıştır. İstersen dosya adını ve klasörü değiştir.
3. **İndir**'e bas.

Linki önceden kopyaladıysan kutu kendiliğinden dolar. Linki pencerenin içine sürükleyip bırakabilirsin de.

![Link ekle penceresi](rapor/asamalar/02-arayuz/2-link-ekle.png)

### Duraklatma, sürdürme, iptal

- Her indirmenin sağında **Duraklat**, **Sürdür** ve **İptal et** düğmeleri vardır.
- Alttaki **Tümünü duraklat** ve **Tümünü sürdür** hepsine birden uygulanır.
- İnternet kesilirse veya bilgisayar kapanırsa indirme kaldığı yerden sürer. Site buna izin vermiyorsa baştan başlar.

### Hata veren indirme

Satırda sorunun nedeni ve önerilen düğme görünür:

- **Tekrar dene:** geçici sorunlar için.
- **Linki yenile:** linkin süresi dolduysa siteden yeni linki alıp yapıştır; indirme kaldığı yerden sürer.
- **Baştan indir:** dosya sitede değiştiyse.

### Hız nereden geliyor?

Kepçe dosyayı parçalara bölüp aynı anda indirir. Bu, site bağlantı başına hızı sınırlıyorsa işe yarar; internetin zaten doluysa hızlandırmaz. Parça sayısı: Ayarlar → **Dosya başına bağlantı**.

## Video ve ses

### Tarayıcıdaki simgeyle

1. Fareyi videonun üstünde oynat; sağ üstte yeşil simge çıkar.
2. Simgeye tıkla.
3. Kaliteyi, **Yalnızca ses (MP3)** veya **Yalnızca altyazı** seçeneğini seç.

**Dublajlı veya altyazılı:** Önce sitenin oynatıcısında istediğini seç, video birkaç saniye oynasın, sonra simgeye bas. Kepçe o an dinlediğin sesi indirir, ekrandaki altyazıyı da videonun içine koyar. Ne seçildiği simgenin altında yazar (`Ses: … · Altyazı: …`). Hangi sesi dinlediğin anlaşılmazsa Kepçe **Hangi sesle insin?** diye sorar; istediğin dile bas. Dili kendin belirlemek için menüdeki **Ses dilini seç…** satırını kullan; yayında birden fazla ses varsa listelenir.

Video oynarken fare 2,5 saniye durursa simge kaybolur. Video duraklatılmışsa ekranda kalır.

![Video simgesi ve menüsü](rehber/video-menusu.png)

### Linkle

Video sayfasının linkini **Link ekle**'ye yapıştır. Tanınan video sitelerinde **Kalite** kutusu çıkar.

### Yalnızca altyazı

Türkçe ve İngilizce altyazıyı SRT dosyası olarak indirir. Hazır altyazı yoksa sitenin otomatik altyazısını alır.

### Videonun bir bölümü

1. Simgenin menüsünden **Bir bölümünü indir…**'e bas.
2. Videoyu istediğin yere sar, **Baş** ve **Son** için **Şu an**'a bas. Süreyi elle de yazabilirsin (`12:30`).
3. **Bölümü indir** veya **Yalnızca sesini indir**'e bas.

Aynısı **Link ekle** penceresinde **Yalnızca bir bölümünü indir** kutusuyla yapılır.

![Bölüm paneli](rapor/asamalar/06-bolum/eklenti-paneli.png)

Bölüm indirmede yüzde görünmez, hız sınırı uygulanmaz ve duraklatılırsa baştan başlar.

### Oynatma listesi

1. Liste linkini **Link ekle**'ye yapıştır ve kaliteyi seç.
2. Link listedeki tek bir videoya aitse **Oynatma listesinin tamamını indir**'i işaretle.
3. **Videoları göster**'e bas, istemediklerinin işaretini kaldır.
4. **… videoyu indir**'e bas.

Videolar listenin adını taşıyan klasöre, sıra numarasıyla iner. En çok 300 video gösterilir.

![Oynatma listesi](rapor/asamalar/09-altyazi-liste/16-oynatma-listesi.png)

### İnerken izleme

İnen video veya müziğin yanındaki **göz simgesine** bas; dosya Haruna, mpv veya VLC'de açılır. İleri sararsan indirme o yere öncelik verir.

Göz simgesi YouTube gibi görüntüsü ve sesi ayrı inen videolarda çıkmaz.

### İndirilemeyenler

Kopya korumalı (DRM) yayınlar inmez. Yalnızca indirme hakkın olan içerikleri indir.

## Tarayıcı eklentisi

### Kurulum

Kepçe'yi bir kez aç, sonra Ayarlar → Tarayıcı eklentisi → **Klasörünü aç**.

- **Zen:** `about:config` sayfasında `xpinstall.signatures.required` değerini `false` yap, `kepce-firefox.xpi` dosyasını pencereye sürükle. Bu ayar imzasız bütün eklentilere izin verir; yalnızca güvendiklerini kur.
- **Firefox:** `about:debugging` → Bu Firefox → Geçici eklenti yükle. Firefox kapanınca kalkar.
- **Chrome:** `chrome://extensions` → Geliştirici modu → Paketlenmemiş öğe yükle → `chrome` klasörü.

### Kullanım

- 1 MB ve üstü indirmeler kendiliğinden Kepçe'ye geçer.
- Link, resim veya videoya sağ tıklayıp **Kepçe ile indir**'i seçebilirsin.
- Küçük dosyalar, gizli pencereler ve form yanıtları tarayıcıda kalır. Kepçe dosyayı alamazsa tarayıcı indirir.

Eklentinin araç çubuğundaki simgesine tıklayınca üç ayar çıkar: indirmeleri aktarma, video simgesi ve o sitede çalışma.

![Eklenti penceresi](rapor/asamalar/03-eklenti/popup.png)

## Zamanlama

### Belirli bir saatte indirme

**Link ekle** penceresindeki **Ne zaman** kutusundan seç:

- **Hemen**
- **Seçtiğim saatte:** bir saat seçersin.
- **İndirme saatlerinde:** aşağıdaki günlük aralığı bekler.
- **Ben başlatınca:** listede durur.

Listedeki bir indirmeye sağ tıklayıp **Saatini seç…** de diyebilirsin. Kepçe'nin o saatte açık olması gerekir.

![Saat seçme](rapor/asamalar/05-zamanlama/link-ekle-saatinde.png)

### Günlük indirme saatleri

1. Alttaki **Saatler**'e bas.
2. **Yalnızca bu saatler arasında indir**'i aç, başlangıç ve bitişi seç.
3. **Kaydet**'e bas.

Saat dışında indirmeler durur, saati gelince sürer. Elle başlattıkların her saatte iner.

![İndirme saatleri](rapor/asamalar/05-zamanlama/indirme-saatleri.png)

### Bitince bilgisayarı kapatma

İndirme sürerken alttaki **güç düğmesine** bas; **Bitince kapanacak** yazar. Son indirme bitince 60 saniye geri sayar, **Vazgeç** ile durdurabilirsin.

- Açık işlerini önceden kaydet.
- Ayar bir kez geçerlidir, her seferinde yeniden seçilir.
- Bekleyen veya zamanlanmış indirme varsa onları da bekler.

## Hız

- **Hız sınırı:** sol alttaki kutudan seç. Bütün indirmelerin toplamına uygulanır.
- **Akıllı hız:** oyun açıkken veya bir uygulama mikrofonu kullanırken indirmeler yavaşlar. O sırada hızlı inmesini istersen **Yine de hızlı indir**'e bas. Ses dinlenmez.
- **Aynı anda inecek dosya:** Ayarlar'dan 1-10 arası seçilir.

Akıllı hızı kapatmak veya yavaşlama hızını değiştirmek için Ayarlar'a gir.

![Yavaşlatılmış indirme](rapor/asamalar/07-akilli-hiz/yavaslatildi.png)

## Düzen

### Klasörler

- **Türüne göre:** dosyalar Video, Müzik, Belge gibi klasörlere ayrılır. Ayarlar'dan kapatılabilir.
- **Siteye göre:** Ayarlar → Siteye göre klasör → **Kural ekle**. Siteyi yaz (`ornek.com`), **Klasör seç ve ekle**'ye bas.

**Link ekle** penceresinde klasörü değiştirince çıkan "… sitesinden gelenleri hep buraya indir" kutusu da aynı kuralı ekler. Site kuralı türden önce gelir.

![Siteye göre klasör](rapor/asamalar/10-gecmis-kurallar/18-kurallar.png)

### Listede bulma

- Sol menüden duruma (**İniyor**, **Bekleyen**, **Bitti**) veya türe göre süz.
- Üstteki kutuya dosya adını yaz.
- **Bitenleri temizle**'ye bas, bir tür seç (Video, Müzik…). Yalnızca o türün bitenleri listeden kalkar, dosyalara dokunulmaz.

### Daha önce indirdin uyarısı

Aynı linki yeniden eklersen Kepçe ne zaman indirdiğini söyler. **Dosyayı aç** veya **Yine de indir**'i seçersin. Tarayıcıdan gelen dosyada indirme durmaz, bilgi bildirimde görünür.

![Tekrar uyarısı](rapor/asamalar/10-gecmis-kurallar/17-daha-once.png)

### Aylık özet

Sol menünün altındaki **Aylık özet**, o ay kaç dosya ve ne kadar veri indirdiğini, türleri ve siteleri gösterir. Kayıtlar yalnızca bilgisayarında durur; **Geçmişi temizle** ile silinir, dosyaların silinmez.

![Aylık özet](rapor/asamalar/10-gecmis-kurallar/19-aylik-ozet.png)

## Biten dosyalar

### Açma ve kaldırma

- **Yeniden adlandır:** satıra sağ tıkla → **Yeniden adlandır…**, yeni adı yaz, Enter'a bas. Klasördeki dosyanın adı da değişir; `.mp4` gibi uzantı korunur.
- **Aç** dosyayı, **Klasör** bulunduğu yeri açar. Dosya silinmiş veya taşınmışsa uyarı çıkar.
- Çarpı, indirmeyi listeden kaldırır. Dosyayı da silmek istersen **Dosyayı da çöp kutusuna taşı**'yı işaretle.

### Telefona gönderme

1. Biten indirmenin yanındaki **telefon simgesine** bas.
2. Aynı ağdaki telefonla kare kodu (QR) okut ve **İndir**'e bas.

KDE Connect ile eşleşmiş telefonun varsa pencerede adı çıkar, doğrudan gönderebilirsin.

Aktarım şifresizdir; ortak Wi-Fi'de özel dosyalar için kullanma. Telefon bağlanamıyorsa güvenlik duvarında TCP 1750-1764 aralığını aç.

![Telefona gönder](rapor/asamalar/08-telefon/qr.png)

### Bozuk dosya denetimi

Biten indirmeye sağ tıkla → **Dosyayı denetle…**

- Arşiv, video ve ses dosyaları kendi içinden denetlenir. Çok küçük görüntü bozuklukları gözden kaçabilir.
- Öteki dosyalarda sitenin verdiği denetim kodunu (MD5, SHA-256 vb.) yapıştır; Kepçe karşılaştırır.
- Dosya bozuksa **Baştan indir** düğmesi çıkar.

![Dosyayı denetle](rapor/asamalar/11-denetle-kapat/20-denetle.png)

## Kısayollar

| Tuş | İş |
|---|---|
| Ctrl+N veya Ctrl+V | Link ekle |
| Ctrl+F | İndirmelerde ara |
| Ctrl+W | Pencereyi kapat, arkada çalışmayı sürdür |

## Sık karşılaşılan sorunlar

- **Video simgesi çıkmıyor:** Fareyi videonun üstünde oynat. Olmazsa eklenti penceresinde simgenin ve sitenin açık olduğuna bak. Çok küçük videolarda simge çıkmaz.
- **Eklenti Kepçe'ye ulaşamıyor:** Kepçe'yi bir kez uygulama menüsünden aç, tarayıcıyı yeniden başlat.
- **"Yalnızca ses bulundu" yazıyor:** Videoyu birkaç saniye oynatıp simgeye yeniden bas; Kepçe görüntünün adresini oynatıcı isteyince öğrenir.
- **Video inmiyor:** Siteler sık değişir. Windows'ta satırda çıkan **Güncelle** düğmesine bas; Linux'ta sistemini güncelle.
- **İndirme başlamıyor:** Alttaki **Saatler** aralığına ve aynı anda inecek dosya sayısına bak.
- **Güncellemeden sonra yeni özellikler yok:** Tepsiden **Çık** deyip Kepçe'yi yeniden aç.
