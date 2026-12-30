#pragma once
#include <filesystem>
#include <mutex>
#include <vector>

#include "types.h"

struct sqlite3;

namespace kepce {

// İndirme kayıtları (SQLite). Her iş parçacığından çağrılabilir; hatalar std::runtime_error olarak atılır.
class Store {
 public:
  explicit Store(const std::filesystem::path& db);  // aynı anda tek süreç açabilir
  ~Store();
  Store(const Store&) = delete;
  Store& operator=(const Store&) = delete;

  int64_t insert(const DownloadRecord& record);
  void save(const DownloadRecord& record);  // Finished ise çerez silinir
  void remove(int64_t id);
  int64_t reserveId();  // bir daha verilmeyecek yeni numara
  std::vector<DownloadRecord> loadAll();

 private:
  void writeRow(const DownloadRecord& record, int64_t id);
  void exec(const char* sql);
  std::mutex mutex_;
  int lockFd_ = -1;
  sqlite3* db_ = nullptr;
};

}  // namespace kepce
