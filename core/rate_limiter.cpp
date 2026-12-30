#include "rate_limiter.h"

#include <algorithm>

namespace kepce {

void RateLimiter::setLimit(int64_t bytesPerSec) {
  limit_ = std::max<int64_t>(0, bytesPerSec);
  balance_ = 0;
}

bool RateLimiter::allow(int64_t n, Clock::time_point now) {
  if (limit_ == 0) return true;
  const double rate = static_cast<double>(limit_);
  const double elapsed = std::chrono::duration<double>(now - last_).count();
  last_ = now;
  balance_ = std::min(balance_ + elapsed * rate, rate / 4);  // en çok 250 ms'lik hak birikir
  if (balance_ <= 0) return false;
  balance_ -= static_cast<double>(n);
  return true;
}

}  // namespace kepce
