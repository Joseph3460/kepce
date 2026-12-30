# 1. Aşama: İndirme Motoru Yapım Planı

> **Uygulayan ajan için:** ZORUNLU ALT BECERİ: Bu planı görev görev uygulamak için superpowers:subagent-driven-development veya superpowers:executing-plans kullan. Adımlar `- [ ]` ile izlenir.

**Hedef:** Parçalı indiren, kesintiden sonra bozulmadan devam eden, komut satırından denenebilen motor.

**Mimari:** `core`, Qt'ye bağımlı olmayan bir C++20 kitaplığıdır. Ağ tek iş parçacığında `curl_multi` ile yürür; diske eşitleme ve SQLite kaydı ayrı bir kayıt iş parçacığındadır. `kepce-cli` aynı kitaplığı kullanır.

**Araçlar:** C++20, CMake + Ninja, libcurl, SQLite3, Qt Test (yalnızca testlerde), Python 3 standart kitaplığı (test sunucusu).

**Tasarım:** `docs/superpowers/specs/2026-12-31-kepce-tasarim.md`

## Genel Kurallar

- Yalnızca `http` ve `https`; yönlendirmelerde de geçerli.
- Varsayılan 8 bağlantı, izin verilen aralık 1–32. Kalanı 1 MiB'den küçük parça bölünmez.
- Parça bağlantıları HTTP/1.1 kullanır ve `Accept-Encoding: identity` gönderir.
- Geçici dosya `ad.uzantı.kepce-part`; var olan dosyanın üstüne asla yazılmaz.
- Kayıt aralığı 1 sn. Sıra: konumların kopyasını al → `fdatasync` → SQLite'a yaz.
- Yeniden deneme araları 2, 4, 8, 16, 30 sn; veri akınca sayaç sıfırlanır. `401/403/404/410` yeniden denenmez.
- Veritabanı izni `0600`. Çerez günlüğe yazılmaz, indirme bitince silinir.
- Kod adları İngilizce, kullanıcıya görünen metin Türkçe. Testler internete çıkmaz.
- Commit'ler yereldir; GitHub'a gönderme bu planda yok. Her commit sonuna oturumun `Co-Authored-By` satırı eklenir.

## Gözden Kaçabilecek Durumlar

1. Boş dosya: `Range: bytes=0-` isteğine `416` dönebilir → 0 baytlık dosya "Bitti" olur (Görev 5).
2. Sunucu ek bağlantılara `403` verir → indirme hata vermez, çalışan bağlantıyla sürer (Görev 6).
3. `ETag` zayıfsa (`W/"..."`) `If-Range` için kullanılamaz → `Last-Modified` kullanılır, her devamda boşuna "dosya değişti" denmez (Görev 7).
4. Aynı adlı iki dosya aynı anda iner → iki ayrı dosya oluşur (Görev 5).
5. Türkçe ve çok uzun dosya adı → ad bozulmaz, 255 bayt sınırını aşmaz (Görev 1).

## Dosyalar

| Dosya | Görevi |
|---|---|
| `CMakeLists.txt`, `core/`, `cli/`, `tests/` altında `CMakeLists.txt` | Derleme |
| `core/types.h` | Ortak türler |
| `core/filename.{h,cpp}` | Ad temizleme, ad seçme |
| `core/http_headers.{h,cpp}` | Yanıt başlıklarını okuma |
| `core/segments.{h,cpp}` | Parça haritası ve bölme |
| `core/part_file.{h,cpp}` | Geçici dosya |
| `core/store.{h,cpp}` | SQLite |
| `core/rate_limiter.{h,cpp}` | Hız sınırı |
| `core/engine.{h,cpp}` | Ağ döngüsü ve genel arayüz |
| `cli/main.cpp` | Komut satırı |
| `tests/server.py`, `tests/test_*.cpp` | Test sunucusu ve testler |

