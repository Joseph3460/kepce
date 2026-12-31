#include "engine.h"

#include <curl/curl.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>

#include "filename.h"
#include "http_headers.h"
#include "part_file.h"
#include "rate_limiter.h"
#include "segments.h"
#include "store.h"
#include "worker.h"

namespace kepce {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto kPublishInterval = 500ms;
constexpr auto kSaveInterval = 1s;
constexpr auto kThrottleInterval = 50ms;
constexpr int kMaxConnections = 32;

struct Task;

// Tek bir HTTP isteği. Yalnızca ağ iş parçacığında kullanılır.
struct Connection {
  Task* task = nullptr;
  void* impl = nullptr;  // Engine::Impl
  std::optional<Clock::time_point> throttledAt;  // hız sınırı yüzünden bekliyor
  CURL* easy = nullptr;
  curl_slist* headerList = nullptr;
  char errorBuffer[CURL_ERROR_SIZE] = {};
  int segment = -1;          // -1: yoklama, parça henüz verilmedi
  int64_t requestedEnd = 0;  // isteğin kapsadığı son
  bool checked = false;      // yanıt başlıkları doğrulandı
  bool segmentDone = false;
  int64_t received = 0;
  ErrorCode verdict = ErrorCode::None;
  int httpStatus = 0;
  bool healthy() const { return checked && verdict == ErrorCode::None; }
  // Son yanıtın başlıkları (yönlendirmede sıfırlanır)
  std::string etag, lastModified, disposition, contentRange, retryAfter, mimeType;

