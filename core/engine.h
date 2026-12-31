#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "types.h"

namespace kepce {

struct DownloadInfo {
  int64_t id = 0;
  std::string url, name, mimeType;
  std::filesystem::path finalPath;
  State state = State::Queued;
  ErrorCode error = ErrorCode::None;
  int httpStatus = 0;
  int64_t size = -1, downloaded = 0;
  double bytesPerSec = 0;
  int activeConnections = 0;
  bool resumable = false;
  // Motorun kendisi doldurmaz; aynı listede gösterilen video işleri kullanır.
  bool video = false;
  std::string note;  // boş değilse durum metninin yerine geçer
  bool watchable = false;
};

struct EngineOptions {
  std::filesystem::path dbPath;
  // Ağ iş parçacığında çağrılır; kısa sürmelidir. Engine işlevlerini çağırabilir.
  std::function<void(const DownloadInfo&)> onUpdate;
  // İstekte klasör verilmemişse, dosya adı ve MIME türü öğrenilince sorulur (ağ iş parçacığında).
  std::function<std::filesystem::path(const std::string& name, const std::string& mimeType, const DownloadRequest& request)> chooseDir;
  std::vector<std::chrono::milliseconds> retryDelays{
      std::chrono::seconds(2), std::chrono::seconds(4), std::chrono::seconds(8), std::chrono::seconds(16),
      std::chrono::seconds(30)};
};

// İndirme motoru. Genel işlevler her iş parçacığından çağrılabilir ve ağı beklemez.
class Engine {
 public:
  explicit Engine(EngineOptions options);  // veritabanı açılamazsa std::runtime_error
  ~Engine();                               // bağlantıları keser, son durumu kaydeder

  // skipQueue: aynı anda inen dosya sınırını beklemeden başlar (tarayıcı yanıt beklerken).
  // initial: Queued; Paused veya Scheduled verilirse sunucuya hiç bağlanmadan bekler.
  int64_t add(DownloadRequest request, bool skipQueue = false, State initial = State::Queued);
  int64_t reserveId();  // listede motor dışı bir kayıt için sıradaki numara
  void pause(int64_t id);
  // Zamanını beklemek üzere durdurur (Scheduled); bitmişse etkisiz.
  // onlyIfRunning: bu arada kullanıcı duraklattıysa dokunmaz.
  void hold(int64_t id, bool onlyIfRunning = false);
  void resume(int64_t id);
  void resumeInterrupted();  // önceki açılıştan yarım kalanlar
  void restart(int64_t id);  // baştan indirir
  void refreshUrl(int64_t id, std::string url);
  void setFinalPath(int64_t id, std::filesystem::path path);  // bitmiş dosyanın yeni yeri; dosyayı taşımaz
  void remove(int64_t id, bool deletePart);  // bitmiş dosyaya dokunmaz
  void setRateLimit(int64_t bytesPerSec);    // 0: sınırsız
  void setMaxActive(int count);              // aynı anda inecek dosya; 0: sınırsız
  // İnerken izleme: indirme bu yerden sonrasına öncelik verir; -1 olağan düzene döner.
  void watch(int64_t id, int64_t offset);
  std::vector<Segment> watchedSegments(int64_t id) const;  // yalnızca izlenirken dolu
  std::vector<DownloadInfo> list() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kepce