Tüm testler: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build && ctest --test-dir build --output-on-failure`

---

### Task 1: İskelet, dosya adı ve başlık okuma

**Dosyalar:** `CMakeLists.txt` dosyaları, `.gitignore` (`build*/`), `core/filename.*`, `core/http_headers.*`, `tests/test_filename.cpp`, `tests/test_headers.cpp`

**Üretir** (hepsi `namespace kepce`):
```cpp
std::string sanitizeFilename(std::string_view raw);            // boşsa "indirme"
std::string pickFilename(std::string_view contentDisposition, std::string_view url);
std::filesystem::path uniquePath(const std::filesystem::path& dir, const std::string& name);
struct ContentRange { int64_t begin, end, total; };             // end hariç; total bilinmiyorsa -1
std::optional<ContentRange> parseContentRange(std::string_view);
std::optional<std::chrono::seconds> parseRetryAfter(std::string_view, std::time_t now); // sayı veya HTTP tarihi; en çok 300 sn
std::string ifRangeValue(std::string_view etag, std::string_view lastModified); // güçlü ETag, yoksa tarih, yoksa ""
```

- [ ] `git init -b main`; CMake iskeletini kur, C++20 ve `-Wall -Wextra` aç, `KEPCE_SANITIZE` seçeneği `address,undefined` veya `thread` alsın.
- [ ] Başarısız testleri yaz:
```cpp
QCOMPARE(sanitizeFilename("../../etc/passwd"), "passwd");
QCOMPARE(sanitizeFilename("a\x01/b\n.zip"), "b.zip");
QCOMPARE(sanitizeFilename(".."), "indirme");
QCOMPARE(pickFilename("attachment; filename=\"x.pdf\"; filename*=UTF-8''%C3%B6dev%20%C5%9Fubat.pdf", ""), "ödev şubat.pdf");
QCOMPARE(pickFilename("", "https://a.b/yol/dosya%20bir.zip?x=1"), "dosya bir.zip");
// 200 adet "ş" + ".pdf": sonuç <= 240 bayt, geçerli UTF-8, ".pdf" ile biter
// (240: " (99)" ve ".kepce-part" eklerine yer kalır)
// uniquePath: "a.zip" VEYA "a.zip.kepce-part" varsa "a (1).zip"; "a.tar.gz" -> "a (1).tar.gz"
QCOMPARE(parseContentRange("bytes 5-9/100")->end, 10);
QCOMPARE(parseContentRange("bytes 0-9/*")->total, -1);
QVERIFY(!parseContentRange("bytes 9-5/100"));
QVERIFY(!parseContentRange("bytes 0-100/100"));
QCOMPARE(parseRetryAfter("7", 0)->count(), 7);
QCOMPARE(parseRetryAfter("99999", 0)->count(), 300);
QCOMPARE(ifRangeValue("W/\"a\"", "Tue, 01 Dec 2026 10:00:00 GMT"), "Tue, 01 Dec 2026 10:00:00 GMT");
QCOMPARE(ifRangeValue("\"a\"", "x"), "\"a\"");
```
- [ ] Derle; tanımsız işlev hatasını gör. İşlevleri yaz, testler geçsin.
- [ ] Commit: `feat: proje iskeleti, dosya adı ve başlık okuma`

### Task 2: Parça haritası

**Dosyalar:** `core/types.h`, `core/segments.*`, `tests/test_segments.cpp`

**Üretir:**
```cpp
struct Segment { int64_t begin, end, pos; };                    // [begin,end), sıradaki bayt pos
class SegmentMap {
public:
  static constexpr int64_t kMinSplit = 1 << 20;
  explicit SegmentMap(int64_t size);                            // -1: bilinmiyor, tek parça, end = INT64_MAX
  explicit SegmentMap(std::vector<Segment> saved);
  std::optional<int> claim();                                   // önce sahipsiz yarım parça, yoksa en büyüğü böl
  void release(int id);
  int64_t advance(int id, int64_t n);                           // kabul edilen bayt; end aşılmaz
  void markEof(int id);                                         // yalnızca boyut bilinmiyorken
  const Segment& at(int id) const;
  bool complete() const;
  int64_t downloaded() const;
  std::vector<Segment> snapshot() const;
};
```

- [ ] Başarısız testleri yaz:
  - 8 MiB harita: ilk `claim` `[0,8M)`; ikinci `claim` sonrası parçalar `[0,4M)` ve `[4M,8M)`.
  - İlk parça 2 MiB ilerlemişken bölme, kalan `[2M,8M)` aralığının ortasından, 5M'den yapılır.
  - En büyük kalan `kMinSplit - 1` ise `claim()` boş döner; tam `kMinSplit` ise böler.
  - `release` edilen yarım parça sonraki `claim` ile aynı `pos` değerinden verilir.
  - Kalanı 10 olan parçada `advance(id, 50) == 10`.
  - Boyut 0 ise `complete()` baştan doğrudur; bilinmeyen boyutta bölünmez, `markEof` sonrası tamamdır.
  - Sabit tohumla 10.000 rastgele `claim/advance/release`: parçalar her an boşluksuz ve çakışmasız, `downloaded()` toplamla eşit.
- [ ] Testlerin düştüğünü gör, sınıfı yaz, geçir.
- [ ] Commit: `feat: dinamik parça haritası`

### Task 3: Geçici dosya ve kayıt

**Dosyalar:** `core/types.h`, `core/part_file.*`, `core/store.*`, `tests/test_storage.cpp`

**Tüketir:** `Segment`, `uniquePath`

**Üretir:**
```cpp
enum class State { Queued, Scheduled, Downloading, Paused, Finished, Error };
enum class ErrorCode { None, Network, HttpStatus, RemoteChanged, DiskFull, FileError, InvalidUrl, BadResponse };
struct DownloadRequest { std::string url; std::filesystem::path dir; std::string filename, cookie, referer, userAgent; int connections = 8; };
struct DownloadRecord { int64_t id = 0; DownloadRequest request; std::filesystem::path finalPath; State state; ErrorCode error;
  int httpStatus = 0; int64_t size = -1; bool resumable = false; std::string etag, lastModified; std::vector<Segment> segments; };