  ~Connection() {
    if (easy) curl_easy_cleanup(easy);
    curl_slist_free_all(headerList);
  }
};

// Diske indiği kesin olan ilerleme. Yalnızca kayıt iş parçacığı okur ve yazar.
struct Durable {
  std::vector<Segment> segments;
  bool broken = false;  // eşitleme hatası oldu, ilerleme henüz geri alınmadı
};

struct Task {
  DownloadRecord record;
  std::optional<SegmentMap> map;
  std::shared_ptr<PartFile> file;
  std::vector<std::unique_ptr<Connection>> connections;
  bool skipQueue = false;  // sırayı beklemeden bir kez başlar
  bool waiting = false;    // sırada, yer açılınca başlar
  bool active = false;     // bu oturumda çalışıyor
  bool finishing = false;  // dosya asıl adına çevriliyor
  Clock::time_point savedAt{};
  std::shared_ptr<Durable> durable = std::make_shared<Durable>();
  std::shared_ptr<std::atomic<bool>> saving = std::make_shared<std::atomic<bool>>(false);
  int limit = 1;     // şu an izin verilen bağlantı sayısı
  bool everHealthy = false;  // bu oturumda en az bir geçerli yanıt geldi
  int failures = 0;  // veri gelmeden art arda yaşanan hatalar
  Clock::time_point nextConnectAt{};
  int64_t watchAt = -1;  // oynatıcının beklediği yer; -1: izlenmiyor
  int64_t speedMark = 0;
  double speed = 0;
};

bool isHttpUrl(const std::string& url) {
  CURLU* u = curl_url();
  char *scheme = nullptr, *host = nullptr;
  const bool ok = curl_url_set(u, CURLUPART_URL, url.c_str(), 0) == CURLUE_OK &&
                  curl_url_get(u, CURLUPART_SCHEME, &scheme, 0) == CURLUE_OK &&
                  curl_url_get(u, CURLUPART_HOST, &host, 0) == CURLUE_OK && *host &&
                  (std::string_view(scheme) == "http" || std::string_view(scheme) == "https");
  curl_free(scheme);
  curl_free(host);
  curl_url_cleanup(u);
  return ok;
}

// "şema://sunucu:kapı"; çözülemezse boş.
std::string originOf(const std::string& url) {
  CURLU* u = curl_url();
  std::string out;
  if (curl_url_set(u, CURLUPART_URL, url.c_str(), 0) == CURLUE_OK) {
    for (const CURLUPart part : {CURLUPART_SCHEME, CURLUPART_HOST, CURLUPART_PORT}) {
      char* value = nullptr;
      curl_url_get(u, part, &value, CURLU_DEFAULT_PORT);
      for (const char* p = value; p && *p; ++p) out += static_cast<char>(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
      out += ' ';
      curl_free(value);
    }
  }
  curl_url_cleanup(u);
  return out;
}

// Sunucu dosyanın değiştiğini söylüyor mu? Zayıf ETag'ler de karşılaştırılır.
bool validatorsDiffer(std::string_view etagA, std::string_view dateA, std::string_view etagB, std::string_view dateB) {
  const auto strong = [](std::string_view e) { return e.starts_with("W/") ? e.substr(2) : e; };
  if (!etagA.empty() && !etagB.empty()) return strong(etagA) != strong(etagB);
  return !dateA.empty() && !dateB.empty() && dateA != dateB;
}

// Başlık değerine satır sonu sokulmasını engeller.
void stripControls(std::string& s) {
  std::erase_if(s, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
}

ErrorCode fileErrorCode(const std::system_error& e) {
  const int code = e.code().value();
#ifdef EDQUOT
  if (code == EDQUOT) return ErrorCode::DiskFull;
#endif
  return code == ENOSPC ? ErrorCode::DiskFull : ErrorCode::FileError;
}

}  // namespace

struct Engine::Impl {
  EngineOptions options;
  Store store;
  CURLM* multi = nullptr;

  mutable std::mutex mutex;  // commands ve infos
  std::vector<std::function<void()>> commands;
  std::map<int64_t, DownloadInfo> infos;
  std::map<int64_t, std::vector<Segment>> watched;  // mutex korur

  std::map<int64_t, std::unique_ptr<Task>> tasks;  // yalnızca ağ iş parçacığı
  int maxActive = 0;                               // yalnızca ağ iş parçacığı
  RateLimiter limiter;                             // yalnızca ağ iş parçacığı
  Clock::time_point lastPublish = Clock::now();
  Clock::time_point lastThrottle{};
  std::atomic<bool> stop = false;
  std::unique_ptr<Worker> worker;  // disk eşitleme ve veritabanı
  std::thread network;

  explicit Impl(EngineOptions o) : options(std::move(o)), store(options.dbPath) {
    static const CURLcode global = curl_global_init(CURL_GLOBAL_DEFAULT);
    multi = curl_multi_init();
    if (global != CURLE_OK || !multi) throw std::runtime_error("libcurl başlatılamadı");
    for (DownloadRecord& r : store.loadAll()) {
      auto task = std::make_unique<Task>();
      task->record = std::move(r);
      if (!task->record.segments.empty()) task->map.emplace(task->record.segments);
      task->durable->segments = task->record.segments;
      infos[task->record.id] = describe(*task);
      tasks[task->record.id] = std::move(task);
    }
    worker = std::make_unique<Worker>();
    network = std::thread([this] { run(); });
  }

  ~Impl() {
    stop = true;
    curl_multi_wakeup(multi);
    network.join();
    worker.reset();  // bekleyen kayıtları bitirir
    commands.clear();
    tasks.clear();
    curl_multi_cleanup(multi);
  }

  // --- İş parçacıkları arası iletişim ---

  void post(std::function<void()> command) {
    {
      std::lock_guard lock(mutex);
      commands.push_back(std::move(command));
    }
    curl_multi_wakeup(multi);
  }

  void postTo(int64_t id, std::function<void(Task&)> command) {
    post([this, id, command = std::move(command)] {
      if (const auto it = tasks.find(id); it != tasks.end()) command(*it->second);
    });
  }

  static DownloadInfo describe(const Task& t) {
    const DownloadRecord& r = t.record;
    int64_t downloaded = t.map ? t.map->downloaded() : 0;
    if (r.state == State::Finished) downloaded = r.size;
    const std::string name = !r.finalPath.empty()          ? r.finalPath.filename().string()
                             : !r.request.filename.empty() ? sanitizeFilename(r.request.filename)
                                                           : pickFilename("", r.request.url);
    return {r.id, r.request.url, name, r.mimeType, r.finalPath, r.state, r.error, r.httpStatus, r.size, downloaded,
            r.state == State::Downloading ? t.speed : 0, static_cast<int>(t.connections.size()), r.resumable, false, {}, false};
  }

  void publish(const Task& t) {
    const DownloadInfo info = describe(t);
    {
      std::lock_guard lock(mutex);
      infos[info.id] = info;
      if (t.watchAt >= 0 && t.map) watched[info.id] = t.map->snapshot();
      else watched.erase(info.id);
    }
    if (options.onUpdate) options.onUpdate(info);
  }

  // --- Ağ döngüsü ---

  void run() {
    while (!stop) {
      runCommands();

      int running = 0;
      curl_multi_perform(multi, &running);
      int left = 0;
      while (CURLMsg* m = curl_multi_info_read(multi, &left)) {
        if (m->msg != CURLMSG_DONE) continue;
        Connection* c = nullptr;
        curl_easy_getinfo(m->easy_handle, CURLINFO_PRIVATE, &c);
        onDone(*c, m->data.result);
      }

      const bool busy = tick(Clock::now());
      curl_multi_poll(multi, nullptr, 0, busy ? 50 : 60000, nullptr);
    }
    runCommands();
    for (auto& [id, t] : tasks) {
      closeConnections(*t);
      if (t->active && !t->finishing) save(*t);
    }
  }

  void runCommands() {
    std::vector<std::function<void()>> batch;
    {
      std::lock_guard lock(mutex);
      batch.swap(commands);
    }
    for (auto& command : batch) command();
  }

  // Süren bir iş varsa true.
  bool tick(Clock::time_point now) {
    startWaiting();
    if (now - lastThrottle >= kThrottleInterval) {
      lastThrottle = now;
      wakeThrottled();
    }
    const double elapsed = std::chrono::duration<double>(now - lastPublish).count();
    const bool publishNow = now - lastPublish >= kPublishInterval;
    if (publishNow) lastPublish = now;
    bool busy = false;
    for (auto& [id, t] : tasks) {
      if (!t->active || t->finishing) continue;
      busy = true;
      fill(*t);
      if (!t->active) continue;
      if (t->map && now - t->savedAt >= kSaveInterval && !*t->saving) save(*t);
      if (publishNow) {
        const int64_t done = t->map ? t->map->downloaded() : 0;
        const double current = static_cast<double>(std::max<int64_t>(0, done - t->speedMark)) / elapsed;
        t->speed = t->speed == 0 ? current : t->speed * 0.6 + current * 0.4;
        t->speedMark = done;
        publish(*t);
      }
    }
    return busy;
  }

  // En uzun bekleyen önce uyanır; yoksa hep aynı bağlantılar hak alır, ötekiler aç kalır.
  void wakeThrottled() {
    std::vector<Connection*> waiting;
    for (auto& [id, t] : tasks)
      for (auto& c : t->connections)
        if (c->throttledAt) waiting.push_back(c.get());
    std::ranges::sort(waiting, {}, [](const Connection* c) { return *c->throttledAt; });
    for (Connection* c : waiting) curl_easy_pause(c->easy, CURLPAUSE_CONT);
  }

  // Görevin gereken bağlantılarını açar.
  void fill(Task& t) {
    if (Clock::now() < t.nextConnectAt) return;
    if (!t.map) {
      if (t.connections.empty()) connect(t, -1);
      return;
    }
    while (static_cast<int>(t.connections.size()) < t.limit) {
      // İlk yanıt doğrulanmadan sunucuya yeni istek yağdırılmaz.
      if (!t.connections.empty() && !hasHealthy(t)) return;
      if (!t.record.resumable && !t.connections.empty()) return;
      const auto segment = t.watchAt >= 0 ? t.map->claimNear(t.watchAt) : t.map->claim();
      if (!segment) return;
      connect(t, *segment);
    }
  }

  static bool hasHealthy(const Task& t) {
    return std::ranges::any_of(t.connections, [](const auto& c) { return c->healthy(); });
  }

  void connect(Task& t, int segment) {
    auto owned = std::make_unique<Connection>();
    Connection& c = *owned;
    c.task = &t;
    c.impl = this;
    c.segment = segment;
    c.easy = curl_easy_init();
    if (!c.easy) return fail(t, ErrorCode::Network);
    const DownloadRequest& q = t.record.request;

    const auto set = [&](CURLoption option, auto value) { curl_easy_setopt(c.easy, option, value); };
    set(CURLOPT_URL, q.url.c_str());
    set(CURLOPT_PROTOCOLS_STR, "http,https");
    set(CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    set(CURLOPT_FOLLOWLOCATION, 1L);
    set(CURLOPT_MAXREDIRS, 10L);
    // HTTP/2 istekleri tek bağlantıda birleştirir; parçalamanın yararı kalmaz.
    set(CURLOPT_HTTP_VERSION, static_cast<long>(CURL_HTTP_VERSION_1_1));
    set(CURLOPT_NOSIGNAL, 1L);
#ifdef _WIN32
    set(CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA));  // Windows'un sertifika deposu
#endif
    set(CURLOPT_CONNECTTIMEOUT, 20L);
    set(CURLOPT_LOW_SPEED_LIMIT, 1L);
    set(CURLOPT_LOW_SPEED_TIME, 30L);
    set(CURLOPT_BUFFERSIZE, 256L * 1024);
    set(CURLOPT_ERRORBUFFER, c.errorBuffer);
    set(CURLOPT_USERAGENT, q.userAgent.empty() ? "Kepce/0.1" : q.userAgent.c_str());
    if (!q.referer.empty()) set(CURLOPT_REFERER, q.referer.c_str());
    if (!q.cookie.empty()) set(CURLOPT_COOKIE, q.cookie.c_str());

    c.headerList = curl_slist_append(c.headerList, "Accept-Encoding: identity");
    std::string range = "Range: bytes=0-";
    if (segment >= 0) {
      const Segment& s = t.map->at(segment);
      c.requestedEnd = s.end;
      range = "Range: bytes=" + std::to_string(s.pos) + "-" + std::to_string(s.end - 1);
    }
    c.headerList = curl_slist_append(c.headerList, range.c_str());
    if (const std::string v = ifRangeValue(t.record.etag, t.record.lastModified); segment >= 0 && !v.empty())
      c.headerList = curl_slist_append(c.headerList, ("If-Range: " + v).c_str());
    set(CURLOPT_HTTPHEADER, c.headerList);

    set(CURLOPT_PRIVATE, &c);
    set(CURLOPT_HEADERFUNCTION, &onHeader);
    set(CURLOPT_HEADERDATA, &c);
    set(CURLOPT_WRITEFUNCTION, &onWrite);
    set(CURLOPT_WRITEDATA, &c);
    t.connections.push_back(std::move(owned));
    curl_multi_add_handle(multi, c.easy);
  }

  void close(Connection& c) {
    Task& t = *c.task;
    curl_multi_remove_handle(multi, c.easy);
    if (c.segment >= 0) t.map->release(c.segment);
    std::erase_if(t.connections, [&](const auto& p) { return p.get() == &c; });
  }

  void closeConnections(Task& t) {
    while (!t.connections.empty()) close(*t.connections.back());
  }

  // --- libcurl geri çağrıları ---

  static size_t onHeader(char* data, size_t size, size_t count, void* user) {
    auto& c = *static_cast<Connection*>(user);
    std::string_view line(data, size * count);
    if (line.starts_with("HTTP/")) {
      c.etag.clear(), c.lastModified.clear(), c.disposition.clear(), c.contentRange.clear(), c.retryAfter.clear();
      c.mimeType.clear();
      return line.size();
    }
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos) return line.size();
    std::string_view value = line.substr(colon + 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
    while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ')) value.remove_suffix(1);
    const std::string name(line.substr(0, colon));
    const auto keep = [&](const char* wanted, std::string& target) {
      if (curl_strequal(name.c_str(), wanted)) target = value;
    };
    keep("ETag", c.etag);
    keep("Last-Modified", c.lastModified);
    keep("Content-Disposition", c.disposition);
    keep("Content-Range", c.contentRange);
    keep("Retry-After", c.retryAfter);
    keep("Content-Type", c.mimeType);
    return line.size();
  }

  // Beklenenden farklı değer dönmek libcurl'de bağlantıyı keser.
  static size_t onWrite(char* data, size_t size, size_t count, void* user) {
    auto& c = *static_cast<Connection*>(user);
    const size_t n = size * count;
    const size_t abort = n + 1;
    try {
      if (!c.checked) check(c);
      if (c.verdict != ErrorCode::None || c.segmentDone) return abort;
      const auto now = Clock::now();
      if (!static_cast<Impl*>(c.impl)->limiter.allow(static_cast<int64_t>(n), now)) {
        if (!c.throttledAt) c.throttledAt = now;
        return CURL_WRITEFUNC_PAUSE;
      }
      c.throttledAt.reset();
      SegmentMap& map = *c.task->map;
      const Segment s = map.at(c.segment);
      const int64_t accepted = std::min<int64_t>(static_cast<int64_t>(n), s.end - s.pos);
      c.task->file->write(s.pos, data, static_cast<size_t>(accepted));
      map.advance(c.segment, accepted);
      c.received += accepted;
      // Devam edilemeyen dosyada her deneme baştan başlar; sayaç sıfırlansa hiç bitmeyebilir.
      if (c.task->record.resumable) c.task->failures = 0;
      if (s.pos + accepted == s.end) {
        c.segmentDone = true;
        // Parça bölündüyse sunucu göndermeyi sürdürür; bağlantı burada kesilir.
        if (accepted < static_cast<int64_t>(n) || s.end != c.requestedEnd) return abort;
      }
      return n;
    } catch (const std::system_error& e) {
      c.verdict = fileErrorCode(e);
    } catch (...) {
      c.verdict = ErrorCode::FileError;
    }
    return abort;
  }

  // Yanıt başlıklarını denetler; sorun varsa c.verdict'i doldurur.
  static void check(Connection& c) {
    c.checked = true;
    long status = 0;
    curl_easy_getinfo(c.easy, CURLINFO_RESPONSE_CODE, &status);
    c.httpStatus = static_cast<int>(status);
    if (c.segment < 0) checkProbe(c);
    else checkSegment(c);
    if (c.healthy()) c.task->everHealthy = true;
  }

  static void checkSegment(Connection& c) {
    const DownloadRecord& r = c.task->record;
    if (c.httpStatus == 206) {
      const auto range = parseContentRange(c.contentRange);
      if (!range) c.verdict = ErrorCode::BadResponse;
      else if (range->total != r.size || validatorsDiffer(r.etag, r.lastModified, c.etag, c.lastModified))
        c.verdict = ErrorCode::RemoteChanged;
      else if (range->begin != c.task->map->at(c.segment).pos) c.verdict = ErrorCode::BadResponse;
    } else if (c.httpStatus == 200 || c.httpStatus == 416) {
      c.verdict = ErrorCode::RemoteChanged;
    } else {
      c.verdict = ErrorCode::HttpStatus;
    }
  }

  // İlk yanıt: boyutu öğrenir, dosyayı oluşturur ve ilk parçayı bu bağlantıya verir.
  static void checkProbe(Connection& c) {
    Task& t = *c.task;
    DownloadRecord& r = t.record;
    const int status = c.httpStatus;
    int64_t size = -1;
    bool resumable = false;
    if (status == 206) {
      const auto range = parseContentRange(c.contentRange);
      if (!range || range->begin != 0) {
        c.verdict = ErrorCode::BadResponse;
        return;
      }
      size = range->total;
      resumable = size > 0;
    } else if (status == 200) {
      curl_off_t length = -1;
      curl_easy_getinfo(c.easy, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &length);
      size = length;
    } else if (status == 416 && (c.contentRange.empty() || c.contentRange == "bytes */0")) {
      size = 0;  // boş dosyada "0-" aralığı karşılanamaz
    } else {
      c.verdict = ErrorCode::HttpStatus;
      return;
    }

    char* effective = nullptr;
    curl_easy_getinfo(c.easy, CURLINFO_EFFECTIVE_URL, &effective);
    const std::string name = r.request.filename.empty() ? pickFilename(c.disposition, effective ? effective : "")
                                                        : sanitizeFilename(r.request.filename);
    const auto& chooseDir = static_cast<Impl*>(c.impl)->options.chooseDir;
    r.mimeType = c.mimeType;
    try {
      const auto dir = r.request.dir.empty() && chooseDir ? chooseDir(name, c.mimeType, r.request) : r.request.dir;
      t.file = std::make_shared<PartFile>(PartFile::create(dir, name, size));
    } catch (const std::system_error& e) {
      c.verdict = fileErrorCode(e);
      return;
    }
    r.finalPath = t.file->finalPath();
    static_cast<Impl*>(c.impl)->disownOthers(t);
    t.durable = std::make_shared<Durable>();
    r.size = size;
    r.resumable = resumable;
    r.etag = c.etag;
    r.lastModified = c.lastModified;
    t.map.emplace(size);
    if (const auto id = t.map->claim()) {
      c.segment = *id;
      c.requestedEnd = t.map->at(*id).end;
    } else {
      c.segmentDone = true;
    }
  }

  // Bu dosya yeni oluşturulduysa aynı yolu gösteren eski kayıtların yarım dosyası silinmiş demektir.
  // O kayıtlar artık bu yola dokunmamalı; yoksa yeni indirmenin dosyasını siler veya bozarlar.
  void disownOthers(const Task& owner) {
    const auto path = owner.record.finalPath;
    for (auto& [id, other] : tasks) {
      if (other.get() == &owner || other->finishing || other->record.state == State::Finished ||
          other->record.finalPath != path)
        continue;
      // libcurl geri çağrısı içinde bağlantı kapatılamaz; iş sonraki tura bırakılır.
      postTo(id, [this, path](Task& t) {
        if (t.finishing || t.record.state == State::Finished || t.record.finalPath != path) return;
        closeConnections(t);
        forget(t);
        if (t.active) {
          t.active = false;
          t.record.state = State::Error;
          t.record.error = ErrorCode::FileError;
        }
        save(t);
        publish(t);
      });
    }
  }

  // --- Bağlantı sonucu ---

  void onDone(Connection& c, CURLcode result) {
    Task& t = *c.task;
    if (!c.checked && result == CURLE_OK) check(c);
    const ErrorCode verdict = c.verdict;
    const int status = c.httpStatus;
    const bool didItsPart = c.healthy() && (c.segmentDone || (result == CURLE_OK && c.received > 0));
    const bool emptyAnswer = c.healthy() && result == CURLE_OK && c.received == 0;
    const auto wait = parseRetryAfter(c.retryAfter, std::time(nullptr)).value_or(0s);
    if (result == CURLE_OK && c.healthy() && c.segment >= 0 && t.record.size < 0) t.map->markEof(c.segment);
    close(c);

    if (t.map && t.map->complete()) return finish(t);
    if (didItsPart) return;
    if (emptyAnswer) return retry(t, ErrorCode::BadResponse, 0, 0s);
    if (verdict == ErrorCode::DiskFull || verdict == ErrorCode::FileError) return fail(t, verdict);
    if (verdict != ErrorCode::None) {
      const bool busy = status == 429 || status == 503;
      if (hasHealthy(t)) return refused(t, busy, wait);
      const bool transient = busy || status == 408 || status == 500 || status == 502 || status == 504;
      if (verdict == ErrorCode::HttpStatus && transient) return retry(t, verdict, status, wait);
      // Bağlantı sayısını sınırlayan sunucu, az önce kapanan bağlantıyı hâlâ sayıyor olabilir.
      // Link gerçekten ölmüşse kullanıcı uzun beklemesin diye yalnızca iki kez denenir.
      const bool workedBefore = t.everHealthy || (t.map && t.map->downloaded() > 0);
      if (verdict == ErrorCode::HttpStatus && workedBefore && t.record.resumable && t.failures < 2) {
        t.limit = 1;
        return retry(t, verdict, status, wait);
      }
      return fail(t, verdict, status);
    }
    if (result == CURLE_UNSUPPORTED_PROTOCOL || result == CURLE_URL_MALFORMAT) return fail(t, ErrorCode::InvalidUrl);
    if (result == CURLE_TOO_MANY_REDIRECTS) return fail(t, ErrorCode::BadResponse);
    if (result == CURLE_PEER_FAILED_VERIFICATION) return fail(t, ErrorCode::Network);
    retry(t, ErrorCode::Network, 0, 0s);
  }

  // Sunucu ek bağlantı istemiyor; indirme çalışan bağlantılarla sürer.
  void refused(Task& t, bool busy, std::chrono::seconds wait) {
    const auto now = Clock::now();
    if (busy) {
      if (now < t.nextConnectAt) return;  // aynı anda gelen retler bir kez sayılır
      t.limit = std::max(1, t.limit / 2);
      t.nextConnectAt = now + std::max<Clock::duration>(wait, firstDelay());
      return;
    }
    const auto healthy = std::ranges::count_if(t.connections, [](const auto& c) { return c->healthy(); });
    t.limit = std::max(1, std::min(t.limit, static_cast<int>(healthy)));
  }

  Clock::duration firstDelay() const {
    return options.retryDelays.empty() ? Clock::duration(1s) : Clock::duration(options.retryDelays.front());
  }

  void retry(Task& t, ErrorCode error, int status, std::chrono::seconds wait) {
    const auto now = Clock::now();
    if (!t.connections.empty()) {  // öteki bağlantılar sürüyor
      t.nextConnectAt = std::max(t.nextConnectAt, now + firstDelay());
      return;
    }
    if (t.failures >= static_cast<int>(options.retryDelays.size())) return fail(t, error, status);
    t.nextConnectAt = now + std::max<Clock::duration>(wait, options.retryDelays[static_cast<size_t>(t.failures)]);
    ++t.failures;
    if (status == 429 || status == 503) t.limit = std::max(1, t.limit / 2);
    if (!t.record.resumable) reset(t);
  }

  // Yarım veriyi siler; indirme baştan başlar.
  void reset(Task& t) {
    closeConnections(t);
    const DownloadRecord& r = t.record;
    if (!r.finalPath.empty() && r.state != State::Finished) {  // bitmişse geçici ad başkasına ait olabilir
      std::error_code ignored;
      std::filesystem::remove(r.finalPath.string() + kPartSuffix, ignored);
    }
    forget(t);
  }

  // Dosyaya dokunmadan ilerleme bilgisini sıfırlar.
  void forget(Task& t) {
    DownloadRecord& r = t.record;
    t.map.reset();
    t.file.reset();
    t.durable = std::make_shared<Durable>();
    r.finalPath.clear();
    r.size = -1;
    r.resumable = false;
    r.etag.clear();
    r.lastModified.clear();
    r.segments.clear();
    t.speedMark = 0;
  }

  void fail(Task& t, ErrorCode error, int status = 0) {
    closeConnections(t);
    t.active = false;
    t.record.state = State::Error;
    t.record.error = error;
    t.record.httpStatus = status;
    save(t);
    t.file.reset();
    publish(t);
  }

  void save(Task& t) {
    if (t.map) t.record.segments = t.map->snapshot();
    t.savedAt = Clock::now();
    *t.saving = true;
    worker->post([this, record = t.record, file = t.file, saving = t.saving, durable = t.durable]() mutable {
      if (file) syncPart(*file, record, durable);
      if (durable->broken) {
        record.segments = durable->segments;
        record.state = State::Error;
        record.error = ErrorCode::FileError;
      }
      trySave(record);
      *saving = false;
    });
  }

  // Kayıt iş parçacığında çalışır. Çekirdek bir yazma hatasını yalnızca bir kez bildirir;
  // bu yüzden hata unutulmaz ve ilerleme son sağlam eşitlemeye geri alınır.
  bool syncPart(PartFile& file, const DownloadRecord& record, const std::shared_ptr<Durable>& durable) {
    if (durable->broken) return false;
    try {
      file.sync();
      durable->segments = record.segments;
      return true;
    } catch (const std::system_error&) {
      durable->broken = true;
      postTo(record.id, [this, durable, good = durable->segments](Task& t) { rollBack(t, durable, good); });
      return false;
    }
  }

  void rollBack(Task& t, const std::shared_ptr<Durable>& durable, const std::vector<Segment>& good) {
    if (t.durable != durable) return;  // bu arada baştan başlatılmış
    closeConnections(t);
    t.active = false;
    t.finishing = false;
    if (good.empty()) {
      reset(t);
    } else {
      t.map.emplace(good);
      t.file.reset();
      worker->post([durable] { durable->broken = false; });
    }
    t.record.state = State::Error;
    t.record.error = ErrorCode::FileError;
    save(t);
    publish(t);
  }

  // Yazılamazsa eski kayıt geçerli kalır; en kötü ihtimalle son saniyeler yeniden iner.
  void trySave(const DownloadRecord& record) {
    try {
      store.save(record);
    } catch (const std::exception&) {
    }
  }

  void finish(Task& t) {
    closeConnections(t);
    t.finishing = true;
    t.record.size = t.map->downloaded();
    t.record.segments = t.map->snapshot();
    worker->post([this, record = t.record, file = std::move(t.file), durable = t.durable]() mutable {
      if (!syncPart(*file, record, durable)) return;
      trySave(record);
      try {
        record.finalPath = file->finish();
        record.state = State::Finished;
        record.error = ErrorCode::None;
        record.request.cookie.clear();
        record.segments.clear();
      } catch (const std::system_error& e) {
        record.state = State::Error;
        record.error = fileErrorCode(e);
      }
      trySave(record);
      postTo(record.id, [this, record](Task& task) {
        task.record = record;
        task.finishing = false;
        task.active = false;
        if (record.state == State::Finished) task.map.reset();
        publish(task);
      });
    });
  }

  // İndirmeyi sıraya koyar; yer varsa hemen başlar.
  void enqueue(Task& t) {
    if (t.finishing) return;
    if (!isHttpUrl(t.record.request.url)) return fail(t, ErrorCode::InvalidUrl);
    t.waiting = true;
    t.record.state = State::Queued;
    t.record.error = ErrorCode::None;
    t.record.httpStatus = 0;
    save(t);
    publish(t);
  }

  void startWaiting() {
    // Diske yazılmayı bekleyen biten dosya da yer tutar.
    auto running = std::ranges::count_if(tasks, [](const auto& p) { return p.second->active; });
    for (auto& [id, t] : tasks) {
      if (!t->waiting || (maxActive > 0 && running >= maxActive && !t->skipQueue)) continue;
      t->waiting = false;
      t->skipQueue = false;
      begin(*t);
      if (t->active) ++running;
    }
  }

  void begin(Task& t) {
    if (t.map && finishedBeforeCrash(t)) return;
    if (t.map && !t.record.resumable) reset(t);
    if (t.map && !reopen(t)) return fail(t, ErrorCode::FileError);
    t.active = true;
    t.record.state = State::Downloading;
    t.record.error = ErrorCode::None;
    t.record.httpStatus = 0;
    t.limit = t.record.request.connections;
    t.everHealthy = false;
    t.failures = 0;
    t.nextConnectAt = {};
    t.speedMark = t.map ? t.map->downloaded() : 0;
    t.speed = 0;
    if (t.map && t.map->complete()) return finish(t);
    save(t);
    publish(t);
  }

  // Dosya asıl adını almış ama "Bitti" kaydı yazılamadan süreç ölmüş olabilir.
  bool finishedBeforeCrash(Task& t) {
    DownloadRecord& r = t.record;
    std::error_code e;
    if (!t.map->complete() || std::filesystem::exists(r.finalPath.string() + kPartSuffix, e)) return false;
    const auto size = std::filesystem::file_size(r.finalPath, e);
    if (e || static_cast<int64_t>(size) != r.size) return false;
    r.state = State::Finished;
    r.error = ErrorCode::None;
    r.request.cookie.clear();
    t.map.reset();
    r.segments.clear();
    save(t);
    publish(t);
    return true;
  }

  // Geçici dosyayı açar; silinmiş veya boyu değişmişse false.
  bool reopen(Task& t) {
    try {
      t.file = std::make_shared<PartFile>(PartFile::open(t.record.finalPath));
      return static_cast<int64_t>(std::filesystem::file_size(t.file->partPath())) == t.record.size;
    } catch (const std::system_error&) {
      return false;
    }
  }

  // Bağlantıları keser ve ilerlemeyi kaydeder; durum değişmez.
  void halt(Task& t) {
    closeConnections(t);
    t.active = false;
    save(t);
    t.file.reset();
  }

  // target: Paused veya Scheduled
  void pause(Task& t, State target) {
    const State now = t.record.state;
    // Önceki çalışmadan yarım kalıp henüz sürdürülmemiş olan da (Downloading/Queued) boştadır.
    const bool idle = !t.active && !t.finishing && now != State::Finished;
    if (t.waiting || (idle && now != target && !(now == State::Error && target == State::Paused))) {
      t.waiting = false;
      t.record.state = target;
      t.record.error = ErrorCode::None;
      save(t);
      return publish(t);
    }
    if (!t.active || t.finishing) return;
    t.record.state = target;
    halt(t);
    publish(t);
  }

  void watch(Task& t, int64_t offset) {
    t.watchAt = offset;
    if (offset >= 0 && t.active && !t.finishing && t.map && t.record.resumable) {
      // Uzakta çalışan bağlantılar bırakılır; fill() onları izlenen yerin önüne dizer.
      const int64_t reach = offset + (t.limit + 1) * SegmentMap::kWatchChunk;
      std::vector<Connection*> away;
      for (const auto& c : t.connections)
        if (c->segment >= 0) {
          const int64_t pos = t.map->at(c->segment).pos;
          if (pos > reach || pos < offset - SegmentMap::kWatchChunk) away.push_back(c.get());
        }
      for (Connection* c : away) close(*c);
    }
    publish(t);
  }

  void resume(Task& t) {
    if (!t.active && !t.waiting && t.record.state != State::Finished) enqueue(t);
  }

  void restart(Task& t) {
    if (t.finishing) return;
    if (t.active) halt(t);
    reset(t);
    enqueue(t);
  }

  void refreshUrl(Task& t, std::string url) {
    if (t.finishing || t.record.state == State::Finished) return;
    if (t.active) halt(t);
    DownloadRequest& q = t.record.request;
    if (originOf(q.url) != originOf(url)) {  // çerez yalnızca ait olduğu siteye gider
      q.cookie.clear();
      q.referer.clear();
    }
    q.url = std::move(url);
    enqueue(t);
  }

  void remove(int64_t id, bool deletePart) {
    const auto it = tasks.find(id);
    if (it == tasks.end()) return;
    Task& t = *it->second;
    closeConnections(t);
    std::filesystem::path part;
    if (deletePart && !t.finishing && t.record.state != State::Finished && !t.record.finalPath.empty())
      part = t.record.finalPath.string() + kPartSuffix;
    worker->post([this, id, part] {
      std::error_code ignored;
      if (!part.empty()) std::filesystem::remove(part, ignored);
      try {
        store.remove(id);
      } catch (const std::exception&) {
      }
    });
    tasks.erase(it);
    std::lock_guard lock(mutex);
    infos.erase(id);
    watched.erase(id);
  }
};

Engine::Engine(EngineOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {}
Engine::~Engine() = default;

int64_t Engine::add(DownloadRequest request, bool skipQueue, State initial) {
  stripControls(request.url);
  stripControls(request.cookie);
  stripControls(request.referer);
  stripControls(request.userAgent);
  request.connections = std::clamp(request.connections, 1, kMaxConnections);
  auto task = std::make_shared<std::unique_ptr<Task>>(std::make_unique<Task>());
  (*task)->skipQueue = skipQueue;
  DownloadRecord& r = (*task)->record;
  r.request = std::move(request);
  r.state = initial;
  r.id = impl_->store.insert(r);
  const int64_t id = r.id;
  {
    std::lock_guard lock(impl_->mutex);
    impl_->infos[id] = Impl::describe(**task);
  }
  impl_->post([impl = impl_.get(), task, id] {
    Task& t = *(impl->tasks[id] = std::move(*task));
    if (t.record.state == State::Queued) impl->enqueue(t);
    else impl->publish(t);
  });
  return id;
}

int64_t Engine::reserveId() { return impl_->store.reserveId(); }

void Engine::pause(int64_t id) {
  impl_->postTo(id, [impl = impl_.get()](Task& t) { impl->pause(t, State::Paused); });
}

void Engine::hold(int64_t id, bool onlyIfRunning) {
  impl_->postTo(id, [impl = impl_.get(), onlyIfRunning](Task& t) {
    if (onlyIfRunning && t.record.state != State::Downloading && t.record.state != State::Queued) return;
    impl->pause(t, State::Scheduled);
  });
}

void Engine::resume(int64_t id) {
  impl_->postTo(id, [impl = impl_.get()](Task& t) { impl->resume(t); });
}

void Engine::resumeInterrupted() {
  impl_->post([impl = impl_.get()] {
    for (auto& [id, t] : impl->tasks)
      if (t->record.state == State::Downloading || t->record.state == State::Queued) impl->resume(*t);
  });
}

void Engine::restart(int64_t id) {
  impl_->postTo(id, [impl = impl_.get()](Task& t) { impl->restart(t); });
}

void Engine::refreshUrl(int64_t id, std::string url) {
  stripControls(url);
  impl_->postTo(id, [impl = impl_.get(), url = std::move(url)](Task& t) { impl->refreshUrl(t, url); });
}

void Engine::setFinalPath(int64_t id, std::filesystem::path path) {
  impl_->postTo(id, [impl = impl_.get(), path = std::move(path)](Task& t) {
    if (t.record.state != State::Finished) return;
    t.record.finalPath = path;
    impl->save(t);
    impl->publish(t);
  });
}

void Engine::remove(int64_t id, bool deletePart) {
  impl_->post([impl = impl_.get(), id, deletePart] { impl->remove(id, deletePart); });
}

void Engine::setRateLimit(int64_t bytesPerSec) {
  impl_->post([impl = impl_.get(), bytesPerSec] { impl->limiter.setLimit(bytesPerSec); });
}

void Engine::setMaxActive(int count) {
  impl_->post([impl = impl_.get(), count] { impl->maxActive = count; });
}

void Engine::watch(int64_t id, int64_t offset) {
  impl_->postTo(id, [impl = impl_.get(), offset](Task& t) { impl->watch(t, offset); });
}

std::vector<Segment> Engine::watchedSegments(int64_t id) const {
  std::lock_guard lock(impl_->mutex);
  const auto it = impl_->watched.find(id);
  return it == impl_->watched.end() ? std::vector<Segment>{} : it->second;
}

std::vector<DownloadInfo> Engine::list() const {
  std::lock_guard lock(impl_->mutex);
  std::vector<DownloadInfo> out;
  for (const auto& [id, info] : impl_->infos) out.push_back(info);
  return out;
}

}  // namespace kepce
