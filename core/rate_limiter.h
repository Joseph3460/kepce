#pragma once
#include <chrono>
#include <cstdint>

namespace kepce {

// Bütün bağlantıların paylaştığı hız sınırı. Tek iş parçacığından kullanılır.
class RateLimiter {
 public:
  using Clock = std::chrono::steady_clock;
  void setLimit(int64_t bytesPerSec);  // 0: sınırsız
  // Hak varsa n baytı düşer (hak eksiye inebilir) ve true döner.
  bool allow(int64_t n, Clock::time_point now);

 private:
  int64_t limit_ = 0;
  double balance_ = 0;
  Clock::time_point last_{};
};

}  // namespace kepce