class PartFile {                                                // hata: std::system_error
public:
  static PartFile create(const std::filesystem::path& dir, const std::string& name, int64_t size); // O_EXCL; ad kapılırsa sıradaki ad
  static PartFile open(const std::filesystem::path& finalPath);
  void write(int64_t offset, const char* data, size_t n);       // pwrite, kısa yazımda sürdür
  void sync();
  std::filesystem::path finish();                               // eşitle, RENAME_NOREPLACE; ad doluysa sıradaki ad
  const std::filesystem::path& finalPath() const;
};
class Store {                                                   // hata: std::runtime_error
public:
  explicit Store(const std::filesystem::path& db);              // flock; ikinci açılış hata verir
  int64_t insert(const DownloadRecord&);
  void save(const DownloadRecord&);                             // tek transaction, Finished ise cookie silinir
  void remove(int64_t id);
  std::vector<DownloadRecord> loadAll();
};
```

- [ ] Başarısız testleri yaz: kaydın bütün alanlarıyla geri okunması; dosya izninin `0600` olması; aynı veritabanının ikinci kez açılamaması; `Finished` kaydında çerezin boş olması; `finish()` öncesinde hedef ad başkası tarafından oluşturulursa o dosyanın korunup `a (1).zip` üretilmesi; aynı adla iki `create` çağrısının farklı yol vermesi.
- [ ] `create`: boş alan `size`'dan azsa `ENOSPC`; `posix_fallocate` ile yer ayır, dosya sistemi desteklemiyorsa `ftruncate`. Test: `size = INT64_MAX / 2` → `ENOSPC`, geride dosya kalmaz.
- [ ] `PRAGMA user_version = 1`, WAL kipi ve `secure_delete` ile yaz; testleri geçir.
- [ ] Commit: `feat: geçici dosya ve SQLite kaydı`

### Task 4: Test sunucusu

**Dosyalar:** `tests/server.py`, `tests/server_fixture.h`, `tests/test_server.cpp`

**Üretir:** `TestServer` (boş portta başlatır, yıkılınca yalnızca kendi sürecini kapatır): `std::string url(std::string query)`, `QJsonArray log()`, `static QByteArray body(int64_t size, int seed)`.

`GET /file.bin` sorgu seçenekleri: `size`, `seed`, `range=0|1`, `rate` (bağlantı başına bayt/sn), `drop_after` (bu kadar bayttan sonra kopar), `drop_times`, `max_conn` + `over_status` (fazla bağlantıya bu kod, `429` ise `Retry-After: 1`), `status`, `etag`, `modified`, `nolength=1` (chunked), `bad_range=1` (yanlış `Content-Range`), `empty416=1`, `cd` (Content-Disposition), `redirect` (tam adres). `POST /set?key=..` sonraki yanıtların `seed`/`size`/`etag` değerini değiştirir. `/log` istek başlıklarını JSON verir.

Gövde baytı: `(i*31 + (i>>8)*17 + (i>>16)*13 + seed) & 0xff`; C++ ve Python'da aynı.

- [ ] Testi yaz: `bytes=5-9` isteği `206`, `Content-Range: bytes 5-9/100` ve doğru 5 baytı verir; `If-Range` tutmazsa `200` ve tam gövde gelir. Sunucuyu yaz, geçir.
- [ ] Commit: `test: yerel hata üreten HTTP sunucusu`

### Task 5: Tek bağlantıyla indirme

**Dosyalar:** `core/engine.*`, `tests/test_engine_basic.cpp`

**Tüketir:** Görev 1–4

**Üretir:**
```cpp
struct DownloadInfo { int64_t id; std::string url; std::filesystem::path finalPath; State state; ErrorCode error; int httpStatus;
  int64_t size, downloaded; double bytesPerSec; int activeConnections; bool resumable; };
struct EngineOptions { std::filesystem::path dbPath; std::function<void(const DownloadInfo&)> onUpdate; // ağ iş parçacığında çağrılır
  std::vector<std::chrono::milliseconds> retryDelays{2000, 4000, 8000, 16000, 30000}; };
class Engine {                                                  // genel işlevler her iş parçacığından çağrılabilir
public:
  explicit Engine(EngineOptions);
  ~Engine();                                                    // bağlantıları kes, son kaydı yaz
  int64_t add(DownloadRequest);
  void pause(int64_t id);
  void resume(int64_t id);
  void resumeInterrupted();                                     // önceki açılıştan Downloading kalanlar
  void restart(int64_t id);                                     // baştan
  void refreshUrl(int64_t id, std::string url);
  void remove(int64_t id, bool deletePart);                     // bitmiş dosyaya dokunmaz
  void setRateLimit(int64_t bytesPerSec);                       // 0: sınırsız
  std::vector<DownloadInfo> list() const;
};
```

- [ ] Başarısız testleri yaz; her başarılı indirmede SHA-256 karşılaştır:
  - Range destekli, desteksiz (`resumable == false`) ve `nolength=1` dosyalar iner; geride `.kepce-part` kalmaz.
  - `empty416=1&size=0` → `Finished`, 0 bayt.
  - `status=404` → `Error/HttpStatus/404`, sunucuya tek istek gider.
  - `ftp://` ve `file://` → `InvalidUrl`; `file://` adresine yönlendirme de hata olur.
  - Aynı ada iki eşzamanlı indirme → `file.bin`, `file (1).bin`, ikisi de doğru.
  - Başka porttaki ikinci sunucuya yönlendirmede ikinci sunucunun günlüğünde çerez yoktur.
  - `bad_range=1` → `BadResponse`.
- [ ] Komut kuyruğunu `curl_multi_wakeup` ile uyandır. İlk istek `Range: bytes=0-`; yoklama bağlantısı ilk parça olarak kullanılır, ikinci istek atılmaz. Bağlantı zaman aşımı 20 sn, 30 sn veri gelmezse ağ hatası.
- [ ] Testleri geçir. Commit: `feat: temel indirme motoru`

### Task 6: Paralel bağlantı ve yeniden deneme

**Dosyalar:** `core/engine.*`, `tests/test_engine_parallel.cpp`

- [ ] Başarısız testleri yaz (`retryDelays` testte 5 adet 20 ms):
  - `size=8 MiB, rate=1 MiB/sn`: 8 bağlantının süresi 1 bağlantının yarısından kısa, SHA-256 doğru.
  - Sunucu günlüğünde aynı anda en çok `connections` bağlantı; `connections = 100` verilirse 32.
  - `drop_after=300000&drop_times=6` → her kopmada veri aktığı için sayaç sıfırlanır, dosya tamamlanır.
  - Hep veri gelmeden kopan sunucu → tam 6 istek (ilk + 5 deneme), sonra `Error/Network`.
  - `max_conn=2&over_status=429` → bağlantı sınırı yarıya iner, `Retry-After` süresince ek bağlantı açılmaz, dosya tamamlanır.
  - `max_conn=1&over_status=403` → çalışan bağlantıyla tamamlanır.
  - İki dosya aynı anda iner ve ikisi de doğrudur.
- [ ] Başlıklar `206` ile doğrulanınca `claim()` ile ek bağlantı aç; bağlantı bitince yeniden `claim()`. Bölünen parçanın eski bağlantısı yeni `end` noktasında kesilir ve bu hata sayılmaz. Her parça yanıtının `Content-Range` başlangıcı ve toplamı denetlenir.
- [ ] Testleri geçir. Commit: `feat: paralel bağlantı ve yeniden deneme`

### Task 7: Duraklatma, çökmeden kurtarma, link yenileme

**Dosyalar:** `core/engine.*`, `tests/test_engine_resume.cpp`, `tests/crash_child.cpp`

- [ ] Başarısız testleri yaz:
  - Yarıda `pause` → bağlantılar kapanır; `resume` → dosya doğru, sunucunun toplam gönderdiği bayt dosya boyutu + 2 MiB'yi aşmaz.
  - Alt süreç indirirken test onu `SIGKILL` ile öldürür; yeni motor `resumeInterrupted()` ile tamamlar, SHA-256 doğru.
  - Elle duraklatılan kayıt `resumeInterrupted()` ile başlamaz.
  - Duraklıyken `etag` veya `size` değişir → `RemoteChanged`; `restart` sonrası yeni içerik doğru iner.
  - `etag=W/"a"` ve sabit `modified` → devam başarılı.
  - Range desteklemeyen dosyada `resume` sıfırdan başlar ve doğru biter.
  - `.kepce-part` silinmişse `resume` → `FileError`, çökme yok.
  - `refreshUrl`: aynı boyut ve `ETag` → kaldığı yerden sürer; farklı boyut → `RemoteChanged`, eski parça korunur.
  - `remove(id, true)` yalnızca `.kepce-part` dosyasını siler; bitmiş dosya kalır.
- [ ] Kayıt iş parçacığını Genel Kurallar'daki sırayla ekle; devam isteğinde `ifRangeValue` gönder.
- [ ] Testleri geçir. Commit: `feat: güvenli devam etme ve link yenileme`

### Task 8: Hız sınırı

**Dosyalar:** `core/rate_limiter.*`, `core/engine.*`, `tests/test_rate_limit.cpp`

**Üretir:**
```cpp
class RateLimiter {
public:
  using Clock = std::chrono::steady_clock;
  void setLimit(int64_t bytesPerSec);                           // 0: sınırsız
  bool allow(int64_t n, Clock::time_point now);                 // bakiye > 0 ise n düş (eksiye inebilir), değilse false
};
```

- [ ] Başarısız testleri yaz: sahte saatle 10 sn boyunca verilen toplam, sınır × 10'un ±%5'i içinde; uzun boşluktan sonra birikme en fazla 250 ms'lik; iki dosya birlikte 1 MiB/sn sınırıyla 4 MiB'yi 3,5–5 sn'de indirir; indirme sürerken sınır kaldırılınca hız artar.
- [ ] `allow` false ise yazma işlevi `CURL_WRITEFUNC_PAUSE` döner; ağ döngüsü 50 ms'de bir duraklayanları açar. Testleri geçir.
- [ ] Commit: `feat: toplam hız sınırı`

### Task 9: Komut satırı ve son kontrol

**Dosyalar:** `cli/main.cpp`, `README.md`, `tests/test_cli.py`

**Üretir:** `kepce-cli [-d KLASÖR] [-o AD] [-n BAĞLANTI] [--limit 5M] [--db YOL] URL...`; `--resume` yarım kalanları sürdürür. Varsayılan veritabanı `$XDG_STATE_HOME/kepce/cli.db`, yoksa `~/.local/state/kepce/cli.db`.

- [ ] Başarısız testleri yaz: iki URL iner, çıkış kodu 0; 404 → çıkış kodu 1 ve `Dosya bulunamadı (404)`; hatalı seçenek → 2; Ctrl+C (`SIGINT`) → 130, ardından `--resume` ile dosya doğru tamamlanır; `-o` birden çok URL ile kullanılırsa 2.
- [ ] CLI'ı yaz: saniyede iki kez `%68 · 30 MB/sn · 1 dk 12 sn kaldı`; çıktı terminal değilse yalnızca sonuç satırları.
- [ ] README: ne olduğu, erken aşama uyarısı, derleme ve kullanım.
- [ ] Bütün testleri normal, `address,undefined` ve `thread` derlemelerinde ayrı klasörlerde çalıştır; hepsi geçmeli.
- [ ] Release derlemesinde 1 GiB yerel dosya indirirken en yüksek belleği (`VmHWM`) ölç ve sonucu README'ye değil, aşama raporuna yaz.
- [ ] Commit: `feat: komut satırı aracı`

## Sonraki planlara kalanlar

Aynı anda 3 dosya kuralı, kategoriler, arayüz (2. aşama); eklenti (3); yt-dlp (4); zamanlama ve paket (5).
